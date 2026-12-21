#include "ClipController.h"
#include "core/App.h"
#include "core/Takes.h"

#include <QFileInfo>
#include <cmath>

namespace halfstar {

ClipController::ClipController(QObject* parent) : QObject(parent) {
    connect(&App::get(), &App::clipSelected, this, &ClipController::changed);
    connect(&App::get(), &App::projectChanged, this, &ClipController::changed);
}

template <class T> T ClipController::read(T none, const std::function<T(const Clip&)>& fn) const {
    auto& a = App::get();
    auto g = a.project().lock();
    const Clip* c = a.project().clip(a.selectedClip());
    return c ? fn(*c) : none;
}

void ClipController::edit(const QString& label, bool commit, bool structural, const std::function<void(Clip&)>& fn) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        for (const int id : a.selectedClips()) if (Clip* c = a.project().clip(id)) fn(*c);
        if (structural && commit) ++a.project().structureVersion;
    }
    if (commit) { a.notifyChanged(structural); a.commit(label); }
    else emit a.projectChanged();
}

int ClipController::count() const { return int(App::get().selectedClips().size()); }

QString ClipController::type() const {
    auto& a = App::get();
    auto g = a.project().lock();
    int seen = -1;
    for (const int id : a.selectedClips()) {
        const Clip* c = a.project().clip(id);
        if (!c) continue;
        if (seen >= 0 && seen != int(c->type)) return {};
        seen = int(c->type);
    }
    return seen < 0 ? QString() : QStringList { "notes", "audio", "automation" }[seen];
}

QString ClipController::name() const {
    return read<QString>({}, [](const Clip& c) {
        if (!c.name.isEmpty()) return c.name;
        if (c.type == ClipType::Audio) return QFileInfo(c.audioPath).completeBaseName();
        const Track* t = App::get().project().track(c.track);
        return t ? t->name : QString();
    });
}
void ClipController::setName(const QString& n) {
    if (n.trimmed() != name()) edit(QStringLiteral("Rename clip"), true, false, [n](Clip& c) { c.name = n.trimmed(); });
}

QString ClipController::place() const {
    return read<QString>({}, [](const Clip& c) {
        const double from = double(c.start) / TICKS_PER_BAR + 1, bars = double(c.length) / TICKS_PER_BAR;
        return QStringLiteral("Bar %1 · %2 %3").arg(QString::number(from, 'g', 4), QString::number(bars, 'g', 3), bars == 1 ? QStringLiteral("bar") : QStringLiteral("bars"));
    });
}
QColor ClipController::color() const {
    return read<QColor>({}, [](const Clip& c) {
        const Track* t = App::get().project().track(c.track);
        return c.color.isValid() ? c.color : t ? t->color : QColor();
    });
}
bool ClipController::muted() const { return read<bool>(false, [](const Clip& c) { return c.muted; }); }
void ClipController::setMuted(bool on) { edit(QStringLiteral("Mute clip"), true, false, [on](Clip& c) { c.muted = on; }); }
int ClipController::transpose() const { return read<int>(0, [](const Clip& c) { return c.transpose; }); }
qreal ClipController::gain() const { return read<qreal>(0, [](const Clip& c) { return c.gain > 1e-3f ? 20.0 * std::log10(double(c.gain)) : -60.0; }); }
qreal ClipController::pitch() const { return read<qreal>(0, [](const Clip& c) { return qreal(c.pitch); }); }
qreal ClipController::fadeIn() const { return read<qreal>(0, [](const Clip& c) { return qreal(c.fadeIn) / PPQ; }); }
qreal ClipController::fadeOut() const { return read<qreal>(0, [](const Clip& c) { return qreal(c.fadeOut) / PPQ; }); }
bool ClipController::tempoSync() const { return read<bool>(false, [](const Clip& c) { return c.tempoSync; }); }
void ClipController::setTempoSync(bool on) { edit(QStringLiteral("Follow the tempo"), true, true, [on](Clip& c) { if (c.type == ClipType::Audio) c.tempoSync = on; }); }
int ClipController::takes() const { return read<int>(1, [](const Clip& c) { return c.type == ClipType::Audio ? c.takes : 1; }); }
int ClipController::take() const { return read<int>(0, [](const Clip& c) { return c.take; }); }
void ClipController::setTake(int take) {
    if (take != this->take()) edit(QStringLiteral("Take %1").arg(take + 1), true, false, [take](Clip& c) { if (c.takes > 1) takes::choose(c, take); });
}
bool ClipController::linked() const {
    return read<bool>(false, [](const Clip& c) { return c.type == ClipType::Notes && App::get().project().linkedCount(c.patternId) > 1; });
}
QStringList ClipController::palette() const {
    QStringList l;
    for (int i = 0; i < 12; ++i) l << Project::paletteColor(i).name();
    return l;
}

void ClipController::set(const QString& key, qreal value, bool commit) {
    if (key == QStringLiteral("transpose")) edit(QStringLiteral("Transpose clip"), commit, false, [=](Clip& c) { c.transpose = std::clamp(int(std::round(value)), -48, 48); });
    else if (key == QStringLiteral("gain")) edit(QStringLiteral("Clip gain"), commit, false, [=](Clip& c) { c.gain = value <= -59.5 ? 0.f : float(std::pow(10.0, std::clamp(value, -60.0, 12.0) / 20.0)); });
    else if (key == QStringLiteral("pitch")) edit(QStringLiteral("Clip pitch"), commit, true, [=](Clip& c) { c.pitch = float(std::clamp(value, -24.0, 24.0)); });
    else if (key == QStringLiteral("fadeIn")) edit(QStringLiteral("Fade in"), commit, false, [=](Clip& c) { c.fadeIn = std::clamp(int(value * PPQ), 0, std::max(0, c.length - c.fadeOut)); });
    else if (key == QStringLiteral("fadeOut")) edit(QStringLiteral("Fade out"), commit, false, [=](Clip& c) { c.fadeOut = std::clamp(int(value * PPQ), 0, std::max(0, c.length - c.fadeIn)); });
}

void ClipController::setColor(const QString& color) {
    const QColor c(color);
    edit(QStringLiteral("Clip colour"), true, false, [&](Clip& clip) { clip.color = color.isEmpty() ? QColor() : c; });
}

void ClipController::makeUnique() {
    auto& a = App::get();
    { auto g = a.project().lock(); for (const int id : a.selectedClips()) if (const Clip* c = a.project().clip(id); c && c->type == ClipType::Notes) a.project().makeUnique(id); }
    a.notifyChanged(false);
    a.commit(QStringLiteral("Make unique"));
}

void ClipController::open() { App::get().openPianoRoll(App::get().selectedClip()); }

} // namespace halfstar
