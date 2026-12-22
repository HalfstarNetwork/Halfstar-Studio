#include "IdeaBoard.h"
#include "core/App.h"
#include "core/ProjectFiles.h"
#include "core/Section.h"

#include <QCursor>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <cmath>

namespace halfstar {

void IdeaBoard::read() {
    m_list.clear();
    for (const QString& name : ideas::list()) {
        Project p;
        if (!ideas::load(name, p, nullptr)) continue;
        const int bars = std::max(1, p.loopEnd / p.meter.barTicks());
        QStringList about { bars == 1 ? QStringLiteral("1 bar") : QStringLiteral("%1 bars").arg(bars), QStringLiteral("%1 BPM").arg(int(std::lround(p.bpm))) };
        if (p.scale != ScaleType::None) about << noteName(p.scaleRoot).chopped(1) + QLatin1Char(' ') + scaleName(p.scale).toLower();
        QStringList tracks;
        for (const Track& t : p.tracks) if (t.kind != TrackKind::Bus) tracks << t.name;
        about << tracks.join(QStringLiteral(", "));
        m_list << QVariantMap { { "name", name }, { "about", about.join(QStringLiteral("  ·  ")) }, { "listen", QFileInfo::exists(ideas::listenPath(name)) } };
    }
    emit changed();
}

void IdeaBoard::start() {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        m_place = section::text(a.project());
        m_suggested = a.project().title;
    }
    const QString base = m_suggested;
    for (int i = 2; ideas::exists(m_suggested); ++i) m_suggested = QStringLiteral("%1 %2").arg(base).arg(i);
    m_problem.clear();
    read();
    emit openRequested();
}

bool IdeaBoard::keep(const QString& wanted) {
    const QString name = wanted.trimmed();
    if (name.isEmpty()) return false;
    auto& a = App::get();
    m_problem.clear();
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    a.engine().stop();
    a.engine().storePluginStates();
    // Read from a copy: writing its sounds takes time, and the song does not wait
    Project now;
    { auto g = a.project().lock(); a.project().copyTo(now); }
    QString error;
    const bool ok = ideas::save(now, name, &error);
    if (ok) {       // and a recording, to find it again by ear
        AudioEngine::ExportOptions o;
        o.part = AudioEngine::ExportOptions::Part::Section;
        o.wavPath = ideas::listenPath(name);
        o.bits = 16;
        o.tailSeconds = 0;
        QFile::remove(o.wavPath);
        a.engine().exportSong(o, [](double) { return true; }, nullptr);
    }
    QGuiApplication::restoreOverrideCursor();
    if (!ok) return fail(error);
    emit a.statusMessage(QStringLiteral("“%1” is kept. Find it in any song: Arrangement › Tools › My ideas.").arg(name));
    read();
    return true;
}

void IdeaBoard::listen(const QString& name) { App::get().engine().previewSample(ideas::listenPath(name)); }
void IdeaBoard::stop() { App::get().engine().stopPreview(); }

bool IdeaBoard::add(const QString& name) {
    auto& a = App::get();
    stop();
    Project from;
    QString error;
    if (!ideas::load(name, from, &error)) return fail(QStringLiteral("“%1” could not be opened: %2").arg(name, error));
    const auto lost = files::missing(from);
    int first;
    { auto g = a.project().lock(); first = ideas::add(a.project(), from, a.project().loopStart, m_inKey); }
    if (!first) return fail(QStringLiteral("There is nothing in this idea."));
    a.notifyChanged(true);
    a.selectTrack(first);
    a.commit(QStringLiteral("Add %1").arg(name));
    emit a.statusMessage(lost.isEmpty() ? QStringLiteral("“%1” is at the beginning of the loop section, on tracks of its own.").arg(name) : QStringLiteral("%1 of its sounds could not be found.").arg(lost.size()));
    return true;
}

void IdeaBoard::remove(const QString& name) {
    stop();
    if (!ideas::trash(name)) { fail(QStringLiteral("“%1” could not be moved to the recycle bin.").arg(name)); return; }
    m_problem.clear();
    read();
}

} // namespace halfstar
