#include "SpectrumItem.h"
#include "ReferenceController.h"
#include "core/App.h"
#include "core/PluginManager.h"
#include "core/Params.h"
#include "ui/Theme.h"
#include "ui/widgets/Meter.h"

#include <QPainterPath>
#include <cmath>

namespace halfstar {

static constexpr int kBands = SpectrumAnalyser::BANDS;
static constexpr double kLow = SpectrumAnalyser::LOW, kHigh = SpectrumAnalyser::HIGH;

SpectrumItem::SpectrumItem(QQuickItem* parent) : CrispItem(parent) {
    setAntialiasing(true);
    connect(&UiClock::instance(), &UiClock::tick, this, &SpectrumItem::tick);
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
    if (auto* r = ReferenceController::instance()) connect(r, &ReferenceController::changed, this, [this] { update(); });
    connect(&App::get(), &App::projectChanged, this, [this] {
        bool gone;
        { auto g = App::get().project().lock(); gone = m_against && !App::get().project().track(m_against); }
        if (gone) setAgainst(0);
    });
    connect(&App::get(), &App::projectReplaced, this, [this] { setAgainst(0); });
    connect(&App::get(), &App::trackSelected, this, [this] { startAgain(); update(); });
}

void SpectrumItem::tick() {
    if (!isVisible() || (++m_frame & 1)) return;
    bool moved = m_spectrum.update(App::get().selectedTrack());
    if (m_against && m_against != App::get().selectedTrack()) {
        moved |= m_other.updateAgainst(m_against);
        m_masking.feed(m_spectrum.now(), m_other.now());
        if (!(m_frame % 16)) if (const bool c = !m_masking.zones(1).empty(); c != m_crowded) { m_crowded = c; emit crowdedChanged(); }
    }
    if (moved) update();
}

void SpectrumItem::startAgain() {
    m_masking.clear();
    m_other = {};
    if (m_crowded) { m_crowded = false; emit crowdedChanged(); }
}

void SpectrumItem::setAgainst(int track) {
    if (track == m_against) return;
    m_against = track;
    if (!track) App::get().engine().against().watch(Scope::NOBODY);
    startAgain();
    emit againstChanged();
    update();
}

void SpectrumItem::makeRoom() {
    auto& a = App::get();
    const auto zones = m_masking.zones();
    if (zones.empty()) { emit a.statusMessage(QStringLiteral("Play both tracks together for a moment: nothing is covered so far.")); return; }
    const EffectType type = effectForFeature(QStringLiteral("effect:Dynamic EQ"));
    if (nativeProvides(type) != QStringLiteral("effect:Dynamic EQ") || !PluginManager::instance().hasFeature(QStringLiteral("effect:Dynamic EQ"))) { emit a.statusMessage(QStringLiteral("The Dynamic EQ is turned off: see Settings › Plugins.")); return; }
    QString mine, theirs;
    bool done = false;
    {
        auto g = a.project().lock();
        const Track* me = a.project().track(a.selectedTrack());
        Track* other = a.project().track(m_against);
        if (!me || !other || me->id == MASTER_ID || me->id == other->id) return;
        const int number = a.project().trackNumber(me->id);
        mine = me->name;
        theirs = other->name;
        // Once for each pair of tracks: the one that was made before is set again
        const int side = sidechainParam(type);
        auto it = std::find_if(other->effects.begin(), other->effects.end(), [&](const EffectSlot& e) { return e.type == type && side >= 0 && size_t(side) < e.params.size() && int(e.params[size_t(side)]) == number; });
        if (it != other->effects.end()) done = roomFor(zones, number, *it);
        else if (other->effects.size() < MAX_EFFECTS_PER_TRACK) {
            EffectSlot e;
            e.type = type;
            if ((done = roomFor(zones, number, e))) {
                e.uid = a.project().newId();
                other->effects.push_back(e);
                ++a.project().structureVersion;
            }
        }
    }
    if (!done) return;
    a.notifyChanged(true);
    a.commit(QStringLiteral("Make room"));
    startAgain();
    emit a.statusMessage(QStringLiteral("“%1” now steps back for “%2” in %3 places: see its Dynamic EQ.").arg(theirs, mine).arg(zones.size()));
}

void SpectrumItem::paint(QPainter* pp) {
    QPainter& p = *pp;
    const auto& t = Theme::c();
    const double w = width(), h = height();
    crisp::fill(p, QRectF(0, 0, w, h), t.field);
    p.setFont(Theme::uiFont(7));
    for (const auto& [f, label] : { std::pair(50.0, "50"), std::pair(100.0, "100"), std::pair(200.0, "200"), std::pair(500.0, "500"), std::pair(1000.0, "1k"), std::pair(2000.0, "2k"), std::pair(5000.0, "5k"), std::pair(10000.0, "10k") }) {
        const double x = std::log(f / kLow) / std::log(kHigh / kLow) * w;
        crisp::vline(p, x, 0, h - 12, t.gridMinor);
        p.setPen(t.textDim);
        p.drawText(QRectF(x - 16, h - 12, 32, 11), Qt::AlignCenter, QString::fromLatin1(label));
    }
    const double base = h - 13;
    QColor color = t.accent;
    { auto& pr = App::get().project(); auto g = pr.lock(); if (const Track* tr = pr.track(App::get().selectedTrack()); tr && tr->color.isValid()) color = tr->color; }
    auto curve = [&](const std::vector<float>& v) {
        QPainterPath path(QPointF(0, base - v[0] * (base - 4)));
        for (int b = 1; b < kBands; ++b) path.lineTo((b + 0.5) * w / kBands, base - v[size_t(b)] * (base - 4));
        path.lineTo(w, base - v.back() * (base - 4));
        return path;
    };
    p.setClipRect(QRectF(0, 0, w, base));
    QPainterPath area = curve(m_spectrum.level());
    area.lineTo(w, base);
    area.lineTo(0, base);
    area.closeSubpath();
    QColor fill = color;
    fill.setAlpha(80);
    p.fillPath(area, fill);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(color, 1.3));
    p.drawPath(curve(m_spectrum.level()));
    if (m_against && m_against != App::get().selectedTrack()) {
        QColor theirs = t.textDim;
        { auto& pr = App::get().project(); auto g = pr.lock(); if (const Track* tr = pr.track(m_against); tr && tr->color.isValid()) theirs = tr->color; }
        // Red where the other one covers this one
        QColor red(0xe5, 0x48, 0x4d);
        for (int b = 0; b < kBands; ++b) if (const float c = m_masking.covered(b); c > 0.12f) {
            red.setAlpha(std::min(170, int(c * 230)));
            p.fillRect(QRectF(b * w / kBands, 0, w / kBands + 0.6, base), red);
        }
        p.setPen(QPen(theirs, 1.3, Qt::DashLine));
        p.drawPath(curve(m_other.level()));
    }
    // On the master: the tone of the reference song, to see what the mix has more or less of
    if (const auto* r = ReferenceController::instance(); r && App::get().selectedTrack() == MASTER_ID)
        if (const auto tone = r->tone(); !tone.empty()) {
            p.setPen(QPen(t.text, 1.2, Qt::DashLine));
            p.drawPath(curve(tone));
            p.setPen(t.textDim);
            p.drawText(QRectF(4, 2, w - 8, 12), Qt::AlignRight | Qt::AlignTop, QStringLiteral("- - reference"));
        }
    QColor hold = t.text;
    hold.setAlpha(70);
    p.setPen(QPen(hold, 1));
    p.drawPath(curve(m_spectrum.hold()));
}

} // namespace halfstar
