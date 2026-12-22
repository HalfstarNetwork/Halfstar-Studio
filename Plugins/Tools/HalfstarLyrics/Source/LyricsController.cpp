// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#include "LyricsController.h"
#include "Sheet.h"
#include "core/App.h"
#include "core/Arranging.h"
#include "core/PluginOptions.h"
#include "quick/Studio.h"
#include "ui/Theme.h"

#include <QClipboard>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMessageBox>
#include <QSaveFile>
#include <QSettings>
#include <QSyntaxHighlighter>
#include <QTextDocument>
#include <cmath>

namespace halfstar::lyrics {

// ---------------------------------------------------------------------------
// Colours in the text
// ---------------------------------------------------------------------------
class Highlighter : public QSyntaxHighlighter {
public:
    using QSyntaxHighlighter::QSyntaxHighlighter;
    void show(const std::vector<LineInfo>& info) {
        if (info.size() == m_info.size() && std::equal(info.begin(), info.end(), m_info.begin(), [](const LineInfo& a, const LineInfo& b) { return a.rhyme == b.rhyme; })) return;
        m_info = info;
        rehighlight();
    }

protected:
    void highlightBlock(const QString& line) override {
        QTextCharFormat f;
        if (isHeading(line)) {
            f.setForeground(readable(arranging::sectionColor(headingName(line))));
            f.setFontWeight(QFont::DemiBold);
            setFormat(0, int(line.size()), f);
            return;
        }
        const size_t n = size_t(currentBlock().blockNumber());
        if (n >= m_info.size() || m_info[n].rhyme < 0) return;
        int end = int(line.size());
        while (end > 0 && !line[end - 1].isLetter()) --end;
        int start = end;
        while (start > 0 && (line[start - 1].isLetter() || line[start - 1] == QLatin1Char('\'') || line[start - 1] == QChar(u'’'))) --start;
        f.setForeground(LyricsController::rhymeColor(m_info[n].rhyme));
        setFormat(start, end - start, f);
    }

private:
    static QColor readable(const QColor& c) { return Theme::c().dark ? c.lighter(115) : c.darker(135); }
    std::vector<LineInfo> m_info;
};

QColor LyricsController::rhymeColor(int rhyme) {
    if (rhyme < 0) return {};
    static const int hues[] = { 345, 205, 40, 145, 275, 180, 20, 300 };
    const int hue = hues[rhyme % 8];
    return Theme::c().dark ? QColor::fromHsv(hue, 130, 245) : QColor::fromHsv(hue, 215, 165);
}

// ---------------------------------------------------------------------------
LyricsController* LyricsController::s_instance = nullptr;

LyricsController::LyricsController(QObject* parent) : QAbstractListModel(parent) {
    s_instance = this;
    m_language = std::max(0, int(languages().indexOf(QSettings().value(QStringLiteral("lyrics/language")).toString())));
    m_rest.setSingleShot(true);
    m_rest.setInterval(900);
    connect(&m_rest, &QTimer::timeout, this, &LyricsController::finish);
    auto& a = App::get();
    connect(&a, &App::finishEdits, this, &LyricsController::finish);
    connect(&a, &App::projectChanged, this, &LyricsController::reload);
    connect(&a, &App::projectReplaced, this, [this] {
        m_rest.stop();
        m_pending = false;
        if (m_timing) { m_timing = false; m_wait = -1; emit timingChanged(); }
        reload();
    });
    connect(&a, &App::historyChanged, this, &LyricsController::sectionsChanged);
    connect(&Theme::instance(), &Theme::changed, this, [this] {
        if (m_highlighter) m_highlighter->rehighlight();
        if (!m_lines.empty()) emit dataChanged(index(0), index(int(m_lines.size()) - 1), { ColorRole, RhymeColorRole });
    });
    if (auto* s = Studio::instance()) connect(s, &Studio::tick, this, &LyricsController::follow);
    reload();
}

QHash<int, QByteArray> LyricsController::roleNames() const {
    return { { WordsRole, "words" }, { HeadingRole, "heading" }, { ColorRole, "partColor" }, { PlaceRole, "place" }, { TimedRole, "hasTime" },
             { SyllablesRole, "syllables" }, { RhymeRole, "rhyme" }, { RhymeColorRole, "rhymeColor" }, { FirstRole, "first" } };
}

QVariant LyricsController::data(const QModelIndex& index, int role) const {
    const size_t i = size_t(index.row());
    if (!index.isValid() || i >= m_lines.size() || i >= m_info.size()) return {};
    const LyricLine& l = m_lines[i];
    const LineInfo& info = m_info[i];
    switch (role) {
    case WordsRole: return info.heading ? headingName(l.text) : l.text;
    case HeadingRole: return info.heading;
    case ColorRole: return info.heading ? arranging::sectionColor(headingName(l.text)) : QColor();
    case PlaceRole: {       // "12.3": bar and beat, then the sixteenth note when it is not on the beat
        if (l.tick < 0) return QString();
        const int bar = l.tick / m_meter.barTicks(), in = l.tick % m_meter.barTicks(), beat = in / m_meter.pulseTicks(), step = in % m_meter.pulseTicks() / TICKS_PER_STEP;
        return step ? QStringLiteral("%1.%2.%3").arg(bar + 1).arg(beat + 1).arg(step + 1) : QStringLiteral("%1.%2").arg(bar + 1).arg(beat + 1);
    }
    case TimedRole: return l.tick >= 0;
    case SyllablesRole: return info.syllables;
    case RhymeRole: return info.rhyme < 0 ? QString() : QString(QChar(u'A' + info.rhyme % 26));
    case RhymeColorRole: return rhymeColor(info.rhyme);
    case FirstRole: return m_first[i];
    default: return {};
    }
}

int LyricsController::timed() const { return int(std::count_if(m_lines.begin(), m_lines.end(), [](const LyricLine& l) { return l.tick >= 0 && isSung(l); })); }
int LyricsController::sung() const { return int(std::count_if(m_lines.begin(), m_lines.end(), [](const LyricLine& l) { return isSung(l); })); }
bool LyricsController::hasSections() const { const auto& p = App::get().project(); auto g = p.lock(); return !p.markers.empty(); }
QStringList LyricsController::partNames() const { return arranging::sectionNames(); }

void LyricsController::setLanguage(int l) {
    if (l < 0 || l >= languages().size() || l == m_language) return;
    m_language = l;
    QSettings().setValue(QStringLiteral("lyrics/language"), languages()[l]);
    refresh();
    emit languageChanged();
}

// ---------------------------------------------------------------------------
// The text
// ---------------------------------------------------------------------------
void LyricsController::attach(QQuickTextDocument* document) {
    delete m_highlighter;
    if (!document) return;
    m_highlighter = new Highlighter(document->textDocument());
    m_highlighter->show(m_info);
}

void LyricsController::reload() {
    std::vector<LyricLine> lines;
    TimeSignature meter;
    {
        const auto& p = App::get().project();
        auto g = p.lock();
        lines = p.lyrics;
        meter = p.meter;
    }
    if (lines == m_lines && meter == m_meter) return;
    m_meter = meter;
    refresh();
}

void LyricsController::refresh() {
    std::vector<LyricLine> lines;
    { const auto& p = App::get().project(); auto g = p.lock(); lines = p.lyrics; }
    QStringList words;
    for (const auto& l : lines) words << l.text;
    const QString now = words.join(QLatin1Char('\n'));
    m_spoken = m_language == 0 ? guessLanguage(now) : Language(m_language - 1);
    auto info = analyse(lines, m_spoken);
    std::vector<int> first;
    int at = 0;
    for (const auto& l : lines) { first.push_back(at); at += int(l.text.size()) + 1; }
    // Rows are added and removed at the end: the others only change what they show
    const int was = int(m_lines.size()), is = int(lines.size());
    if (is > was) beginInsertRows({}, was, is - 1);
    else if (is < was) beginRemoveRows({}, is, was - 1);
    m_lines = std::move(lines);
    m_info = std::move(info);
    m_first = std::move(first);
    if (is > was) endInsertRows();
    else if (is < was) endRemoveRows();
    if (std::min(is, was) > 0) emit dataChanged(index(0), index(std::min(is, was) - 1));
    if (now != m_text) { m_text = now; emit textReplaced(); }
    if (m_highlighter) m_highlighter->show(m_info);
    if (m_wait >= is) m_wait = -1;
    emit linesChanged();
    follow();
}

// Something typed or timed: heard at once by the project, and one step of the history when it is finished
void LyricsController::change(const QString& label, const std::function<void(Project&)>& edit) {
    if (m_pending && label != m_label) finish();
    { auto& p = App::get().project(); auto g = p.lock(); edit(p); }
    m_label = label;
    m_pending = true;
    refresh();
    App::get().markModified();
    if (!m_timing) m_rest.start();
}

void LyricsController::edit(const QString& text) {
    if (text == m_text) return;
    const size_t was = m_lines.size();
    m_text = text;              // it is on the screen already
    change(QStringLiteral("Write lyrics"), [&](Project& p) { setText(p, text); });
    if (m_lines.size() != was) finish();        // a step of the history for each line
}

void LyricsController::finish() {
    m_rest.stop();
    if (!m_pending) return;
    m_pending = false;
    App::get().notifyChanged(false);        // the Arrangement and the Score show them too
    App::get().commit(m_label);
}

QString LyricsController::wordToRhyme(int cursor) const {
    const int line = int(std::upper_bound(m_first.begin(), m_first.end(), cursor) - m_first.begin()) - 1;
    if (line < 0 || line >= int(m_lines.size())) return {};
    const QString& t = m_lines[size_t(line)].text;
    const int at = std::clamp(cursor - m_first[size_t(line)], 0, int(t.size()));
    if (at == t.size() && line > 0 && isSung(m_lines[size_t(line) - 1])) return wordsOf(m_lines[size_t(line) - 1].text).value(int(wordsOf(m_lines[size_t(line) - 1].text).size()) - 1);
    if (isHeading(t)) return {};
    const auto letter = [&](int i) { return i >= 0 && i < t.size() && (t[i].isLetter() || t[i] == QLatin1Char('\'') || t[i] == QChar(u'’')); };
    int from = at, to = at;
    while (letter(from - 1)) --from;
    while (letter(to)) ++to;
    return wordsOf(t.mid(from, to - from)).value(0);
}

QVariantList LyricsController::rhymes(const QString& word, int syllables) const {
    QVariantList out;
    for (const auto& r : Speech::get().rhymes(word, m_spoken, syllables)) out << QVariantMap { { QStringLiteral("word"), r.word }, { QStringLiteral("syllables"), r.syllables }, { QStringLiteral("close"), r.close } };
    return out;
}

// ---------------------------------------------------------------------------
// Time
// ---------------------------------------------------------------------------
double LyricsController::heard() const {
    auto& a = App::get();
    const auto& engine = a.engine();
    const double tick = engine.positionTicks();
    if (!engine.isPlaying()) return tick;
    TempoMap map;
    { auto g = a.project().lock(); map = a.project().tempoMap(); }
    return std::max(0., map.after(tick, -engine.latencyMs() / 1000));
}

void LyricsController::follow() {
    const double tick = heard();
    int current = lineAt(m_lines, tick), next = -1, beats = 0;
    if (m_timing) next = m_wait;
    else {
        for (int i = 0; i < int(m_lines.size()); ++i)
            if (const auto& l = m_lines[size_t(i)]; l.tick > tick && isSung(l) && (next < 0 || l.tick < m_lines[size_t(next)].tick)) next = i;
        if (next >= 0 && App::get().engine().isPlaying()) {
            // After a silence, the beats that are left are counted down
            const int from = current >= 0 ? m_lines[size_t(current)].tick : 0, to = m_lines[size_t(next)].tick;
            const int left = int(std::ceil((to - tick) / m_meter.pulseTicks()));
            if (left <= 4 && (current < 0 || !isSung(m_lines[size_t(current)]) || to - from > 2 * m_meter.barTicks())) beats = left;
        }
    }
    if (current >= 0 && tick <= 0 && !App::get().engine().isPlaying() && m_lines[size_t(current)].tick > 0) current = -1;
    if (current == m_current && next == m_next && beats == m_beatsLeft) return;
    m_current = current;
    m_next = next;
    m_beatsLeft = beats;
    emit currentChanged();
}

void LyricsController::goTo(int line) {
    if (line < 0 || line >= int(m_lines.size()) || m_lines[size_t(line)].tick < 0) return;
    const int tick = m_lines[size_t(line)].tick;
    auto& a = App::get();
    bool outside;
    { auto g = a.project().lock(); const auto& p = a.project(); outside = p.looping && (tick < p.loopStart || tick >= p.loopEnd); if (outside) a.project().looping = false; }
    a.engine().setPosition(tick);
    if (outside) { a.notifyChanged(false); emit a.statusMessage(QStringLiteral("Looping is off: this line is outside the section.")); }
    follow();
}

void LyricsController::placeAtPlayhead(int line) {
    const int tick = int(std::lround(heard()));
    change(QStringLiteral("Time a line"), [&](Project& p) { setTime(p.lyrics, line, tick); });
    finish();
}

void LyricsController::nudge(int line, int steps) {
    if (line < 0 || line >= int(m_lines.size()) || m_lines[size_t(line)].tick < 0) return;
    const int tick = std::max(0, m_lines[size_t(line)].tick + steps * TICKS_PER_STEP);
    for (size_t i = 0; i < m_lines.size(); ++i) {       // stays between its neighbours
        const int other = m_lines[i].tick;
        if (other >= 0 && ((int(i) < line && other >= tick) || (int(i) > line && other <= tick))) return;
    }
    change(QStringLiteral("Move a line"), [&](Project& p) { if (line < int(p.lyrics.size())) p.lyrics[size_t(line)].tick = tick; });
}

void LyricsController::clearTime(int line, bool following) {
    if (line < 0 || line >= int(m_lines.size())) return;
    change(following ? QStringLiteral("Forget the times") : QStringLiteral("Forget a time"), [&](Project& p) {
        const size_t end = following ? p.lyrics.size() : std::min(p.lyrics.size(), size_t(line) + 1);
        for (size_t i = size_t(line); i < end; ++i) p.lyrics[i].tick = -1;
    });
    finish();
}

void LyricsController::placeOnSections() {
    finish();
    int placed = 0;
    change(QStringLiteral("Place lyrics on the sections"), [&](Project& p) { placed = lyrics::placeOnSections(p); });
    finish();
    emit App::get().statusMessage(placed ? QStringLiteral("%1 lines placed. Correct them with the wheel, on their times.").arg(placed)
                                         : QStringLiteral("Nothing to place: headings such as [Chorus] must have the name of a section of the Arrangement."));
}

void LyricsController::startFromSections() {
    change(QStringLiteral("Write lyrics"), [](Project& p) { if (p.lyrics.empty()) setText(p, textFromSections(p)); });
    finish();
}

void LyricsController::startTiming(int line) {
    finish();
    if (line < 0 || line >= int(m_lines.size()) || !isSung(m_lines[size_t(line)])) {
        const int from = line;
        line = -1;
        if (from >= 0) line = lineAfter(m_lines, from);
        else for (int i = 0; i < int(m_lines.size()) && line < 0; ++i) if (isSung(m_lines[size_t(i)]) && m_lines[size_t(i)].tick < 0) line = i;
        if (line < 0) line = lineAfter(m_lines, -1);
    }
    if (line < 0) return;
    auto& a = App::get();
    // A bar or two before, to catch the song on its way
    int before = -1;
    for (int i = 0; i < line; ++i) before = std::max(before, m_lines[size_t(i)].tick);
    {
        auto g = a.project().lock();
        m_wasLooping = a.project().looping;
        a.project().looping = false;            // the whole song goes by
    }
    a.notifyChanged(false);
    m_timing = true;
    m_wait = line;
    a.engine().setPosition(before < 0 ? 0 : std::max(0, before - m_meter.barTicks()));
    if (!a.engine().isPlaying()) a.engine().play();
    emit timingChanged();
    follow();
}

void LyricsController::tap() {
    if (!m_timing || m_wait < 0) return;
    const int tick = int(std::lround(heard())), line = m_wait;
    m_wait = lineAfter(m_lines, line);
    change(QStringLiteral("Time the lyrics"), [&](Project& p) { setTime(p.lyrics, line, tick); });
    if (m_wait < 0) stopTiming();
}

void LyricsController::back() {
    if (!m_timing) return;
    int last = (m_wait < 0 ? int(m_lines.size()) : m_wait) - 1;
    while (last >= 0 && !(isSung(m_lines[size_t(last)]) && m_lines[size_t(last)].tick >= 0)) --last;
    if (last < 0) return;
    const int tick = m_lines[size_t(last)].tick;
    m_wait = last;
    change(QStringLiteral("Time the lyrics"), [&](Project& p) { if (last < int(p.lyrics.size())) p.lyrics[size_t(last)].tick = -1; });
    App::get().engine().setPosition(std::max(0, tick - m_meter.barTicks()));
    follow();
}

void LyricsController::stopTiming() {
    if (!m_timing) return;
    m_timing = false;
    m_wait = -1;
    if (m_wasLooping) {
        { auto g = App::get().project().lock(); App::get().project().looping = true; }
        App::get().notifyChanged(false);
    }
    finish();
    emit timingChanged();
    follow();
}

// ---------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------
void LyricsController::importFile() {
    const QString title = QStringLiteral("Open lyrics");
    const QString path = QFileDialog::getOpenFileName(nullptr, title, {}, QStringLiteral("Lyrics (*.txt *.lrc *.cho *.pro *.chordpro *.crd)"));
    if (path.isEmpty()) return;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() > 2'000'000) { QMessageBox::warning(nullptr, title, QStringLiteral("This file could not be read.")); return; }
    const QByteArray raw = f.readAll();
    QString words = QString::fromUtf8(raw);
    if (words.contains(QChar(QChar::ReplacementCharacter))) words = QString::fromLatin1(raw);       // files of older programs
    if (words.startsWith(QChar(QChar::ByteOrderMark))) words.remove(0, 1);
    words.replace(QStringLiteral("\r\n"), QStringLiteral("\n")).replace(QLatin1Char('\r'), QLatin1Char('\n'));
    if (const QString type = QFileInfo(path).suffix().toLower(); type != QLatin1String("txt") && type != QLatin1String("lrc")) words = fromChordPro(words);
    if (!m_lines.empty() && QMessageBox::question(nullptr, title, QStringLiteral("Replace the lyrics of this song? Undo brings them back.")) != QMessageBox::Yes) return;
    finish();
    change(title, [&](Project& p) { if (!fromLrc(p, words)) { p.lyrics.clear(); setText(p, words.trimmed()); } });
    finish();
}

void LyricsController::exportFile(const QString& format) {
    QString content, name;
    {
        const auto& p = App::get().project();
        auto g = p.lock();
        content = format == QLatin1String("lrc") ? toLrc(p) : format == QLatin1String("srt") ? toSrt(p) : lyrics::text(p) + QLatin1Char('\n');
        name = p.title;
    }
    const QString title = QStringLiteral("Save the lyrics");
    if (content.isEmpty()) { QMessageBox::information(nullptr, title, QStringLiteral("The lines have no time yet. Use \"Time the lines\" first: it takes the length of the song.")); return; }
    const QString filter = format == QLatin1String("lrc") ? QStringLiteral("LRC lyrics (*.lrc)") : format == QLatin1String("srt") ? QStringLiteral("Subtitles (*.srt)") : QStringLiteral("Text (*.txt)");
    QString path = QFileDialog::getSaveFileName(nullptr, title, App::userDir() + QLatin1Char('/') + name + QLatin1Char('.') + format, filter);
    if (path.isEmpty()) return;
    if (!path.endsWith(QLatin1Char('.') + format, Qt::CaseInsensitive)) path += QLatin1Char('.') + format;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(content.toUtf8()) < 0 || !f.commit()) QMessageBox::warning(nullptr, title, QStringLiteral("The file could not be written."));
    else emit App::get().statusMessage(QStringLiteral("Lyrics saved"));
}

void LyricsController::copyAll() const {
    QGuiApplication::clipboard()->setText(m_text);
    emit App::get().statusMessage(QStringLiteral("Lyrics copied"));
}

} // namespace halfstar::lyrics
