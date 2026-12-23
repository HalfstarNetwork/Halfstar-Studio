// Does what a hurried user does, at random and without a pause, while another thread plays the
// song: every edit, undo, redo, save and load. Looks for crashes, wrong sound and broken projects.
#include "StressSelfTest.h"
#include "Chops.h"
#include "Feel.h"
#include "KeyChange.h"
#include "Moves.h"
#include "Vary.h"
#include "core/App.h"
#include "core/StepTools.h"
#include "core/Arranging.h"
#include "core/Bounce.h"
#include "core/Chains.h"
#include "core/ClipEditing.h"
#include "core/Extensions.h"
#include "core/Gestures.h"
#include "core/Groups.h"
#include "core/Freeze.h"
#include "core/Layers.h"
#include "core/Mixes.h"
#include "core/PluginOutputs.h"
#include "core/Takes.h"
#include "core/Turns.h"
#include "core/Pads.h"
#include "core/ProjectDoc.h"
#include "core/Modulation.h"
#include "core/NoteEdits.h"
#include "core/NoteEffects.h"
#include "core/Sampling.h"
#include "core/Section.h"
#include "core/Warp.h"
#include "quick/ArrangementExtras.h"
#include "quick/ArrangementView.h"
#include "quick/EffectGraphItem.h"
#include "quick/Hints.h"
#include "quick/LfoItem.h"
#include "quick/PianoRollView.h"
#include "quick/SequencerView.h"
#include "quick/SoundMapItem.h"
#include "quick/StepGraph.h"
#include "quick/TakesItem.h"
#include "quick/WaveShapeItem.h"
#include "ui/TrackActions.h"
#include "../../Plugins/Tools/HalfstarLive/Source/LiveView.h"
#include "../../Plugins/Tools/HalfstarVoice/Source/VoiceView.h"
#include "ScoreView.h"
#include "SheetView.h"

#include <QApplication>
#include <QImage>
#include <QPainter>
#include <QQuickWindow>
#include <QTimer>
#include <QWidget>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <optional>
#include <random>
#include <thread>

namespace halfstar {

// What must always be true of a project
static QString broken(Project& p) {
    std::set<int> ids;
    std::set<QString> names;
    for (const auto& t : p.tracks) {
        if (!ids.insert(t.id).second) return QStringLiteral("two tracks have the id %1").arg(t.id);
        if (!names.insert(t.name.toLower()).second) return QStringLiteral("two tracks are called %1").arg(t.name);
        if (t.output != MASTER_ID && !p.track(t.output)) return QStringLiteral("%1 goes to a track that is gone").arg(t.name);
        if (t.effects.size() > size_t(MAX_EFFECTS_PER_TRACK)) return QStringLiteral("too many effects");
    }
    for (const auto& t : p.tracks) {
        if (p.leadsTo(t.output, t.id) || std::any_of(t.sends.begin(), t.sends.end(), [&](const Send& s) { return p.leadsTo(s.target, t.id); })) return QStringLiteral("%1 goes round in circles").arg(t.name);
        const Track* from = p.track(t.notesFrom);
        if (t.notesFrom && (!from || !from->isInstrument() || !t.isInstrument() || from->notesFrom)) return QStringLiteral("%1 plays the notes of a wrong track").arg(t.name);
        const Track* player = p.track(t.outputOf);
        if (t.outputOf && (!player || !player->isInstrument() || t.kind != TrackKind::Bus)) return QStringLiteral("%1 is the output of a wrong track").arg(t.name);
    }
    ids.clear();
    for (const auto& c : p.clips) {
        if (!ids.insert(c.id).second) return QStringLiteral("two clips have the same id");
        if (!p.track(c.track)) return QStringLiteral("a clip has no track");
        if (c.type == ClipType::Notes && !p.pattern(c.patternId)) return QStringLiteral("a clip has no notes");
        if (c.take < 0 || c.take >= std::max(1, c.takes) || (!c.sung.empty() && int(c.sung.size()) != c.takes)) return QStringLiteral("a clip has lost a take");
        if (const Pattern* pat = c.type == ClipType::Notes ? p.pattern(c.patternId) : nullptr)
            for (const Note& n : pat->notes)
                if (n.key < 0 || n.key > 127 || n.length <= 0 || n.start < 0 || !(n.velocity >= 0 && n.velocity <= 1)) return QStringLiteral("a wrong note: key %1, at %2 for %3, strength %4").arg(n.key).arg(n.start).arg(n.length).arg(n.velocity);
        if (c.length <= 0 || c.start < 0) return QStringLiteral("a clip has a wrong place: %1 + %2").arg(c.start).arg(c.length);
    }
    if (p.loopEnd <= p.loopStart || p.loopStart < 0) return QStringLiteral("wrong loop section");
    return {};
}

// The project as it was left is exported: twice, with one core, saved and opened. It is always the
// same sound. Then some of its tracks are frozen, which is hardly heard. Says what differs, and from when
static QString soundsDifferent(const QString& dir, std::mt19937& rng) {
    auto& a = App::get();
    AudioEngine& e = a.engine();
    QString error;
    QString stems;
    const auto read = [](const QString& path) {
        std::vector<float> out;
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) return out;
        const QByteArray all = file.readAll().mid(44);
        out.resize(size_t(all.size()) / sizeof(float));
        std::memcpy(out.data(), all.constData(), out.size() * sizeof(float));
        return out;
    };
    const auto render = [&](std::vector<float>& out) {
        static unsigned drawn = 1;
        std::srand(++drawn);        // what plugins draw by themselves is never the same
        AudioEngine::ExportOptions o;
        o.part = AudioEngine::ExportOptions::Part::Range;
        { auto g = a.project().lock(); o.from = a.project().loopStart; o.to = std::min(a.project().loopEnd, o.from + 6 * TICKS_PER_BAR); }
        o.tailSeconds = 0.5;
        o.bits = 32;
        o.wavPath = QDir(dir).filePath(QStringLiteral("same.wav"));
        o.stemsDir = stems;
        if (e.exportSong(o, nullptr, &error)) out = read(o.wavPath);
    };
    std::vector<float> first, other;
    const auto compare = [&](const char* how) {
        render(other);
        if (first.size() != other.size()) return QStringLiteral("not as long %1").arg(QLatin1String(how));
        float most = 0;
        size_t at = first.size();
        for (size_t i = 0; i < first.size(); ++i) if (first[i] != other[i]) { at = std::min(at, i); most = std::max(most, std::abs(first[i] - other[i])); }
        return at == first.size() ? QString() : QStringLiteral("another sound %1: from sample %2 of %3, up to %4").arg(QLatin1String(how)).arg(at / 2).arg(first.size() / 2).arg(most);
    };
    render(first);
    if (first.empty()) return QStringLiteral("no export: %1").arg(error);
    float peak = 0;
    for (float v : first) peak = std::max(peak, std::abs(v));
    fprintf(stderr, "     compared: %.1f s, peak %.2f\n", double(first.size()) / 2 / e.sampleRate(), double(peak));
    if (const QString what = compare("the second time"); !what.isEmpty()) return what;
    e.setCores(1);
    if (const QString what = compare("with one core"); !what.isEmpty()) return what;
    const QString path = QDir(dir).filePath(QStringLiteral("same.halfstar"));
    if (!a.saveProject(path, &error) || !a.openProject(path, &error)) return QStringLiteral("cannot save and open: %1").arg(error);
    if (const QString what = compare("once saved and opened"); !what.isEmpty()) return what;

    // The tracks and the buses that go to the master, each in its file, add up to the mix before the master
    {
        std::vector<int> direct;
        {
            auto g = a.project().lock();
            Project& p = a.project();
            p.master.effects.clear();
            p.master.volume = std::sqrt(1.f / 1.4125f);     // changes nothing
            p.master.pan = 0;
            p.master.muted = false;
            const QString ours = QStringLiteral("tr/0/");   // nor does what moves it
            std::erase_if(p.clips, [&](const Clip& c) { return c.type == ClipType::Automation && c.paramId.startsWith(ours); });
            std::erase_if(p.lfos, [&](const Lfo& l) { return l.param.startsWith(ours); });
            for (Macro& m : p.macros) std::erase_if(m.targets, [&](const MacroTarget& t) { return t.param.startsWith(ours); });
            for (size_t i = 0; i < p.tracks.size(); ++i) if (p.tracks[i].output == MASTER_ID) direct.push_back(int(i) + 1);
            ++p.structureVersion;
        }
        a.notifyChanged(true);
        stems = QDir(dir).filePath(QStringLiteral("stems"));
        render(first);
        std::vector<double> sum(first.size(), 0.0);
        for (const int s : direct)
            for (const QString& name : QDir(stems).entryList({ QStringLiteral("%1 - *.wav").arg(s, 2, 10, QLatin1Char('0')) })) {
                const auto one = read(QDir(stems).filePath(name));
                for (size_t i = 0; i < std::min(one.size(), sum.size()); ++i) sum[i] += double(one[i]);
            }
        stems.clear();
        double most = 0;
        size_t at = 0;
        for (size_t i = 0; i < sum.size(); ++i) if (const double off = std::abs(sum[i] - double(first[i])); off > most) { most = off; at = i; }
        if (most > 1e-3) return QStringLiteral("the separate tracks do not add up to the mix: %1 at sample %2 of %3").arg(most).arg(at / 2).arg(sum.size() / 2);
    }

    std::vector<int> some;
    {
        auto g = a.project().lock();
        Project& p = a.project();
        if (p.songLengthTicks() > 40 * TICKS_PER_BAR) return {};
        for (Track& t : p.tracks) {
            t.frozen.clear();
            t.frozenKey.clear();
            if (t.kind != TrackKind::Bus) some.push_back(t.id);
        }
        p.loopStart = 0;            // a recording has the tails of what came before
        ++p.structureVersion;
    }
    a.notifyChanged(true);
    render(first);
    std::shuffle(some.begin(), some.end(), rng);
    some.resize(std::min<size_t>(some.size(), 5));
    // After the last bar, the notes of an instrument are let go, and a recording fades out: a little
    // before it, for a track that is ahead of the others
    const size_t tail = size_t(e.sampleRate() * (0.5f + Track::MAX_DELAY / 1000.f)) * 2;
    double loud = 1e-3;
    for (float v : first) loud += double(v) * double(v);
    QElapsedTimer clock;
    clock.start();
    for (int id : some) {
        if (clock.elapsed() > 40000) break;     // a heavy song: a few tracks are enough
        if (!freeze::track(id, nullptr, &error)) continue;
        render(other);
        double off = 0;
        for (size_t i = 0; i + tail < std::min(first.size(), other.size()); ++i) off += std::pow(double(first[i]) - double(other[i]), 2);
        const double part = std::sqrt(off / loud);
        QString name;
        { auto g = a.project().lock(); name = a.project().track(id)->name; }
        if (part > 0.02) return QStringLiteral("another sound once %1 is frozen: %2 %").arg(name).arg(part * 100);
    }
    return {};
}

// A hand on the editors: it presses, drags, turns the wheel and types anywhere. The song may change
// under it before it lets go
class Hand {
public:
    explicit Hand(std::mt19937& rng) : m_rng(rng) {
        m_window.resize(1100, 620);
        for (CanvasItem* v : std::initializer_list<CanvasItem*> { &m_arrangement, &m_sequencer, &m_roll, &m_score, &m_live, &m_voice, &m_words }) {
            v->setParentItem(m_window.contentItem());
            v->setSize(QSizeF(1100, 520));
            m_views.push_back(v);
        }
        for (CrispItem* v : std::initializer_list<CrispItem*> { &m_lane, &m_overview, &m_steps, &m_effect, &m_lfo, &m_takes, &m_wave, &m_map }) {
            v->setParentItem(m_window.contentItem());
            v->setSize(QSizeF(700, 120));
            m_graphs.push_back(v);
        }
        m_lane.setRoll(&m_roll);
        m_overview.setView(&m_arrangement);
        m_steps.setView(&m_sequencer);
        // Nobody is there to answer the questions, nor to choose in the menus
        QObject::connect(&m_closer, &QTimer::timeout, [] {
            if (QWidget* w = QApplication::activePopupWidget()) w->close();
            if (QWidget* w = QApplication::activeModalWidget()) w->close();
        });
        m_closer.start(5);
    }
    // The graphs show something else, as when another track or another effect is opened
    void look() {
        Project& p = App::get().project();
        int type = 0, lfo = 0;
        QString prefix;
        {
            auto g = p.lock();
            if (p.tracks.empty()) return;
            const Track& t = pick(6) ? p.tracks[size_t(pick(int(p.tracks.size())))] : p.master;
            if (!t.effects.empty()) { const EffectSlot& e = t.effects[size_t(pick(int(t.effects.size())))]; type = int(e.type); prefix = QStringLiteral("fx/%1/%2/").arg(t.id).arg(e.uid); }
            if (!p.lfos.empty()) lfo = p.lfos[size_t(pick(int(p.lfos.size())))].id;
            if (t.isInstrument()) {
                m_wave.setProperty("instrument", int(t.type));
                m_wave.setProperty("prefix", QStringLiteral("tr/%1/p/").arg(t.id));
                m_wave.setProperty("which", pick(2));
                m_wave.setProperty("position", pick(8));
                m_map.setProperty("trackId", t.id);
                m_map.setProperty("position", pick(4) - 1);
                m_map.setProperty("spread", pick(4) - 1);
            }
        }
        if (!prefix.isEmpty()) { m_effect.setEffectType(type); m_effect.setPrefix(prefix); }
        if (lfo) m_lfo.setLfo(lfo);
        m_steps.setMode(pick(8));
    }
    QString act() {
        if (!m_down && pick(12) == 0) look();
        static const Qt::KeyboardModifier mods[] = { Qt::NoModifier, Qt::NoModifier, Qt::NoModifier, Qt::ShiftModifier, Qt::ControlModifier, Qt::AltModifier };
        const Qt::KeyboardModifiers with = mods[pick(6)] | (pick(8) ? Qt::NoModifier : Qt::ShiftModifier);
        if (m_down) {
            const int what = pick(6);
            if (what < 4) mouse(QEvent::MouseMove, near(), Qt::NoButton, with);
            else { m_down = false; mouse(QEvent::MouseButtonRelease, m_at, m_button, with); }
            return name() + QString::fromLatin1(what < 4 ? ": drag" : ": release");
        }
        const int which = pick(int(m_views.size() + m_graphs.size()));
        CrispItem* shown = which < int(m_views.size()) ? static_cast<CrispItem*>(m_views[size_t(which)]) : m_graphs[size_t(which) - m_views.size()];
        m_view = shown;
        CanvasItem* canvas = which < int(m_views.size()) ? m_views[size_t(which)] : nullptr;
        switch (pick(10)) {
        case 0: {
            static const int keys[] = { Qt::Key_Delete, Qt::Key_Left, Qt::Key_Right, Qt::Key_Up, Qt::Key_Down, Qt::Key_Return, Qt::Key_Escape, Qt::Key_Tab, Qt::Key_Home, Qt::Key_End, Qt::Key_A, Qt::Key_C, Qt::Key_V, Qt::Key_X, Qt::Key_D, Qt::Key_B, Qt::Key_1, Qt::Key_2, Qt::Key_5, Qt::Key_Period, Qt::Key_Plus, Qt::Key_Minus, Qt::Key_Backspace, Qt::Key_PageUp, Qt::Key_PageDown };
            const int key = keys[pick(int(std::size(keys)))];
            for (const auto type : { QEvent::KeyPress, QEvent::KeyRelease }) { QKeyEvent e(type, key, with, key < 0x80 ? QString(QChar(key)).toLower() : QString()); QCoreApplication::sendEvent(m_view, &e); }
            return name() + QStringLiteral(": key %1").arg(key, 0, 16);
        }
        case 1: {
            m_at = place();
            QWheelEvent e(m_at, m_at, {}, QPoint(0, pick(2) ? 120 : -120), Qt::NoButton, with, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(m_view, &e);
            return name() + QStringLiteral(": wheel");
        }
        case 2:
            if (canvas) { if (pick(2)) canvas->setZoomX(pick(101) / 100.0); else canvas->setZoomY(pick(101) / 100.0); canvas->setScrollX(pick(int(canvas->contentWidth()) + 1)); canvas->setScrollY(pick(int(canvas->contentHeight()) + 1)); }
            return name() + QStringLiteral(": scroll");
        case 3: {
            QImage picture(m_view->size().toSize(), QImage::Format_ARGB32_Premultiplied);
            QPainter p(&picture);
            shown->paint(&p);
            return name() + QStringLiteral(": paint");
        }
        case 4: m_at = place(); mouse(QEvent::MouseButtonDblClick, m_at, Qt::LeftButton, with); mouse(QEvent::MouseButtonRelease, m_at, Qt::LeftButton, with); return name() + QStringLiteral(": double click");
        default:
            m_at = place();
            m_button = pick(5) ? Qt::LeftButton : pick(2) ? Qt::RightButton : Qt::MiddleButton;
            m_down = true;
            mouse(QEvent::MouseButtonPress, m_at, m_button, with);
            return name() + QStringLiteral(": press");
        }
    }

private:
    int pick(int n) { return n <= 0 ? 0 : int(m_rng() % unsigned(n)); }
    QString name() const { return QString::fromLatin1(m_view->metaObject()->className()); }
    QPointF place() { return { double(pick(int(m_view->width()))), double(pick(int(m_view->height()))) }; }
    QPointF near() { m_at += QPointF(pick(161) - 80, pick(81) - 40); return m_at; }     // past the edges too
    void mouse(QEvent::Type type, QPointF at, Qt::MouseButton button, Qt::KeyboardModifiers with) {
        QMouseEvent e(type, at, at, at, button, type == QEvent::MouseButtonRelease ? Qt::NoButton : m_button, with);
        QCoreApplication::sendEvent(m_view, &e);
    }
    std::mt19937& m_rng;
    QQuickWindow m_window;
    ArrangementView m_arrangement;
    SequencerView m_sequencer;
    PianoRollView m_roll;
    score::ScoreView m_score;
    LiveView m_live;
    VoiceView m_voice;
    lyrics::SheetView m_words;
    VelocityView m_lane;
    SongOverview m_overview;
    StepGraph m_steps;
    EffectGraphItem m_effect;
    LfoItem m_lfo;
    TakesItem m_takes;
    WaveShapeItem m_wave;
    SoundMapItem m_map;
    std::vector<CanvasItem*> m_views;
    std::vector<CrispItem*> m_graphs;
    QQuickItem* m_view = nullptr;
    QPointF m_at;
    Qt::MouseButton m_button = Qt::LeftButton;
    bool m_down = false;
    QTimer m_closer;
};

int runStressSelfTest(int seconds, unsigned seed) {
    auto& a = App::get();
    std::mt19937 rng(seed);
    auto pick = [&](int n) { return n <= 0 ? 0 : int(rng() % unsigned(n)); };
    a.newProject(QStringLiteral("halfstar.trap"));
    a.engine().prepareOffline();
    a.engine().setCores(3, true);

    std::atomic<bool> run { true };
    std::atomic<int> bad { 0 };
    std::atomic<long long> blocks { 0 };
    std::thread audio([&] {
        std::vector<float> out(2 * 512);
        while (run) {
            a.engine().audioCallback(out.data(), 512);
            for (float v : out) if (!std::isfinite(v) || std::abs(v) > 64.f) { ++bad; break; }
            ++blocks;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));   // as a sound card does
        }
    });
    a.engine().play();

    QStringList templates;
    for (const auto& t : Extensions::get().templates) templates << t.id;
    const auto effects = nativeEffects();
    const auto instruments = nativeInstruments();
    const auto chainList = chains::list();
    const Hints hints;          // the editors talk to it
    std::optional<Hand> hand(std::in_place, rng);
    clips::Clipboard board;
    QString failure, last;
    long long count = 0;
    QElapsedTimer clock;
    clock.start();
    while (clock.elapsed() < seconds * 1000 && failure.isEmpty()) {
        ++count;
        int track = 0, clip = 0;
        clips::Ids some;
        {
            auto g = a.project().lock();
            const auto& p = a.project();
            if (!p.tracks.empty()) track = p.tracks[size_t(pick(int(p.tracks.size())))].id;
            if (!p.clips.empty()) clip = p.clips[size_t(pick(int(p.clips.size())))].id;
            for (const auto& c : p.clips) if (pick(5) == 0) some.insert(c.id);
        }
        auto edit = [&](const char* name, bool structural, const std::function<void(Project&)>& fn) {
            last = QString::fromLatin1(name);
            { auto g = a.project().lock(); fn(a.project()); }
            a.notifyChanged(structural);
            a.commit(last);
        };
        switch (pick(100)) {
        default: last = hand->act(); if (clip && pick(12) == 0) a.openPianoRoll(clip, 0); break;
        case 70: if (pick(3) == 0) edit("change the key", true, [&](Project& p) {
            keychange::Change c;
            c.by = pick(25) - 12;
            c.scale = pick(2) ? ScaleType(pick(int(ScaleType::Count))) : ScaleType::None;
            c.section = pick(2) && p.clips.size() < 250;
            for (const Track& t : p.tracks) if (keychange::melodic(t) && pick(4)) c.tracks.insert(t.id);
            keychange::apply(p, c);
        }); break;
        case 71: edit("transition", true, [&](Project& p) {
            if (p.tracks.size() >= 24 || p.clips.size() >= 300) return;
            QString problem;
            std::vector<int> places { (1 + pick(8)) * TICKS_PER_BAR };
            if (pick(2)) places.push_back(places[0] + (1 + pick(4)) * TICKS_PER_BAR);
            moves::write(p, moves::Move(pick(int(moves::Move::Count))), pick(3) ? track : MASTER_ID, places, (1 + pick(16)) * PPQ / 2, pick(2), &problem);
        }); break;
        case 72: edit("feel", false, [&](Project& p) { const Clip* c = p.clip(clip); if (Pattern* pat = c ? p.pattern(c->patternId) : nullptr; pat && !feel::known().empty()) feel::apply(*pat, c->start, feel::known()[size_t(pick(int(feel::known().size())))], float(pick(101)) / 100.f, float(pick(101)) / 100.f); }); break;
        case 73: edit("variation", false, [&](Project& p) {
            const Clip* c = p.clip(clip);
            Pattern* pat = c ? p.pattern(c->patternId) : nullptr;
            if (!pat) return;
            variations::Music m;
            m.drums = pick(2);
            m.root = p.scaleRoot;
            m.scale = p.scale;
            m.length = pat->length;
            pat->notes = variations::vary(pat->notes, m, float(pick(101)) / 100.f, rng());
        }); break;
        case 74: edit("chop", true, [&](Project& p) {
            const Track* t = p.track(track);
            if (!t || t->samplePath.isEmpty() || t->type == InstrumentType::SoundFont || p.tracks.size() >= 24 || p.clips.size() >= 300) return;
            chops::Options o;
            o.style = pick(3);
            o.seed = rng();
            o.hold = pick(2);
            chops::write(p, QStringLiteral("Chop"), QString(t->samplePath), 48.f + float(pick(240)) / 10.f, o);
        }); break;
        case 66: edit("sung again", true, [&](Project& p) {
            const Clip* c = p.clip(clip);
            if (!c || c->type != ClipType::Audio || p.clips.size() >= 300) return;
            takes::Recording r;
            r.path = c->audioPath;
            r.start = std::max(0, c->start + (pick(9) - 4) * PPQ);
            r.length = 1 + pick(3 * TICKS_PER_BAR);
            r.loopStart = p.loopStart;
            r.loopEnd = p.loopEnd;
            r.wraps = pick(3);
            const int on = c->track;
            if (pick(3)) takes::place(p, on, r); else takes::punch(p, on, r);
        }); break;
        case 67: edit("best of the takes", true, [&](Project& p) {
            const auto all = takes::passage(p, clip);
            if (all.parts.empty() || p.clips.size() >= 300) return;
            const int from = all.from + pick(all.to - all.from), to = from + 1 + pick(all.to - from);
            if (pick(6) || p.tracks.size() >= 24) takes::use(p, clip, from, to, pick(all.count), [](const Clip&) { return 8 * TICKS_PER_BAR; });
            else takes::apart(p, clip, pick(all.count));
        }); break;
        case 68: edit("part of the sound", true, [&](Project& p) {
            Track* t = p.track(track);
            if (!t || t->effects.empty()) return;
            EffectSlot& e = t->effects[size_t(pick(int(t->effects.size())))];
            e.amount = pick(3) ? float(pick(101)) / 100.f : 1.f;
            e.part = EffectPart(pick(5));
            e.split = 40.f + float(pick(4000));
            e.trim = float(pick(25) - 12);
        }); break;
        case 69: edit("tuning", false, [&](Project& p) { p.tuning = {}; if (pick(3)) { p.tuning.a4 = 415 + pick(50); p.tuning.root = pick(12); if (pick(2)) { p.tuning.name = QStringLiteral("Nineteen"); for (int i = 1; i <= 19; ++i) p.tuning.steps.push_back(1200.0 * i / 19); } } }); break;
        case 63: edit("layers", true, [&](Project& p) {
            const int what = pick(4), other = p.tracks.empty() ? 0 : p.tracks[size_t(pick(int(p.tracks.size())))].id;
            if (what == 0 && p.tracks.size() < 24) layers::add(p, track, instruments[size_t(pick(int(instruments.size())))], QStringLiteral("Layer"));
            else if (what == 1 && p.clips.size() < 300) layers::takeNotes(p, track, pick(2) == 1);
            else layers::follow(p, track, pick(4) ? other : 0);
        }); break;
        case 64: edit("plugin outputs", true, [&](Project& p) { if (const Track* t = p.track(track); t && t->isInstrument() && p.tracks.size() < 24) outputs::add(p, track, 1 + pick(3), QStringLiteral("Output")); }); break;
        case 65: edit("mixes", true, [&](Project& p) {
            const int what = pick(5);
            if (p.mixes.empty() || (what == 0 && p.mixes.size() < 5)) mixes::add(p);
            else if (what == 1) mixes::remove(p, p.mixes[size_t(pick(int(p.mixes.size())))].id);
            else mixes::go(p, p.mixes[size_t(pick(int(p.mixes.size())))].id);
        }); break;
        case 59: edit("note effects", true, [&](Project& p) {
            Track* t = p.track(track);
            const auto& types = Extensions::get().noteEffects;
            if (!t || !t->isInstrument() || types.empty()) return;
            if (!t->noteEffects.empty() && (pick(3) == 0 || t->noteEffects.size() >= size_t(MAX_NOTE_EFFECTS))) t->noteEffects.erase(t->noteEffects.begin() + pick(int(t->noteEffects.size())));
            else t->noteEffects.insert(t->noteEffects.begin() + pick(int(t->noteEffects.size()) + 1), notefx::make(p, types[size_t(pick(int(types.size())))].id));
            for (NoteSlot& s : t->noteEffects) {
                s.bypass = pick(5) == 0;
                const auto& infos = notefx::paramsOf(s.type);
                for (size_t i = 0; i < infos.size(); ++i) if (pick(3) == 0) s.params[i] = infos[i].toValue(float(pick(101)) / 100.f);
            }
            p.pruneLinks();
        }); break;
        case 60: if (pick(3) == 0) edit("write note effects", true, [&](Project& p) { notefx::write(p, track); }); break;
        case 0: if (a.project().tracks.size() < 24) { last = QStringLiteral("add track"); addTrack(pick(4) ? TrackKind::Instrument : pick(2) ? TrackKind::Bus : TrackKind::Audio, instruments[size_t(pick(int(instruments.size())))], QStringLiteral("Track")); } break;
        case 1: if (a.project().tracks.size() > 3) edit("remove track", true, [&](Project& p) { p.removeTrack(track); }); break;
        case 2: { last = QStringLiteral("move track"); int before; { auto g = a.project().lock(); before = pick(4) && !a.project().tracks.empty() ? a.project().tracks[size_t(pick(int(a.project().tracks.size())))].id : 0; } moveTrack(track, before); break; }
        case 3: last = QStringLiteral("add effect"); addEffectToTrack(track, nativeProvides(effects[size_t(pick(int(effects.size())))])); break;
        case 4: edit("remove effect", true, [&](Project& p) { if (Track* t = p.track(track); t && !t->effects.empty()) t->effects.erase(t->effects.begin() + pick(int(t->effects.size()))); }); break;
        case 5: edit("move clips", false, [&](Project& p) { std::vector<Clip> from; for (int id : some) from.push_back(*p.clip(id)); clips::move(p, from, (pick(9) - 4) * TICKS_PER_BAR, pick(5) - 2); }); break;
        case 6: edit("duplicate clips", true, [&](Project& p) { if (p.clips.size() < 300) clips::duplicate(p, some, TICKS_PER_BAR * (1 + pick(4)), pick(2)); }); break;
        case 7: edit("delete clips", true, [&](Project& p) { if (p.clips.size() > 8) clips::remove(p, some); }); break;
        case 8: edit("split", true, [&](Project& p) { if (const Clip* c = p.clip(clip); c && p.clips.size() < 300) clips::split(p, clip, c->start + pick(c->length)); }); break;
        case 9: { auto g = a.project().lock(); board = clips::copy(a.project(), some); break; }
        case 10: edit("paste", true, [&](Project& p) { if (p.clips.size() < 300) clips::paste(p, board, pick(32) * TICKS_PER_BAR); }); break;
        case 11: if (pick(3) == 0) { edit("length of a row", false, [&](Project& p) { if (Clip* c = p.clip(clip)) if (Pattern* pat = p.pattern(c->patternId)) steps::setLength(*pat, 1 + int(pick(40))); }); break; }
                 edit("clip settings", false, [&](Project& p) { if (Clip* c = p.clip(clip)) { c->muted = pick(3) == 0; c->transpose = pick(25) - 12; c->fadeIn = pick(96); c->length = std::max(TICKS_PER_STEP, c->length + (pick(5) - 2) * PPQ); } }); break;
        case 12: edit("section", false, [&](Project& p) { p.loopStart = pick(12) * TICKS_PER_BAR; p.loopEnd = p.loopStart + (1 + pick(8)) * TICKS_PER_BAR; p.looping = pick(4); }); break;
        case 13: edit("duplicate section", true, [&](Project& p) { if (p.songLengthTicks() < 100 * TICKS_PER_BAR && p.clips.size() < 300) arranging::duplicateTime(p, p.loopStart, p.loopEnd); }); break;
        case 14: edit("remove bars", true, [&](Project& p) { if (p.songLengthTicks() > 24 * TICKS_PER_BAR) arranging::removeTime(p, p.loopStart, p.loopEnd); }); break;
        case 15: case 16: case 17: {
            last = QStringLiteral("write notes");
            const int id = a.clipForSection(track, true);
            auto g = a.project().lock();
            const Clip* c = a.project().clip(id);
            if (Pattern* p = c ? a.project().pattern(c->patternId) : nullptr; p && p->notes.size() < 400) {
                Note n; n.start = pick(p->length / TICKS_PER_STEP) * TICKS_PER_STEP; n.length = TICKS_PER_STEP * (1 + pick(16)); n.key = 30 + pick(60); n.roll = pick(6) ? 1 : 2 + pick(6); n.slide = !pick(8);
                p->notes.push_back(n);
            }
            break;
        }
        case 18: { const int id = a.clipForSection(track, false); auto g = a.project().lock(); const Clip* c = a.project().clip(id); if (Pattern* p = c ? a.project().pattern(c->patternId) : nullptr) { steps::shift(*p, pick(9) - 4); steps::humanize(*p, 0.2f, rng()); if (pick(4) == 0) p->notes.clear(); } break; }
        case 19: edit("write repeats", false, [&](Project& p) { section::SectionClip s; if (section::active(p, track, 0, &s)) if (Pattern* pat = p.pattern(s.patternId); pat && pat->notes.size() < 100) section::unroll(*pat, s.to - s.from); }); break;
        case 58: edit("write lyrics", false, [&](Project& p) { if (p.lyrics.size() < 60) p.lyrics.insert(p.lyrics.begin() + pick(int(p.lyrics.size()) + 1), { p.newId(), pick(3) ? pick(p.songLengthTicks() + 1) : -1, pick(5) ? QStringLiteral("la la") : QStringLiteral("[Chorus]") }); else p.lyrics.clear(); }); break;
        case 20: last = QStringLiteral("undo"); for (int i = pick(6); i >= 0; --i) a.undo(); break;
        case 21: last = QStringLiteral("redo"); for (int i = pick(6); i >= 0; --i) a.redo(); break;
        case 22: a.engine().togglePlay(); if (!a.engine().isPlaying()) a.engine().play(); break;
        case 23: a.engine().setPosition(pick(20 * TICKS_PER_BAR)); break;
        case 24:
            if (!pick(3)) a.engine().setNoteRepeat(pick(3) * 12);
            a.engine().liveNote(track, 36 + pick(44), 0.8f, pick(2), pick(2));
            break;
        case 25: case 26: { auto g = a.project().lock(); if (Track* t = a.project().track(track)) { t->volume = float(pick(100)) / 100.f; t->pan = float(pick(200) - 100) / 100.f; t->muted = !pick(5); t->solo = !pick(9); if (!t->params.empty() && (isNative(t->type) || t->type == InstrumentType::Sampler || pads::is(*t))) { const auto infos = instrumentParams(t->type); const size_t i = size_t(pick(int(infos.size()))); if (i < t->params.size()) t->params[i] = infos[i].toValue(float(pick(101)) / 100.f); } } break; }
        case 27: case 28: { auto g = a.project().lock(); if (Track* t = a.project().track(track); t && !t->effects.empty()) { auto& e = t->effects[size_t(pick(int(t->effects.size())))]; const auto infos = effectParams(e.type); if (!infos.empty()) { const size_t i = size_t(pick(int(infos.size()))); if (i < e.params.size()) e.params[i] = infos[i].toValue(float(pick(101)) / 100.f); } e.bypass = !pick(6); } break; }
        case 29: edit("route", true, [&](Project& p) { Track* t = p.track(track); if (!t || p.tracks.empty()) return; const Track& to = p.tracks[size_t(pick(int(p.tracks.size())))]; if (to.id != track) { const bool bus = to.kind == TrackKind::Bus && !to.outputOf && !p.leadsTo(to.id, track); if (pick(2)) t->output = bus ? to.id : MASTER_ID; else if (t->sends.size() < 4 && bus) t->sends.push_back({ to.id, 0.5f }); } }); break;
        case 36: edit("lfo", false, [&](Project& p) { if (p.lfos.size() < 40) if (const int id = modulation::addLfo(p, pick(5) ? QStringLiteral("tr/%1/vol").arg(track) : modulation::macroParam(pick(MACRO_COUNT)))) for (auto& l : p.lfos) if (l.id == id) { l.values[modulation::LfoP::Shape] = float(pick(int(modulation::LfoShape::Count))); l.values[modulation::LfoP::Way] = float(pick(3)); l.points = modulation::drawnShapes()[size_t(pick(int(modulation::drawnShapes().size())))].points; l.values[modulation::LfoP::Rate] = float(pick(14)); } }); break;
        case 37: edit("macro", false, [&](Project& p) { const int n = pick(MACRO_COUNT); modulation::link(p, n, QStringLiteral("tr/%1/%2").arg(track).arg(pick(2) ? QStringLiteral("pan") : QStringLiteral("p/%1").arg(pick(12)))); modulation::setValue(p, modulation::macroParam(n), float(pick(101)) / 100.f); }); break;
        case 38: edit("remove lfo", false, [&](Project& p) { if (!p.lfos.empty()) modulation::removeLfo(p, p.lfos[size_t(pick(int(p.lfos.size())))].id); }); break;
        case 46: case 47: last = QStringLiteral("gesture"); Gestures::instance().set(QStringLiteral("tr/%1/%2").arg(track).arg(pick(2) ? QStringLiteral("vol") : QStringLiteral("bend")), float(pick(100)) / 100.f, pick(2)); break;
        case 48: last = QStringLiteral("write"); if (pick(3)) Gestures::instance().finishAll(); else Gestures::instance().setWriting(a.project().clips.size() < 300 && pick(3)); break;
        case 49: last = QStringLiteral("group"); if (a.project().tracks.size() < 24) groupTrack(track); break;
        case 50: edit("groups", true, [&](Project& p) { const int other = p.tracks[size_t(pick(int(p.tracks.size())))].id; if (pick(3) == 0) groups::leave(p, track); else if (pick(4) == 0) groups::dissolve(p, track); else groups::join(p, track, other); }); break;
        case 51: last = QStringLiteral("fold"); foldGroup(track, pick(2)); break;
        case 57: edit("warp", true, [&](Project& p) {
            Clip* c = p.clip(clip);
            if (!c || c->type != ClipType::Audio) return;
            const int what = pick(4);
            if (what == 0) warp::tighten(*c, { 0.1, 0.32, 0.6, 0.61, 1.2, 1.9 }, 24, 1, p.bpm);
            else if (what == 1) warp::add(*c, pick(800));
            else if (what == 2) warp::move(*c, size_t(pick(4)), pick(800));
            else warp::remove(*c, size_t(pick(4)));
        }); break;
        case 55: last = QStringLiteral("launch"); { std::vector<std::pair<int, int>> what; { auto g = a.project().lock(); for (const Clip& c : a.project().clips) if (c.type != ClipType::Automation && pick(4) == 0) what.push_back({ c.track, pick(4) ? c.id : 0 }); } a.engine().launch(what, pick(3) * PPQ); } break;
        case 56: last = QStringLiteral("leave live"); if (pick(2)) a.engine().leaveLive(); else { const auto heard = a.engine().heardLive(); if (a.project().clips.size() < 200) edit("keep live", true, [&](Project& p) { live::write(p, heard); }); } break;
        case 54: edit("tempo change", false, [&](Project& p) { if (p.tempos.size() > 5 || !pick(3)) { if (!p.tempos.empty()) p.tempos.erase(p.tempos.begin() + pick(int(p.tempos.size()))); } else p.addTempo({ pick(20) * TICKS_PER_BAR, 60.0 + pick(120), pick(2) == 1 }); }); break;
        case 53: edit("time signature", false, [&](Project& p) { static const TimeSignature all[] = { { 4, 4 }, { 3, 4 }, { 6, 8 }, { 7, 8 }, { 5, 4 } }; section::setMeter(p, all[pick(5)]); }); break;
        case 52: edit("split, join, mute notes", false, [&](Project& p) {
            const Clip* c = p.clip(clip);
            Pattern* pat = c ? p.pattern(c->patternId) : nullptr;
            if (!pat) return;
            std::set<int> some;
            for (int i = 0; i < int(pat->notes.size()); ++i) if (pick(2)) some.insert(i);
            const int what = pick(3);
            if (what == 0) noteedits::split(pat->notes, some, pick(pat->length + 1));
            else if (what == 1) noteedits::join(pat->notes, some);
            else noteedits::toggleMute(pat->notes, some);
        }); break;
        case 30: { last = QStringLiteral("automation"); static const char* names[] = { "vol", "pan" }; if (a.project().clips.size() < 300) a.createAutomation(QStringLiteral("tr/%1/%2").arg(track).arg(QLatin1String(names[pick(2)]))); break; }
        case 31: {
            last = QStringLiteral("save and load");
            auto g = a.project().lock();
            const QJsonObject o = a.project().toJson();
            // As it goes to the others in a session
            const doc::Doc all = doc::flatten(o), sent = doc::flatten(doc::build(all, o));
            for (auto it = all.begin(); it != all.end() && failure.isEmpty(); ++it) if (sent.value(it.key(), QJsonValue::Undefined) != it.value()) failure = QStringLiteral("a session changes %1").arg(it.key());
            Project q;
            if (!q.fromJson(o)) failure = QStringLiteral("a saved project cannot be opened");
            else {
                const QStringList before = QString::fromUtf8(QJsonDocument(o).toJson()).split(QLatin1Char('\n')), after = QString::fromUtf8(QJsonDocument(q.toJson()).toJson()).split(QLatin1Char('\n'));
                for (int i = 0; i < std::max(before.size(), after.size()) && failure.isEmpty(); ++i)
                    if (before.value(i) != after.value(i)) failure = QStringLiteral("a project changes when it is saved and opened, line %1: %2 -> %3").arg(i).arg(before.value(i).trimmed(), after.value(i).trimmed());
            }
            break;
        }
        case 32: if (pick(12) == 0 && !templates.isEmpty()) { last = QStringLiteral("new project"); a.newProject(templates[pick(int(templates.size()))]); a.engine().play(); } break;
        case 33: last = QStringLiteral("groove"); if (!Extensions::get().grooves.isEmpty() && a.project().tracks.size() < 24) arranging::applyGroove(Extensions::get().grooves[pick(int(Extensions::get().grooves.size()))], { pick(2) == 1, pick(2) == 1 }); break;
        case 34: {   // a sound of the project as an audio clip
            last = QStringLiteral("audio clip");
            auto g = a.project().lock();
            Project& p = a.project();
            const Track* from = p.track(track);
            if (!from || from->samplePath.isEmpty() || p.clips.size() >= 300) break;
            Clip c;
            c.type = ClipType::Audio;
            c.audioPath = from->samplePath;
            for (const auto& t : p.tracks) if (t.kind == TrackKind::Audio) c.track = t.id;
            if (!c.track) break;
            c.id = p.newId();
            c.start = pick(8) * TICKS_PER_BAR;
            c.length = TICKS_PER_BAR;
            c.sourceBpm = 60 + pick(120);
            c.tempoSync = pick(2);
            p.clips.push_back(c);
            ++p.structureVersion;
            g.unlock();
            a.notifyChanged(true);
            a.commit(last);
            break;
        }
        case 39: edit("automation shapes", false, [&](Project& p) {
            for (Clip& c : p.clips) if (c.type == ClipType::Automation && !pick(3)) {
                c.points.clear();
                for (int k = 1 + pick(5), at = 0; k; --k, at += pick(3 * PPQ)) c.points.push_back({ at, float(pick(101)) / 100.f, float(pick(201) - 100) / 100.f, !pick(4) });
            }
        }); break;
        case 40: edit("chances", false, [&](Project& p) { const Clip* c = p.clip(clip); if (Pattern* pat = c ? p.pattern(c->patternId) : nullptr) for (Note& n : pat->notes) n.chance = pick(2) ? 1.f : float(pick(101)) / 100.f; }); break;
        case 61: edit("turns", false, [&](Project& p) { const Clip* c = p.clip(clip); if (Pattern* pat = c ? p.pattern(c->patternId) : nullptr) for (Note& n : pat->notes) { turns::set(n, turns::all()[size_t(pick(int(turns::all().size())))]); n.pan = float(pick(201) - 100) / 100.f; n.fine = float(pick(201) - 100); } }); break;
        case 62: edit("track timing", true, [&](Project& p) { if (Track* t = p.track(track); t && track != MASTER_ID) { t->delay = float(pick(201) - 100); for (Send& s : t->sends) s.pre = pick(2); } }); break;
        case 41: if (!chainList.isEmpty()) { const auto effects = chains::load(chainList[pick(int(chainList.size()))]); edit("effect chain", true, [&](Project& p) { chains::apply(p, track, effects, pick(3) > 0); }); } break;
        case 42: edit("takes", true, [&](Project& p) { if (Clip* c = p.clip(clip); c && c->type == ClipType::Audio) { if (c->takes == 1) { c->takes = 4; c->takeLength = TICKS_PER_BAR; } takes::choose(*c, pick(4)); } }); break;
        case 43: {
            last = QStringLiteral("freeze");
            bool frozen;
            { auto g = a.project().lock(); const Track* t = a.project().track(track); frozen = t && !t->frozen.isEmpty(); if (a.project().songLengthTicks() > 40 * TICKS_PER_BAR || pick(6)) break; }
            QString error;
            if (frozen) freeze::thaw(track);
            else if (pick(3) || a.project().tracks.size() >= 24) freeze::track(track, nullptr, &error);
            else if (pick(2)) bounce::track(track, nullptr, &error);
            else bounce::clip(clip, nullptr, &error);
            a.engine().play();
            break;
        }
        case 35: edit("slices", true, [&](Project& p) {
            const Clip* c = p.clip(clip);
            if (c && c->type == ClipType::Audio && p.tracks.size() < 24) sampling::clipToSampler(p, clip, { 0.f, 0.2f + float(pick(30)) / 100.f, 0.7f }, 0.5 + pick(4));
            else if (Track* t = p.track(track); t && t->type == InstrumentType::Sampler && t->isInstrument()) { t->params[SamplerP::Slices] = sampling::BY_HAND; t->slicePoints = { 0.f, float(pick(99)) / 100.f }; }
        }); break;
        case 44: if (a.project().tracks.size() < 24) { last = QStringLiteral("add drum pads"); addTrack(TrackKind::Instrument, InstrumentType::DrumPads, QStringLiteral("Drums")); } break;
        case 45: edit("pads", true, [&](Project& p) {
            Track* t = p.track(track);
            if (!t || !pads::is(*t)) return;
            if (pick(4) == 0) {
                const int pad = pick(pads::COUNT);
                pads::setSounds(*t, pad, pads::sounds(*t, pad) + pads::sounds(*t, pick(pads::COUNT)));
                pads::setPick(*t, pad, pick(PadMore::PickCount));
                pads::setMuted(*t, pick(pads::COUNT), !pick(3));
                pads::setSolo(*t, pick(pads::COUNT), !pick(4), pick(2));
                if (p.tracks.size() < 24) outputs::add(p, track, 1 + pick(pads::COUNT), QStringLiteral("Pad"));
            } else if (pick(3)) pads::swap(p, track, pick(pads::COUNT), pick(pads::COUNT));
            else if (const auto all = pads::kits(); !all.isEmpty()) pads::loadKit(*t, all[pick(int(all.size()))].plugin);
        }); break;
        }
        a.selectClips(some);
        if (count % 7 == 0) QCoreApplication::processEvents();
        { auto g = a.project().lock(); if (failure.isEmpty()) failure = broken(a.project()); }
        if (bad && failure.isEmpty()) failure = QStringLiteral("the sound went wrong");
    }
    hand.reset();
    run = false;
    audio.join();
    // One song out of three is shared: undo then only takes back what was done here
    if (seed % 3 == 0 && failure.isEmpty()) {
        Gestures::instance().finishAll();
        a.commit(QStringLiteral("before"));
        a.loadShared(a.project().toJson());
    }
    // Far back in the history and forth again: the same song, and a sound one at each step
    if (failure.isEmpty()) {
        Gestures::instance().finishAll();
        a.commit(QStringLiteral("last"));
        // (a shared song keeps its notes and its clips in another order)
        const auto now = [&] {
            QStringList out;
            const doc::Doc all = doc::flatten(a.project().toJson());
            for (auto it = all.begin(); it != all.end(); ++it) out << it.key() + QStringLiteral(" = ") + QString::fromUtf8(QJsonDocument(QJsonArray { it.value() }).toJson(QJsonDocument::Compact));
            for (const Pattern& pat : a.project().patterns) out << QStringLiteral("%1 notes in %2").arg(pat.notes.size()).arg(pat.id);
            std::sort(out.begin(), out.end());
            return out;
        };
        const QStringList here = now();
        std::vector<QStringList> seen;
        int back = 0;
        for (; back < 60 && a.canUndo() && failure.isEmpty(); ++back) {
            if (back < 12) seen.push_back(now());
            a.undo();
            auto g = a.project().lock();
            if (const QString what = broken(a.project()); !what.isEmpty()) failure = QStringLiteral("after %1 undos, %2").arg(back + 1).arg(what);
        }
        for (; back > 0 && failure.isEmpty(); --back) {
            a.redo();
            if (back <= int(seen.size()) && now() != seen[size_t(back - 1)]) failure = QStringLiteral("a step that is done again is not the same (%1 from the end: %2)").arg(back).arg(a.history().value(a.historyIndex()));
        }
        const QStringList again = now();
        for (int i = 0; i < std::max(here.size(), again.size()) && (failure.isEmpty() || failure.startsWith(QLatin1String("a step"))); ++i)
            if (here.value(i) != again.value(i)) { failure += QStringLiteral(" undone and done again, line %1: %2 -> %3").arg(i).arg(here.value(i).trimmed(), again.value(i).trimmed()); break; }
    }
    QJsonObject left;           // to be compared at the end
    { Gestures::instance().finishAll(); auto g = a.project().lock(); left = a.project().toJson(); }
    // Stopped, it falls silent: whatever was done to the notes that sounded, none of them stays
    if (failure.isEmpty()) {
        std::vector<float> out(2 * 512);
        const auto level = [&](double secondsLeft) {
            float most = 0;
            const int blocks = int(secondsLeft * a.engine().sampleRate() / 512);
            for (int i = 0; i < blocks; ++i) {
                a.engine().audioCallback(out.data(), 512);
                if (i >= blocks - 40) for (const float v : out) most = std::max(most, std::abs(v));
            }
            return most;
        };
        std::vector<int> ids;
        {
            auto g = a.project().lock();
            for (Track& t : a.project().tracks) {
                ids.push_back(t.id);
                t.effects.clear();          // an echo may be held, that is what it is for
                t.muted = t.solo = false;
                t.volume = 0.8f;
            }
            a.project().master.effects.clear();
            a.project().lfos.clear();
        }
        a.notifyChanged(true);
        for (const int id : ids) for (int k = 0; k < 128; ++k) a.engine().liveNote(id, k, 0, false);
        a.engine().stop();
        if (const float left = level(30); left > 2e-3f) {
            QStringList who;
            for (const int id : ids) {
                { auto g = a.project().lock(); for (Track& t : a.project().tracks) t.muted = t.id != id; }
                if (level(0.6) > 1e-3f) { auto g = a.project().lock(); const Track* t = a.project().track(id); who << QStringLiteral("%1 (%2)").arg(t->name, nativeProvides(t->type)); }
            }
            { auto g = a.project().lock(); for (Track& t : a.project().tracks) t.muted = false; }
            failure = QStringLiteral("half a minute after stop it still sounds: %1").arg(who.join(QStringLiteral(", ")));
        }
        a.engine().stop();
        if (const float left = level(0.5); failure.isEmpty() && left > 1e-3f) failure = QStringLiteral("stop pressed twice is not silent");
    }
    a.engine().stop();
    if (failure.isEmpty()) {
        Project again;
        again.fromJson(left);
        a.project().adopt(again);
        a.notifyChanged(true);
        const QTemporaryDir dir;
        failure = soundsDifferent(dir.path(), rng);
    }
    fprintf(stderr, "%s %lld edits, %lld audio blocks, seed %u%s\n", failure.isEmpty() ? "PASS" : "FAIL", count, blocks.load(), seed,
            failure.isEmpty() ? "" : qPrintable(QStringLiteral(": %1 (after: %2)").arg(failure, last)));
    return failure.isEmpty() ? 0 : 1;
}

} // namespace halfstar
