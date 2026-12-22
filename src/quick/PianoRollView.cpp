#include "PianoRollView.h"
#include "ArrangementStyle.h"
#include "core/App.h"
#include "core/Pads.h"
#include "core/Arranging.h"
#include "core/Extensions.h"
#include "core/Section.h"
#include "ui/TrackActions.h"
#include "ui/widgets/Meter.h"

#include <QCursor>
#include <QDir>
#include <QFileDialog>
#include <QInputDialog>
#include <QKeyEvent>
#include <QMap>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QSettings>

namespace halfstar {

static bool isBlack(int key) { int k = key % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }
static std::vector<Note> s_clipboard;

// What the piano roll edits: the selected track, on the section shown by the Sequencer.
// When the track has several clips there, the one last clicked, otherwise the first.
static int currentTrack() { return App::get().selectedTrack(); }
static bool currentPlace(section::SectionClip* out) {
    auto& a = App::get();
    return section::active(a.project(), currentTrack(), a.selectedClip(), out);
}
static Clip* currentClip() {
    section::SectionClip s;
    return currentPlace(&s) ? App::get().project().clip(s.clip) : nullptr;
}
static Pattern* currentPattern() {
    section::SectionClip s;
    return currentPlace(&s) ? App::get().project().pattern(s.patternId) : nullptr;
}

static const int kSnapTicks[] = { PPQ, PPQ / 2, PPQ / 4, PPQ / 8, PPQ / 3, PPQ / 6, PPQ / 12, 1 };

// ===========================================================================
// Note area
// ===========================================================================
PianoRollView::PianoRollView(QQuickItem* parent) : CanvasItem(parent) {
    auto& a = App::get();
    m_snapIndex = std::clamp(QSettings().value("pianoroll/snap", 2).toInt(), 0, 7);
    m_ghostNotes = QSettings().value("pianoroll/ghosts", true).toBool();
    connect(&a, &App::projectChanged, this, &PianoRollView::follow);
    connect(&a, &App::notesChanged, this, [this] { if (!m_ownEdit) selection.clear(); follow(); emit selectionChanged(); });
    connect(&a, &App::clipSelected, this, &PianoRollView::follow);
    connect(&a, &App::trackSelected, this, [this] { follow(); centerOnNotes(); });
    keyHeight = std::clamp(QSettings().value("pianoroll/keyHeight", 17.0).toDouble(), 7.0, 44.0);
}

// The section, the track or the clip may have changed
void PianoRollView::follow() {
    int clip = 0, length;
    {
        auto g = App::get().project().lock();
        if (const Clip* c = currentClip()) clip = c->id;
        length = section::length(App::get().project());
        // Undo, or somebody else, may have taken notes away
        const auto* list = notes();
        std::erase_if(selection, [&](int i) { return !list || i >= int(list->size()); });
    }
    if (clip != m_clip) { m_clip = clip; selection.clear(); emit selectionChanged(); }
    if (length != m_length) { m_length = length; fitSection(); }
    contentChanged();
    emit headerChanged();
}

// The whole section in the width of the view, as long as notes stay easy to grab
void PianoRollView::fitSection() {
    if (width() > KEYS_W + 100 && m_length > 0) pxPerTick = std::clamp((width() - KEYS_W - 14) / m_length, 0.25, 3.0);
}

void PianoRollView::componentComplete() {
    CanvasItem::componentComplete();
    follow();
    m_centerPending = true;
}

void PianoRollView::geometryChange(const QRectF& n, const QRectF& o) {
    CanvasItem::geometryChange(n, o);
    if (m_centerPending && n.height() > 0 && n.width() > KEYS_W + 100) {
        m_centerPending = false;
        fitSection();
        contentChanged();
        centerOnNotes();
    }
}

void PianoRollView::centerOnNotes() {
    int lo = 127, hi = 0;
    {
        auto g = App::get().project().lock();
        if (const auto* list = notes()) for (const Note& n : *list) { lo = std::min(lo, n.key); hi = std::max(hi, n.key); }
    }
    ensureVisibleKey(lo <= hi ? (lo + hi) / 2 : defaultKey(currentTrack()));
}

void PianoRollView::ensureVisibleKey(int key) { setScrollY(yOf(key) - RULER_H - (height() - RULER_H) / 2); }

int PianoRollView::snapTicks() const { return std::max(1, kSnapTicks[std::clamp(m_snapIndex, 0, 7)]); }
void PianoRollView::setSnapIndex(int i) {
    i = std::clamp(i, 0, 7);
    if (i == m_snapIndex) return;
    m_snapIndex = i;
    QSettings().setValue("pianoroll/snap", i);
    emit optionsChanged();
    refresh();
}
void PianoRollView::setSlideMode(bool on) { if (on != m_slideMode) { m_slideMode = on; emit optionsChanged(); } }
void PianoRollView::setSnapToScale(bool on) { if (on != m_snapToScale) { m_snapToScale = on; emit optionsChanged(); } }
void PianoRollView::setGhostNotes(bool on) {
    if (on == m_ghostNotes) return;
    m_ghostNotes = on;
    QSettings().setValue("pianoroll/ghosts", on);
    emit optionsChanged();
    refresh();
}
void PianoRollView::setChordMode(int c) { if (c != m_chordMode) { m_chordMode = c; emit optionsChanged(); } }

QStringList PianoRollView::snapNames() const {
    return { "1/4 (beat)", "1/8", "1/16 (step)", "1/32", "1/8 triplet", "1/16 triplet", "1/32 triplet", "Off" };
}
QStringList PianoRollView::rootNames() const {
    QStringList l;
    for (int k = 0; k < 12; ++k) l << noteName(k).chopped(1);
    return l;
}
QStringList PianoRollView::scaleNames() const {
    QStringList l;
    for (int s = 0; s < int(ScaleType::Count); ++s) l << scaleName(ScaleType(s));
    return l;
}
QStringList PianoRollView::chordNames() const {
    QStringList l;
    for (const auto& c : Extensions::get().chordShapes) l << c.name;
    return l;
}
int PianoRollView::scaleRoot() const { auto g = App::get().project().lock(); return App::get().project().scaleRoot; }
int PianoRollView::scaleIndex() const { auto g = App::get().project().lock(); return int(App::get().project().scale); }
void PianoRollView::setScale(int root, int scale) {
    auto& a = App::get();
    { auto g = a.project().lock(); a.project().scaleRoot = std::clamp(root, 0, 11); a.project().scale = ScaleType(scale); }
    refresh();
    emit headerChanged();
    a.commit(QStringLiteral("Scale"));
}

QString PianoRollView::headerText() const {
    auto& a = App::get();
    auto g = a.project().lock();
    const Track* c = a.project().track(currentTrack());
    if (!c || !c->isInstrument()) return QStringLiteral("No instrument");
    QString text = c->name;
    if (const Clip* clip = currentClip()) {
        const int links = a.project().linkedCount(clip->patternId);
        if (links > 1) text += QStringLiteral("  ·  linked ×%1").arg(links);
    }
    return text;
}
bool PianoRollView::hasClip() const { auto g = App::get().project().lock(); return currentClip() != nullptr; }
bool PianoRollView::hasInstrument() const {
    auto g = App::get().project().lock();
    const Track* t = App::get().project().track(currentTrack());
    return t && t->isInstrument();
}
bool PianoRollView::repeats() const {
    auto g = App::get().project().lock();
    section::SectionClip s;
    return currentPlace(&s) && s.to - s.from > s.period;
}

void PianoRollView::writeRepeats() {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        section::SectionClip s;
        if (!currentPlace(&s)) return;
        if (Pattern* pat = a.project().pattern(s.patternId)) section::unroll(*pat, s.to - s.from);
    }
    emit a.notesChanged(0);
    a.commit(QStringLiteral("Write the repeats"));
}

void PianoRollView::zoomed(Qt::Orientation o) {
    if (o == Qt::Vertical) QSettings().setValue("pianoroll/keyHeight", keyHeight);
    emit scrollChanged();   // the velocity lane follows
}
void PianoRollView::zoomToFit() {
    fitSection();
    contentChanged();
    centerOnNotes();
    emit zoomChanged();
}
double PianoRollView::playheadContentX() const {
    const auto& p = App::get().project();
    auto g = p.lock();
    const double at = App::get().engine().positionTicks() - p.loopStart;
    return at < 0 || at >= section::length(p) ? -1 : KEYS_W + at * pxPerTick;
}

bool PianoRollView::hasTools() const {
    const auto& ext = Extensions::get();
    for (const auto& t : ext.noteTools) if (!t.inSequencer) return true;
    return !ext.noteFormats.isEmpty();
}

void PianoRollView::showToolsMenu() {
    // Tools menu, filled by plugins (Compose Tools, MIDI...)
    auto& ext = Extensions::get();
    QMenu tm;
    QMap<QString, QMenu*> submenus;
    auto menuFor = [&](const QStringList& parts) {
        QMenu* m = &tm;
        QString key;
        for (int i = 0; i + 1 < parts.size(); ++i) {
            key += QLatin1Char('/') + parts[i];
            if (!submenus.contains(key)) submenus[key] = m->addMenu(menuText(parts[i]));
            m = submenus[key];
        }
        return m;
    };
    // what writes music comes first, then what edits it
    QList<NoteTool> tools = ext.noteTools;
    auto writes = [](const NoteTool& t) { return t.menuPath.startsWith(QStringLiteral("Write ")); };
    std::stable_partition(tools.begin(), tools.end(), writes);
    bool separated = false;
    for (const auto& tool : tools) {
        if (tool.inSequencer) continue;
        if (!separated && !writes(tool)) { separated = true; if (!tm.isEmpty()) tm.addSeparator(); }
        const QStringList parts = tool.menuPath.split(QLatin1Char('/'));
        auto apply = tool.apply;
        const QString label = tool.label;
        menuFor(parts)->addAction(menuText(parts.last()), this, [this, apply, label] {
            static unsigned seed = 1;
            NoteToolContext ctx;
            ctx.gridTicks = snapTicks();
            ctx.seed = ++seed;
            {
                auto& a = App::get();
                auto g = a.project().lock();
                ctx.scaleRoot = a.project().scaleRoot;
                ctx.scale = a.project().scale;
                if (const Clip* c = currentClip()) {
                    if (const Pattern* pat = currentPattern()) ctx.lengthTicks = pat->length;
                    ctx.harmony = arranging::notesAround(a.project(), *c, true);
                }
            }
            editNotes(label, [apply, ctx](std::vector<Note>& n) { apply(n, ctx); });
        });
    }
    for (int f = 0; f < ext.noteFormats.size(); ++f) {
        if (f == 0 && !tm.isEmpty()) tm.addSeparator();
        const QString name = ext.noteFormats[f].name;
        tm.addAction(QStringLiteral("Import %1…").arg(name), this, [this, f] { importNotes(f); });
        tm.addAction(QStringLiteral("Export clip as %1…").arg(name), this, [this, f] { exportNotes(f); });
    }
    tm.exec(QCursor::pos());
}

QSize PianoRollView::contentSize() const {
    auto& a = App::get();
    auto g = a.project().lock();
    return { int(KEYS_W + section::length(a.project()) * pxPerTick) + 14, RULER_H + 128 * keyH() };
}

void PianoRollView::hoverEnterEvent(QHoverEvent* e) {
    CanvasItem::hoverEnterEvent(e);
    emit App::get().statusMessage(QStringLiteral("Click: add/move · Right edge: length · Right click: delete · Shift+drag: select · "
                                                 "Ctrl+C/X/V/D: copy/cut/paste/duplicate · Ctrl+Q: quantize · ↑↓: transpose · Double-click: slide"));
}

std::vector<Note>* PianoRollView::notes() {
    auto& a = App::get();
    (void)a;
    Pattern* p = currentPattern();
    return p ? &p->notes : nullptr;
}

int PianoRollView::noteAt(const QPointF& pt, bool* nearRight) const {
    auto* self = const_cast<PianoRollView*>(this);
    auto* list = self->notes();
    if (!list) return -1;
    section::SectionClip s;
    if (!currentPlace(&s)) return -1;
    for (int i = int(list->size()) - 1; i >= 0; --i) {
        const Note& n = (*list)[size_t(i)];
        if (!s.shows(n)) continue;
        for (int v = s.viewOf(n.start); v < s.to; v += s.period) {   // a repeat is the same note
            const QRectF r(xOf(v), yOf(n.key), std::max(4.0, n.length * pxPerTick), keyH());
            if (!r.contains(pt)) continue;
            if (nearRight) *nearRight = pt.x() > r.right() - std::min(8.0, r.width() / 3);
            return i;
        }
    }
    return -1;
}

double PianoRollView::noteX(const Note& n) const {
    section::SectionClip s;
    return currentPlace(&s) && s.shows(n) ? xOf(s.viewOf(n.start)) : -1e6;
}

// Moves the selected notes of `from` by some ticks, inside the part of the section that is shown
void PianoRollView::shiftNotes(std::vector<Note>& list, const std::vector<Note>& from, int shift) const {
    section::SectionClip s;
    if (!currentPlace(&s)) return;
    int lo = INT_MAX, hi = INT_MIN;
    for (int i : selection)
        if (s.shows(from[size_t(i)])) { const int v = s.viewOf(from[size_t(i)].start); lo = std::min(lo, v); hi = std::max(hi, v); }
    if (lo > hi) return;
    shift = std::clamp(shift, s.from - lo, std::max(s.from - lo, s.editEnd() - 1 - hi));
    for (int i : selection)
        if (s.shows(from[size_t(i)])) list[size_t(i)].start = s.patternTickOf(s.viewOf(from[size_t(i)].start) + shift);
}

void PianoRollView::preview(int key, bool on) {
    auto& a = App::get();
    if (a.engine().isPlaying()) return;
    if (!on) {
        if (m_previewKey >= 0) a.engine().liveNote(currentTrack(), m_previewKey, 0, false);
        m_previewKey = -1;
        return;
    }
    if (m_previewKey == key) return;
    if (!QSettings().value("pianoroll/audition", true).toBool()) return;
    if (m_previewKey >= 0) a.engine().liveNote(currentTrack(), m_previewKey, 0, false);
    a.engine().liveNote(currentTrack(), key, 0.8f, true);
    m_previewKey = key;
}

void PianoRollView::paintCanvas(QPainter& p, const QRect& vis) {
    const auto& t = Theme::c();
    auto& a = App::get();
    auto g = a.project().lock();
    const Project& pr = a.project();
    Pattern* pat = currentPattern();
    const Track* ch = pr.track(currentTrack());
    if (ch && !ch->isInstrument()) ch = nullptr;
    section::SectionClip place;
    const bool hasPlace = currentPlace(&place);
    const auto places = section::clips(pr, currentTrack());
    const int sectionLen = section::length(pr);

    // Background: rows of white and black keys; notes outside the scale step back
    const auto style = ArrangementStyle::current();
    const bool scaled = pr.scale != ScaleType::None;
    const QColor white = style.laneShade, dark = t.dark ? style.lane.darker(116) : style.lane.darker(104);
    QColor rootTint = t.accent;
    rootTint.setAlpha(t.dark ? 30 : 26);
    for (int key = 0; key < 128; ++key) {
        const QRectF r(KEYS_W, yOf(key), cw() - KEYS_W, keyH());
        if (!r.intersects(vis)) continue;
        crisp::fill(p, r, scaled ? (noteInScale(key, pr.scaleRoot, pr.scale) ? white : dark) : isBlack(key) ? dark : white);
        if (scaled && key % 12 == pr.scaleRoot) crisp::fill(p, r, rootTint);
        crisp::hline(p, r.bottom() - 0.5, KEYS_W, cw(), key % 12 == 0 ? style.lineGroup : style.lineBeat);
    }
    // Vertical grid
    const int snap = std::max(1, snapTicks());
    for (int tick = 0; xOf(tick) < cw(); tick += std::min(snap, TICKS_PER_STEP)) {
        double x = xOf(tick);
        if (x < vis.left() - 2 || x > vis.right() + 2) continue;
        const QColor c = (pr.loopStart + tick) % pr.barTicks() == 0 ? style.lineGroup.lighter(t.dark ? 125 : 85) : (pr.loopStart + tick) % pr.beatTicks() == 0 ? style.lineGroup : style.lineBar;
        if ((pr.loopStart + tick) % pr.beatTicks() != 0 && std::min(snap, TICKS_PER_STEP) * pxPerTick < 5) continue;
        p.setPen(c);
        crisp::line(p, QPointF(x, vis.top()), QPointF(x, vis.bottom()));
    }
    // Past the section
    crisp::fill(p, QRectF(xOf(sectionLen), vis.top(), cw() - xOf(sectionLen), vis.height()), t.window);
    // Bars with no clip yet are a little darker: writing there creates one
    {
        const QColor shade(0, 0, 0, t.dark ? 46 : 14);
        int at = 0;
        for (const auto& s : places) {
            if (s.from > at) crisp::fill(p, QRectF(xOf(at), vis.top(), (s.from - at) * pxPerTick, vis.height()), shade);
            at = std::max(at, s.to);
        }
        if (at < sectionLen && !places.empty()) crisp::fill(p, QRectF(xOf(at), vis.top(), (sectionLen - at) * pxPerTick, vis.height()), shade);
    }

    // Ghost notes: what the other tracks play during this clip, to write in harmony with them
    if (m_ghostNotes && ch) {
        Clip whole;   // stands for the section
        whole.type = ClipType::Notes;
        whole.track = currentTrack();
        whole.start = pr.loopStart;
        whole.length = sectionLen;
        QColor ghost = t.text;
        ghost.setAlpha(t.dark ? 34 : 40);
        for (const Note& n : arranging::notesAround(pr, whole, true)) {
            const QRectF r(xOf(n.start) + 0.5, yOf(n.key) + 2, std::max(3.0, n.length * pxPerTick) - 1, keyH() - 4);
            if (r.intersects(vis)) crisp::fill(p, r, ghost);
        }
    }

    // Notes of the track. A clip that repeats its pattern shows the repeats lighter; so are the
    // other clips of the section, until they are clicked.
    if (ch) {
        p.setRenderHint(QPainter::Antialiasing);
        const QColor col = ch->color.isValid() ? ch->color : t.accent;
        p.setFont(Theme::uiFont(std::clamp(keyH() * 0.46, 6.5, 10.0), QFont::Medium));
        auto drawNote = [&](const Note& n, int view, int end, bool selected, bool light) {
            const double x = xOf(view) + 0.5;
            const QRectF r(x, yOf(n.key) + 0.5, std::max(4.0, std::min(double(n.length), double(end - view)) * pxPerTick) - 1, keyH() - 1);
            if (!r.intersects(vis)) return;
            // Louder notes are brighter
            const auto colors = style.clip(col, false);
            QColor c = light ? colors.body : col;
            if (!light) c = QColor::fromRgbF(float(col.redF() * (0.45 + 0.55 * n.velocity)), float(col.greenF() * (0.45 + 0.55 * n.velocity)), float(col.blueF() * (0.45 + 0.55 * n.velocity)));
            const double radius = std::min(3.0, keyH() * 0.2);
            p.setPen(QPen(selected ? t.text : light ? colors.band : colors.edge, selected ? 1.6 : 1));
            if (n.chance < 1.f) c.setAlphaF(0.35f + 0.65f * n.chance);     // see-through: it does not always play
            p.setBrush(c);
            p.drawRoundedRect(r, radius, radius);
            if (light) return;
            if (keyH() > 9 && r.width() > 8) {     // a light edge on top, a grip at the end
                p.setPen(QPen(QColor(255, 255, 255, 60), 1));
                p.drawLine(QPointF(r.left() + radius, r.top() + 1), QPointF(r.right() - radius, r.top() + 1));
                if (r.width() > 22) { p.setPen(QPen(QColor(0, 0, 0, 80), 1)); p.drawLine(QPointF(r.right() - 4, r.top() + 4), QPointF(r.right() - 4, r.bottom() - 4)); }
            }
            const QColor ink = Theme::inkOn(c);
            if (n.slide) {
                p.setPen(QPen(ink, 1.5));
                crisp::line(p, QPointF(r.left() + 3, r.bottom() - 3), QPointF(r.left() + 10, r.top() + 3));
            }
            if (r.width() > 30 && keyH() >= 12) {
                p.setPen(ink);
                p.drawText(r.adjusted(n.slide ? 13 : 4, 0, -2, 0), Qt::AlignVCenter | Qt::AlignLeft,
                           noteName(n.key) + (n.roll > 1 ? QStringLiteral(" x%1").arg(n.roll) : QString()) + (n.chance < 1.f ? QStringLiteral("  %1 %").arg(int(std::lround(n.chance * 100))) : QString()));
            }
        };
        for (const auto& s : places) {
            const Pattern* shown = pr.pattern(s.patternId);
            if (!shown) continue;
            const bool active = hasPlace && s.clip == place.clip;
            for (size_t i = 0; i < shown->notes.size(); ++i) {
                const Note& n = shown->notes[i];
                if (!s.shows(n)) continue;
                const int first = s.viewOf(n.start);
                for (int v = first; v < s.to; v += s.period)
                    drawNote(n, v, s.to, active && selection.count(int(i)), !active || v != first);
            }
            // where the pattern starts again
            p.setPen(QPen(QColor(col.red(), col.green(), col.blue(), 150), 1, Qt::DashLine));
            for (int v = s.from + s.period; v < s.to; v += s.period) crisp::line(p, QPointF(xOf(v), vis.top()), QPointF(xOf(v), vis.bottom()));
        }
        p.setRenderHint(QPainter::Antialiasing, false);
    }

    // Rubber-band selection
    if (m_drag == Drag::Select) {
        p.setPen(QPen(t.accent, 1, Qt::DashLine));
        p.setBrush(QColor(t.accent.red(), t.accent.green(), t.accent.blue(), 40));
        p.drawRect(QRectF(m_pressPos, m_curPos).normalized());
    }

    // Keyboard pinned to the left
    const int kx = scrollX;
    const Track* kit = pr.track(currentTrack());
    if (kit && !pads::is(*kit)) kit = nullptr;
    for (int key = 0; key < 128; ++key) {
        QRectF r(kx, yOf(key), KEYS_W, keyH());
        if (!r.intersects(vis)) continue;
        const bool black = isBlack(key);
        const bool inScale = pr.scale != ScaleType::None && noteInScale(key, pr.scaleRoot, pr.scale);
        const QColor ivory = t.dark ? QColor(0xe4, 0xe5, 0xe9) : QColor(0xff, 0xff, 0xff);
        const QColor ebony = t.dark ? QColor(0x1d, 0x1e, 0x21) : QColor(0x2c, 0x2d, 0x31);
        const QColor seam = t.dark ? QColor(0xa8, 0xaa, 0xb2) : QColor(0xc9, 0xcc, 0xd3);
        // white keys fill the whole width, black keys cover 62% of it
        const bool pressed = key == m_previewKey;
        crisp::fill(p, r, pressed && !black ? t.accent : ivory);
        if (black) {
            const QRectF bk(kx, r.top(), KEYS_W * 0.62, keyH());
            crisp::hline(p, r.center().y(), kx + KEYS_W * 0.62, kx + KEYS_W, seam);
            crisp::fill(p, bk, pressed ? t.accent : ebony);
            if (!pressed && keyH() > 8) crisp::fill(p, QRectF(bk.right() - 4, bk.top() + 1, 3, bk.height() - 2), ebony.lighter(t.dark ? 170 : 150));
        }
        const int k = key % 12;
        if (k == 0 || k == 5) crisp::hline(p, r.bottom() - 0.5, kx, kx + KEYS_W, seam);   // between B|C and E|F
        if (inScale) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(t.accent.red(), t.accent.green(), t.accent.blue(), k == pr.scaleRoot ? 255 : 150));
            p.setRenderHint(QPainter::Antialiasing);
            const double d = std::min(5.0, keyH() * 0.4);
            p.drawEllipse(QPointF(kx + (black ? KEYS_W * 0.62 - 10 : KEYS_W - 7), r.center().y()), d / 2, d / 2);
            p.setRenderHint(QPainter::Antialiasing, false);
        }
        if (kit && !pads::path(*kit, pads::padOf(key)).isEmpty()) {
            // The keys of drum pads say what they play
            crisp::fill(p, r.adjusted(0, 0, 0, -1), pressed ? t.accent : kit->color);
            p.setPen(Theme::inkOn(pressed ? t.accent : kit->color));
            const QFont f = Theme::uiFont(std::clamp(keyH() * 0.42, 6.0, 8.0));
            p.setFont(f);
            p.drawText(r.adjusted(4, 0, -3, 0), Qt::AlignVCenter | Qt::AlignLeft, QFontMetrics(f).elidedText(pads::name(*kit, pads::padOf(key)), Qt::ElideRight, KEYS_W - 7));
        } else if (k == 0 || (!black && keyH() >= 20)) {
            p.setPen(pressed ? Theme::inkOn(t.accent) : k == 0 ? QColor(0x3a, 0x3d, 0x46) : QColor(0x8a, 0x8d, 0x98));
            p.setFont(Theme::uiFont(std::clamp(keyH() * 0.45, 6.0, 9.0), k == 0 ? QFont::DemiBold : QFont::Normal));
            p.drawText(r.adjusted(0, 0, inScale ? -13 : -5, 0), Qt::AlignVCenter | Qt::AlignRight, noteName(key));
        }
    }
    p.setPen(t.border);
    crisp::line(p, QPointF(kx + KEYS_W, vis.top()), QPointF(kx + KEYS_W, vis.bottom()));

    // Ruler pinned to the top: the bars of the song, as in the Sequencer
    const double ry = scrollY;
    crisp::fill(p, QRectF(vis.left(), ry, vis.width(), RULER_H), t.panel);
    p.setFont(Theme::uiFont(8));
    const int perBar = pr.beats, beatTicks = pr.beatTicks();
    const int beats = pxPerTick * beatTicks > 44 ? 1 : perBar;
    for (int beat = 0; beat * beatTicks < sectionLen; beat += beats) {
        const double x = xOf(beat * beatTicks);
        if (x > vis.right() || x + 60 < vis.left()) continue;
        const int bar = pr.loopStart / pr.barTicks() + beat / perBar + 1;
        p.setPen(beat % perBar == 0 ? t.gridMajor : t.gridMinor);
        crisp::line(p, QPointF(x, ry + (beat % perBar == 0 ? 6 : 14)), QPointF(x, ry + RULER_H));
        p.setPen(beat % perBar == 0 ? t.text : t.textDim);
        p.drawText(QRectF(x + 5, ry, 60, RULER_H), Qt::AlignVCenter | Qt::AlignLeft,
                   beat % perBar == 0 ? QString::number(bar) : QStringLiteral("%1.%2").arg(bar).arg(beat % perBar + 1));
    }
    p.setPen(t.border);
    crisp::line(p, QPointF(vis.left(), ry + RULER_H - 0.5), QPointF(vis.right(), ry + RULER_H - 0.5));
    crisp::fill(p, QRectF(kx, ry, KEYS_W, RULER_H - 1), t.panel);

    if (!ch) {
        p.setPen(t.textDim);
        p.drawText(QRectF(scrollX + KEYS_W, scrollY, width() - KEYS_W, height()), Qt::AlignCenter, QStringLiteral("Select an instrument in the Sequencer"));
    }
}

void PianoRollView::canvasPress(QMouseEvent* e) {
    auto& a = App::get();
    const QPointF pt = e->position();
    m_pressPos = m_curPos = pt;
    m_changed = false;

    // Ruler: moves the playhead
    if (pt.y() < scrollY + RULER_H) {
        if (e->button() != Qt::LeftButton || pt.x() < scrollX + KEYS_W) return;
        m_drag = Drag::Seek;
        seekTo(pt.x());
        return;
    }
    // Click on the keyboard: preview
    if (pt.x() < scrollX + KEYS_W) {
        m_drag = Drag::Keyboard;
        preview(keyAt(pt.y()), true);
        refresh();
        return;
    }
    // Another clip of the section, or an empty part of it (writing there creates a clip)
    const int view = tickAt(pt.x());
    {
        int start, length;
        { auto g = a.project().lock(); start = a.project().loopStart; length = section::length(a.project()); }
        if (view < 0 || view >= length) return;
        const bool writes = e->button() == Qt::LeftButton && !(e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier));
        const int id = a.clipAtTick(currentTrack(), start + view, writes);
        if (id && id != m_clip) { a.selectClip(id); follow(); }
        if (!id && !(e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier))) return;
    }
    auto g = a.project().lock();
    auto* list = notes();
    section::SectionClip place;
    if (!list || !currentPlace(&place)) return;
    bool nearRight = false;
    int idx = noteAt(pt, &nearRight);

    if (e->button() == Qt::RightButton) {
        m_drag = Drag::Erase;
        if (idx >= 0) {
            list->erase(list->begin() + idx);
            selection.clear();
            m_changed = true;
        }
        refresh();
        return;
    }
    if (e->button() != Qt::LeftButton) return;

    if (idx < 0 && (e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier))) {
        m_drag = Drag::Select;
        if (!(e->modifiers() & Qt::ControlModifier)) selection.clear();
        refresh();
        return;
    }
    if (idx < 0) {
        // New note
        Note n;
        n.start = place.patternTickOf(std::max(place.from, (view / snapTicks()) * snapTicks()));
        n.key = snapKey(keyAt(pt.y()));
        n.length = lastLength;
        n.slide = slideMode();
        list->push_back(n);
        idx = int(list->size()) - 1;
        selection = { idx };
        // Chord mode: add the rest of the chord on top of the clicked note
        // Chord mode (Compose Tools plugin)
        const int chord = chordMode();
        const auto& shapes = Extensions::get().chordShapes;
        if (chord >= 0 && chord < shapes.size()) {
            const auto keys = shapes[chord].keys(n.key, a.project().scaleRoot, a.project().scale);
            for (size_t k = 1; k < keys.size(); ++k) {
                Note c = n;
                c.key = std::clamp(keys[k], 0, 127);
                list->push_back(c);
                selection.insert(int(list->size()) - 1);
            }
        }
        m_changed = true;
    } else if (e->modifiers() & Qt::ControlModifier) {
        if (selection.count(idx)) selection.erase(idx); else selection.insert(idx);
    } else if (!selection.count(idx)) {
        selection = { idx };
    }
    const Note& n = (*list)[size_t(idx)];
    m_drag = nearRight ? Drag::Resize : Drag::Move;
    m_pressTick = tickAt(pt.x());
    m_pressKey = keyAt(pt.y());
    m_origNotes = *list;
    if (m_drag == Drag::Move) { lastLength = n.length; }
    g.unlock();
    preview(n.key, true);
    refresh();
}

void PianoRollView::canvasMove(QMouseEvent* e) {
    auto& a = App::get();
    const QPointF pt = e->position();
    m_curPos = pt;
    if (m_drag == Drag::None) {
        bool nearRight = false;
        auto g = a.project().lock();
        int idx = noteAt(pt, &nearRight);
        setCursor(idx >= 0 ? (nearRight ? Qt::SizeHorCursor : Qt::SizeAllCursor) : Qt::ArrowCursor);
        return;
    }
    if (m_drag == Drag::Keyboard) { preview(keyAt(pt.y()), true); refresh(); return; }
    if (m_drag == Drag::Seek) { seekTo(pt.x()); return; }
    if (m_drag == Drag::Select) {
        auto g = a.project().lock();
        auto* list = notes();
        if (!list) return;
        QRectF sel = QRectF(m_pressPos, m_curPos).normalized();
        selection.clear();
        for (size_t i = 0; i < list->size(); ++i) {
            const Note& n = (*list)[i];
            if (sel.intersects(QRectF(noteX(n), yOf(n.key), n.length * pxPerTick, keyH()))) selection.insert(int(i));
        }
        refresh();
        return;
    }
    auto g = a.project().lock();
    auto* list = notes();
    if (!list) return;
    if (m_drag == Drag::Erase) {
        int idx = noteAt(pt);
        if (idx >= 0) { list->erase(list->begin() + idx); selection.clear(); m_changed = true; refresh(); }
        return;
    }
    if (m_origNotes.size() != list->size()) return;
    const int dt = tickAt(pt.x()) - m_pressTick;
    const int st = snapTicks();
    const int dtSnapped = (dt / st) * st;
    if (m_drag == Drag::Move) {
        const int dk = keyAt(pt.y()) - m_pressKey;
        int previewKey = -1;
        for (int i : selection) {
            Note n = m_origNotes[size_t(i)];
            n.key = std::clamp(n.key + dk, 0, 127);
            if (selection.size() == 1) n.key = snapKey(n.key);
            (*list)[size_t(i)] = n;
            previewKey = n.key;
        }
        shiftNotes(*list, m_origNotes, dtSnapped);
        m_changed = true;
        g.unlock();
        if (selection.size() == 1 && previewKey >= 0) preview(previewKey, true);
    } else if (m_drag == Drag::Resize) {
        for (int i : selection) {
            Note n = m_origNotes[size_t(i)];
            n.length = std::max(st, n.length + dtSnapped);
            (*list)[size_t(i)] = n;
            lastLength = n.length;
        }
        m_changed = true;
    }
    refresh();
}

void PianoRollView::seekTo(double x) {
    auto& a = App::get();
    int start, length;
    { auto g = a.project().lock(); start = a.project().loopStart; length = section::length(a.project()); }
    a.engine().setPosition(start + std::clamp(snap(tickAt(x)), 0, length - 1));
    refresh();
}

void PianoRollView::canvasRelease(QMouseEvent*) {
    preview(0, false);
    if (m_changed) {
        App::get().commit(QStringLiteral("Piano roll"));
        notesEdited();
    }
    m_drag = Drag::None;
    m_changed = false;
    refresh();
}

void PianoRollView::canvasDoubleClick(QMouseEvent* e) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        auto* list = notes();
        int idx = list ? noteAt(e->position()) : -1;
        if (idx < 0) return;
        (*list)[size_t(idx)].slide = !(*list)[size_t(idx)].slide;
    }
    a.commit(QStringLiteral("Slide"));
    refresh();
}

// Our own edits keep the notes that are selected, to go on with them
void PianoRollView::notesEdited() {
    m_ownEdit = true;
    emit App::get().notesChanged(0);
    m_ownEdit = false;
}

void PianoRollView::keyPressEvent(QKeyEvent* e) {
    auto& a = App::get();
    bool changed = false;
    {
        auto g = a.project().lock();
        auto* list = notes();
        if (!list) { CanvasItem::keyPressEvent(e); return; }
        const bool ctrl = e->modifiers() & Qt::ControlModifier;
        if (ctrl && e->key() == Qt::Key_A) {
            selection.clear();
            section::SectionClip s;
            if (currentPlace(&s)) for (size_t i = 0; i < list->size(); ++i) if (s.shows((*list)[i])) selection.insert(int(i));
        } else if (e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) {
            std::vector<Note> keep;
            for (size_t i = 0; i < list->size(); ++i) if (!selection.count(int(i))) keep.push_back((*list)[i]);
            changed = keep.size() != list->size();
            *list = keep;
            selection.clear();
        } else if (ctrl && (e->key() == Qt::Key_C || e->key() == Qt::Key_X)) {
            s_clipboard.clear();
            for (int i : selection) s_clipboard.push_back((*list)[size_t(i)]);
            if (e->key() == Qt::Key_X && !selection.empty()) {
                for (auto it = selection.rbegin(); it != selection.rend(); ++it) list->erase(list->begin() + *it);
                selection.clear();
                changed = true;
            }
        } else if (ctrl && e->key() == Qt::Key_Q) {
            // quick quantize: selected notes, or all of them
            section::SectionClip s;
            const bool placed = currentPlace(&s);
            for (size_t i = 0; i < list->size(); ++i)
                if (selection.empty() || selection.count(int(i))) {
                    int t = int(std::round(double((*list)[i].start) / snapTicks())) * snapTicks();
                    if (placed && t >= s.period && (*list)[i].start < s.period) t = 0;     // the end of a loop is its start
                    changed |= t != (*list)[i].start;
                    (*list)[i].start = t;
                }
        } else if (ctrl && (e->key() == Qt::Key_V || e->key() == Qt::Key_D)) {
            std::vector<Note> src;
            if (e->key() == Qt::Key_D) for (int i : selection) src.push_back((*list)[size_t(i)]);
            else src = s_clipboard;
            if (!src.empty()) {
                int mn = INT_MAX, mx = 0;
                for (auto& n : src) { mn = std::min(mn, n.start); mx = std::max(mx, n.start + n.length); }
                int span = ((mx - mn + PPQ - 1) / PPQ) * PPQ;
                int offset = e->key() == Qt::Key_D ? span : (mx - mn > 0 ? span : 0);
                selection.clear();
                section::SectionClip s;
                currentPlace(&s);
                int left = 0;
                for (auto n : src) {
                    n.start += offset;
                    if (!s.shows(n)) { ++left; continue; }
                    list->push_back(n);
                    selection.insert(int(list->size()) - 1);
                    changed = true;
                }
                // the next paste goes after this one, not on top of it
                if (e->key() == Qt::Key_V) for (Note& n : s_clipboard) n.start += offset;
                if (left) emit a.statusMessage(QStringLiteral("No room for %1 notes: make the section longer, or write the repeats.").arg(left));
            }
        } else if (!selection.empty() && (e->key() == Qt::Key_Up || e->key() == Qt::Key_Down)) {
            int d = (e->key() == Qt::Key_Up ? 1 : -1) * ((e->modifiers() & Qt::ShiftModifier) ? 12 : 1);
            for (int i : selection) (*list)[size_t(i)].key = std::clamp((*list)[size_t(i)].key + d, 0, 127);
            changed = true;
        } else if (!selection.empty() && (e->key() == Qt::Key_Left || e->key() == Qt::Key_Right)) {
            int d = (e->key() == Qt::Key_Right ? 1 : -1) * snapTicks();
            shiftNotes(*list, std::vector<Note>(*list), d);
            changed = true;
        } else {
            g.unlock();
            CanvasItem::keyPressEvent(e);
            return;
        }
    }
    if (changed) { a.commit(QStringLiteral("Piano roll")); notesEdited(); }
    refresh();
}
void PianoRollView::editNotes(const QString& label, const std::function<void(std::vector<Note>&)>& fn) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        Pattern* p = currentPattern();
        if (!p) return;
        auto& all = p->notes;
        std::vector<Note> picked, rest;
        int endBefore = 0;
        for (auto& n : all) endBefore = std::max(endBefore, n.start + n.length);
        const auto& sel = selection;
        for (size_t i = 0; i < all.size(); ++i) (sel.empty() || sel.count(int(i)) ? picked : rest).push_back(all[i]);
        fn(picked);
        selection.clear();
        all = rest;
        for (auto& n : picked) {
            all.push_back(n);
            if (!sel.empty()) selection.insert(int(all.size()) - 1);
        }
        // Grow the pattern if the edit produced notes beyond its end
        int end = 0;
        for (auto& n : all) end = std::max(end, n.start + n.length);
        const int before = p->length;
        // (a note that already rang past the end is no reason to)
        while (end > endBefore && p->length < end && p->length < 64 * TICKS_PER_BAR) p->length *= 2;
        // A clip that showed its whole pattern still does, when nothing is in the way
        if (Clip* c = currentClip(); c && p->length > before && c->offset == 0 && c->length < p->length) {
            const bool blocked = std::any_of(a.project().clips.begin(), a.project().clips.end(), [&](const Clip& o) {
                return o.id != c->id && o.track == c->track && o.type == c->type && o.start >= c->start + c->length && o.start < c->start + p->length;
            });
            if (!blocked) c->length = p->length;
            // and the section shows everything that was written
            Project& pr = a.project();
            if (c->start >= pr.loopStart) pr.loopEnd = std::max(pr.loopEnd, c->start + std::min(c->length, p->length));
        }
    }
    emit a.projectChanged();
    notesEdited();
    a.commit(label);
    refresh();
}

void PianoRollView::importNotes(int formatIndex) {
    const auto& fmt = Extensions::get().noteFormats[formatIndex];
    const QString title = QStringLiteral("Import %1").arg(fmt.name);
    const QString path = QFileDialog::getOpenFileName(nullptr, title, QString(), fmt.filter);
    if (path.isEmpty()) return;
    std::vector<NoteTrack> tracks;
    double bpm = 0;
    QString err;
    if (!fmt.read(path, tracks, &bpm, &err)) { QMessageBox::warning(nullptr, title, err); return; }
    if (tracks.empty()) { QMessageBox::information(nullptr, title, QStringLiteral("This file contains no notes.")); return; }
    int pick = 0;
    if (tracks.size() > 1) {
        QStringList names;
        for (auto& t : tracks) names << QStringLiteral("%1 (%2 notes)").arg(t.name).arg(t.notes.size());
        bool ok = false;
        const QString chosen = QInputDialog::getItem(nullptr, title, QStringLiteral("Track to import:"), names, 0, false, &ok);
        if (!ok) return;
        pick = int(names.indexOf(chosen));
    }
    const auto notes = tracks[size_t(pick)].notes;
    editNotes(title, [notes](std::vector<Note>& n) { n.insert(n.end(), notes.begin(), notes.end()); });
}

void PianoRollView::exportNotes(int formatIndex) {
    const auto& fmt = Extensions::get().noteFormats[formatIndex];
    const QString title = QStringLiteral("Export %1").arg(fmt.name);
    auto& a = App::get();
    std::vector<NoteTrack> tracks;
    double bpm;
    QString patternName;
    {
        auto g = a.project().lock();
        Pattern* p = currentPattern();
        if (!p) return;
        bpm = a.project().bpm;
        const Track* t = a.project().track(currentTrack());
        patternName = t ? t->name : QStringLiteral("Clip");
        if (!p->notes.empty()) tracks.push_back({ patternName, p->notes });
    }
    if (tracks.empty()) { QMessageBox::information(nullptr, title, QStringLiteral("This clip has no notes yet.")); return; }
    const QString path = QFileDialog::getSaveFileName(nullptr, title, patternName + QLatin1Char('.') + fmt.extension, fmt.filter);
    if (path.isEmpty()) return;
    QString err;
    if (!fmt.write(path, tracks, bpm, &err)) QMessageBox::warning(nullptr, title, err);
    else emit a.statusMessage(QStringLiteral("Exported %1 tracks to %2").arg(tracks.size()).arg(QDir::toNativeSeparators(path)));
}


int PianoRollView::snap(int tick) const { int s = snapTicks(); return (tick / s) * s; }


int PianoRollView::snapKey(int key) const {
    auto& p = App::get().project();
    if (!m_snapToScale || p.scale == ScaleType::None) return key;
    for (int d = 0; d < 12; ++d) {
        if (noteInScale(key - d, p.scaleRoot, p.scale)) return key - d;
        if (noteInScale(key + d, p.scaleRoot, p.scale)) return key + d;
    }
    return key;
}

// ===========================================================================
// Velocity lane
// ===========================================================================
VelocityView::VelocityView(QQuickItem* parent) : CrispItem(parent) {
    setAcceptedMouseButtons(Qt::LeftButton);
    setAntialiasing(true);
    auto& a = App::get();
    connect(&a, &App::projectChanged, this, [this] { update(); });
    connect(&a, &App::notesChanged, this, [this] { update(); });
    connect(&a, &App::clipSelected, this, [this] { update(); });
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
}

void VelocityView::setRoll(PianoRollView* r) {
    if (r == m_roll) return;
    if (m_roll) disconnect(m_roll, nullptr, this, nullptr);
    m_roll = r;
    if (m_roll) {
        connect(m_roll, &CanvasItem::scrollChanged, this, [this] { update(); });
        connect(m_roll, &PianoRollView::selectionChanged, this, [this] { update(); });
    }
    emit rollChanged();
    update();
}

void VelocityView::paint(QPainter* pp) {
    if (!m_roll) return;
    QPainter& p = *pp;
    const auto& t = Theme::c();
    auto& a = App::get();
    crisp::fill(p, QRectF(0, 0, int(width()), int(height())), t.field);
    crisp::fill(p, QRect(0, 0, PianoRollView::KEYS_W, int(height())), t.panel);
    p.setPen(t.border);
    crisp::hline(p, 0, 0, width(), t.border);
    crisp::vline(p, PianoRollView::KEYS_W, 0, height(), t.border);
    for (int i = 1; i < 4; ++i) crisp::hline(p, height() * i / 4, PianoRollView::KEYS_W + 1, width(), t.gridMinor);
    p.setPen(t.textDim);
    QFont f = Theme::uiFont(); f.setPointSizeF(7.5); p.setFont(f);
    for (int i = 0; i < 2; ++i) {      // what the lane shows: a click changes it
        const QRectF r = modeRect(i);
        if (i == m_mode) crisp::fill(p, r, t.control);
        p.setPen(i == m_mode ? t.text : t.textDim);
        p.drawText(r, Qt::AlignCenter, i == 0 ? QStringLiteral("Velocity") : QStringLiteral("Chance"));
    }
    auto g = a.project().lock();
    Pattern* pat = currentPattern();
    const Track* ch = a.project().track(currentTrack());
    if (!pat || !ch) return;
    const auto* it = &pat->notes;
    p.setClipRect(QRect(PianoRollView::KEYS_W, 0, int(width()), int(height())));
    for (size_t i = 0; i < (*it).size(); ++i) {
        const Note& n = (*it)[i];
        const double x = m_roll->noteX(n) - m_roll->scrollX;
        int h = int((m_mode == 1 ? n.chance : n.velocity) * (int(height()) - 8));
        QColor c = m_roll->selection.count(int(i)) ? t.text : (ch->color.isValid() ? ch->color : t.accent);
        const double w = std::clamp(n.length * m_roll->pxPerTick - 2, 4.0, 14.0);
        QColor body = c;
        body.setAlpha(100);
        crisp::fill(p, QRectF(x, height() - h, w, h), body);
        crisp::fill(p, QRectF(x, height() - h, w, 3), c);
    }
}

void VelocityView::edit(QPointF pt) {
    if (!m_roll) return;
    auto& a = App::get();
    auto g = a.project().lock();
    Pattern* pat = currentPattern();
    if (!pat) return;
    auto& list = pat->notes;
    float v = std::clamp(float(1.0 - pt.y() / (int(height()) - 8)), 0.05f, 1.f);
    const double tickX = pt.x() + m_roll->scrollX;
    for (size_t i = 0; i < list.size(); ++i) {
        const double x = m_roll->noteX(list[i]);
        const bool hit = tickX > x - 3 && tickX < x + std::clamp(list[i].length * m_roll->pxPerTick - 2, 4.0, 14.0) + 2;
        if (hit && (m_roll->selection.empty() || m_roll->selection.count(int(i)))) {
            if (m_mode == 1) list[i].chance = v > 0.97f ? 1.f : std::round(v * 20) / 20;
            else list[i].velocity = v;
            m_changed = true;
        }
    }
    update();
    m_roll->update();
}

QRectF VelocityView::modeRect(int i) const { return QRectF(3, 6 + i * 21, PianoRollView::KEYS_W - 6, 18); }

void VelocityView::mousePressEvent(QMouseEvent* e) {
    m_changed = false;
    e->accept();
    if (e->position().x() < PianoRollView::KEYS_W) {
        for (int i = 0; i < 2; ++i) if (modeRect(i).contains(e->position()) && i != m_mode) { m_mode = i; update(); }
        return;
    }
    edit(e->position());
}
void VelocityView::mouseMoveEvent(QMouseEvent* e) { if ((e->buttons() & Qt::LeftButton) && e->position().x() >= PianoRollView::KEYS_W) edit(e->position()); }
void VelocityView::mouseReleaseEvent(QMouseEvent*) { if (m_changed) App::get().commit(m_mode == 1 ? QStringLiteral("Chance") : QStringLiteral("Velocity")); }

} // namespace halfstar
