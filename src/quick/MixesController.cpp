#include "MixesController.h"
#include "core/App.h"
#include "core/Mixes.h"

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
