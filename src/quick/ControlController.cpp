#include "ControlController.h"
#include "core/App.h"
#include "core/MidiLinks.h"
#include "core/Modulation.h"

#include <algorithm>

namespace halfstar {

ControlController::ControlController(QObject* parent) : QObject(parent) {
    connect(&App::get(), &App::projectChanged, this, &ControlController::rebuild);
    connect(&MidiLinks::instance(), &MidiLinks::changed, this, &ControlController::rebuild);
    connect(&App::get(), &App::controlRequested, this, [this](const QString& show) { setShow({}); setShow(show); });
    rebuild();
}

void ControlController::rebuild() {
    QVariantList macros, lfos, links;
    QString learning;
    {
        auto& p = App::get().project();
        auto g = p.lock();
        for (int i = 0; i < MACRO_COUNT; ++i) {
            QVariantList targets;
            for (const auto& t : p.macros[size_t(i)].targets) {
                const ParamRef ref = resolveParam(p, t.param);
                if (!ref.valid()) continue;     // its plugin is missing: kept, not shown
                targets << QVariantMap { { "param", t.param }, { "label", ref.label }, { "from", t.from * 100 }, { "to", t.to * 100 },
                                         { "range", QStringLiteral("%1 → %2").arg(ref.info.format(ref.info.toValue(t.from)), ref.info.format(ref.info.toValue(t.to))) } };
            }
            macros << QVariantMap { { "id", modulation::macroParam(i) }, { "name", p.macroName(i) }, { "targets", targets } };
        }
        for (const Lfo& l : p.lfos)
            if (const ParamRef ref = resolveParam(p, l.param); ref.valid())
                lfos << QVariantMap { { "id", l.id }, { "param", l.param }, { "label", ref.label }, { "on", l.on }, { "prefix", modulation::lfoParam(l.id, 0).chopped(1) } };
        for (const MidiLink& l : p.midiLinks)
            if (const QString label = MidiLinks::label(p, l.param); !label.isEmpty())
                links << QVariantMap { { "param", l.param }, { "label", label }, { "controller", MidiLinks::describe(p, l.param) } };
        learning = MidiLinks::label(p, MidiLinks::instance().learning());
    }
    if (macros == m_macros && lfos == m_lfos && links == m_links && learning == m_learning) return;
    m_macros = macros;
    m_lfos = lfos;
    m_links = links;
    m_learning = learning;
    emit changed();
}

void ControlController::edit(const QString& label, const std::function<void(Project&)>& fn) {
    auto& a = App::get();
    { auto g = a.project().lock(); fn(a.project()); }
    a.commit(label);
    emit a.projectChanged();
}

void ControlController::renameMacro(int n, const QString& name) {
    if (n < 0 || n >= MACRO_COUNT) return;
    const QString clean = name.trimmed().left(32);
    edit(QStringLiteral("Rename macro"), [&](Project& p) { p.macros[size_t(n)].name = clean == QStringLiteral("Macro %1").arg(n + 1) ? QString() : clean; });
}

void ControlController::unlinkMacro(int n, const QString& param) {
    edit(QStringLiteral("Unlink from the macro"), [&](Project& p) { modulation::unlink(p, n, param); });
}

void ControlController::setRange(int n, const QString& param, double from, double to, bool commit) {
    if (n < 0 || n >= MACRO_COUNT) return;
    const auto apply = [&](Project& p) {
        for (auto& t : p.macros[size_t(n)].targets) {
            if (t.param != param) continue;
            t.from = std::clamp(float(from / 100), 0.f, 1.f);
            t.to = std::clamp(float(to / 100), 0.f, 1.f);
        }
        modulation::setValue(p, modulation::macroParam(n), p.macros[size_t(n)].value);     // heard at once
    };
    if (commit) { edit(QStringLiteral("Range of a macro"), apply); return; }
    auto& p = App::get().project();
    auto g = p.lock();
    apply(p);
}

void ControlController::setLfoOn(int id, bool on) {
    edit(on ? QStringLiteral("Turn LFO on") : QStringLiteral("Turn LFO off"), [&](Project& p) { for (Lfo& l : p.lfos) if (l.id == id) l.on = on; });
}
void ControlController::removeLfo(int id) {
    edit(QStringLiteral("Remove LFO"), [&](Project& p) { modulation::removeLfo(p, id); });
}
void ControlController::learnMacro(int n) { MidiLinks::instance().learn(modulation::macroParam(n)); }
void ControlController::cancelLearning() { MidiLinks::instance().learn({}); }
void ControlController::forget(const QString& param) { MidiLinks::instance().forget(param); }

} // namespace halfstar
