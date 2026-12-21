#include "ParamMenu.h"
#include "core/App.h"
#include "core/MidiLinks.h"
#include "core/Modulation.h"

#include <QMenu>
#include <algorithm>

namespace halfstar {

// One edit of the links, with its step in the history; the Control tab is shown when asked
static void edit(const QString& label, bool show, const std::function<void(Project&)>& fn) {
    auto& a = App::get();
    { auto g = a.project().lock(); fn(a.project()); }
    a.commit(label);
    emit a.projectChanged();
    if (show) emit a.controlRequested();
}

void addParamActions(QMenu& menu, const QString& id) {
    if (id.isEmpty()) return;
    auto& a = App::get();
    QStringList names;
    QString controller;
    int macro = -1;
    {
        auto g = a.project().lock();
        const Project& p = a.project();
        controller = MidiLinks::describe(p, id);
        for (int i = 0; i < MACRO_COUNT; ++i) {
            names << p.macroName(i);
            for (const auto& t : p.macros[size_t(i)].targets) if (t.param == id) macro = i;
        }
    }
    menu.addAction(QStringLiteral("Automate in the Arrangement"), [id] { App::get().createAutomation(id); });
    if (modulation::canMove(id))
        menu.addAction(QStringLiteral("Move with an LFO"), [id] { edit(QStringLiteral("Add LFO"), true, [&](Project& p) { modulation::addLfo(p, id); }); });
    if (modulation::canLink(id)) {
        QMenu* sub = menu.addMenu(QStringLiteral("Move with a macro"));
        for (int i = 0; i < MACRO_COUNT; ++i) {
            QAction* act = sub->addAction(names[i], [id, i] { edit(QStringLiteral("Link to a macro"), true, [&](Project& p) { modulation::link(p, i, id); }); });
            act->setCheckable(true);
            act->setChecked(i == macro);
        }
        if (macro >= 0) {
            sub->addSeparator();
            sub->addAction(QStringLiteral("Unlink"), [id, macro] { edit(QStringLiteral("Unlink from the macro"), false, [&](Project& p) { modulation::unlink(p, macro, id); }); });
        }
    }
    menu.addSeparator();
    menu.addAction(controller.isEmpty() ? QStringLiteral("Learn from a MIDI controller") : QStringLiteral("Learn another MIDI controller"), [id] {
        MidiLinks::instance().learn(id);
        emit App::get().controlRequested();
    });
    if (!controller.isEmpty()) menu.addAction(QStringLiteral("Forget %1").arg(controller), [id] { MidiLinks::instance().forget(id); });
    if (id.contains(QLatin1String("/v/"))) {
        menu.addSeparator();
        menu.addAction(QStringLiteral("Remove this knob"), [id] { edit(QStringLiteral("Remove knob"), false, [&](Project& p) { p.removePluginParam(id); }); });
    }
}

bool isLinked(const Project& p, const QString& id) {
    return std::any_of(p.lfos.begin(), p.lfos.end(), [&](const Lfo& l) { return l.on && l.param == id; }) ||
           std::any_of(p.midiLinks.begin(), p.midiLinks.end(), [&](const MidiLink& l) { return l.param == id; }) ||
           std::any_of(p.macros.begin(), p.macros.end(), [&](const Macro& m) { return std::any_of(m.targets.begin(), m.targets.end(), [&](const MacroTarget& t) { return t.param == id; }); });
}

} // namespace halfstar
