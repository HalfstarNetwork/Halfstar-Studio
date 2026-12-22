#include "MixesController.h"
#include "core/App.h"
#include "core/Finish.h"
#include "core/Mixes.h"
#include "ReferenceController.h"

#include "ui/TrackActions.h"

#include <QInputDialog>

namespace halfstar {

MixesController::MixesController(QObject* parent) : QObject(parent) {
    connect(&App::get(), &App::projectChanged, this, &MixesController::rebuild);
    rebuild();
}

void MixesController::rebuild() {
    QVariantList now;
    int current = 0;
    {
        auto& p = App::get().project();
        auto g = p.lock();
        for (const Mix& m : p.mixes) now << QVariantMap { { "id", m.id }, { "name", m.name } };
        current = p.mix;
    }
    if (now == m_list && current == m_current) return;
    m_list = now;
    m_current = current;
    emit changed();
}

void MixesController::follow(const QString& label) {
    auto& a = App::get();
    std::map<int, QByteArray> states;
    {
        auto g = a.project().lock();
        if (const Mix* m = mixes::find(a.project(), a.project().mix)) states = mixes::pluginStates(*m);
    }
    a.engine().restoreEffectStates(states);
    a.notifyChanged(true);
    a.commit(label);
}

void MixesController::add() {
    auto& a = App::get();
    a.engine().storePluginStates();
    { auto g = a.project().lock(); mixes::add(a.project()); }
    follow(QStringLiteral("Keep this mix"));
    emit a.statusMessage(QStringLiteral("The mix is kept. You are now in a copy of it: change what you like, and go from one to the other."));
}

void MixesController::go(int id) {
    if (id == m_current) return;
    auto& a = App::get();
    a.engine().storePluginStates();
    QString name;
    {
        auto g = a.project().lock();
        if (!mixes::go(a.project(), id)) return;
        name = mixes::find(a.project(), id)->name;
    }
    follow(QStringLiteral("Go to %1").arg(name));
}

void MixesController::rough() { roughMix(); }

QVariantList MixesController::findings() const {
    QVariantList l;
    for (size_t i = 0; i < m_findings.size(); ++i) {
        const auto& f = m_findings[i];
        l << QVariantMap { { "title", f.title }, { "text", f.text }, { "fix", f.fix }, { "done", bool(m_repaired[i]) }, { "track", f.track } };
    }
    return l;
}

bool MixesController::check() {
    std::vector<mixcheck::Finding> found;
    const bool ok = checkMix(found);
    m_findings = ok ? found : std::vector<mixcheck::Finding> {};
    m_repaired.assign(m_findings.size(), false);
    emit checked();
    return ok;
}

void MixesController::finish(double lufs, double tone, bool likeReference) {
    finish::Goal goal;
    goal.lufs = float(lufs);
    goal.tone = float(tone);
    if (auto* r = ReferenceController::instance(); r && likeReference) goal.reference = r->sample();
    finish::Report report;
    QString error;
    if (finishSong(goal, report, error))
        m_finished = { { "before", double(report.before) }, { "after", double(report.after) }, { "peak", double(report.peak) }, { "held", report.held }, { "tone", report.tone }, { "error", QString() } };
    else m_finished = { { "error", error.isEmpty() ? QStringLiteral("It was stopped.") : error } };
    emit finishedChanged();
}

void MixesController::repair(int i) {
    if (i < 0 || size_t(i) >= m_findings.size() || m_repaired[size_t(i)]) return;
    if (!mixcheck::repair(m_findings[size_t(i)])) return;
    m_repaired[size_t(i)] = true;
    auto& a = App::get();
    a.notifyChanged(true);
    a.commit(m_findings[size_t(i)].fix);
    emit checked();
}

void MixesController::next() {
    for (int i = 0; i < m_list.size(); ++i)
        if (m_list[i].toMap()["id"].toInt() == m_current) return go(m_list[(i + 1) % m_list.size()].toMap()["id"].toInt());
}

void MixesController::rename(int id) {
    auto& a = App::get();
    QString name;
    { auto g = a.project().lock(); if (const Mix* m = mixes::find(a.project(), id)) name = m->name; }
    if (name.isEmpty()) return;
    bool ok = false;
    const QString wanted = QInputDialog::getText(nullptr, QStringLiteral("Rename mix"), QStringLiteral("Name:"), QLineEdit::Normal, name, &ok).trimmed();
    if (!ok || wanted.isEmpty() || wanted == name) return;
    { auto g = a.project().lock(); mixes::rename(a.project(), id, wanted); }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Rename mix"));
}

void MixesController::remove(int id) {
    auto& a = App::get();
    a.engine().storePluginStates();
    { auto g = a.project().lock(); if (!mixes::remove(a.project(), id)) return; }
    follow(QStringLiteral("Delete mix"));
}

} // namespace halfstar
