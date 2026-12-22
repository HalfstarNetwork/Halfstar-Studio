#include "SongBuilder.h"
#include "SongEar.h"
#include "audio/Sample.h"
#include "core/App.h"
#include "core/Arranging.h"
#include "quick/Studio.h"

#include <QCursor>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QSettings>
#include <algorithm>
#include <cmath>

namespace halfstar {

using namespace songform;

QVariantList SongBuilder::forms() const {
    QVariantList out;
    for (const Form& f : songform::forms()) out << QVariantMap { { "name", f.name }, { "hint", f.hint } };
    if (!m_heard.sections.empty()) out << QVariantMap { { "name", m_heard.name }, { "hint", m_heard.hint } };
    return out;
}

QStringList SongBuilder::names() const { return arranging::sectionNames(); }

QVariantList SongBuilder::rows() const {
    QVariantList out;
    for (const Row& r : m_plan.rows) out << QVariantMap { { "name", r.name }, { "part", partName(r.part) }, { "color", r.color } };
    return out;
}

QVariantList SongBuilder::sections() const {
    QVariantList out;
    for (size_t i = 0; i < m_plan.sections.size(); ++i) {
        const Section& s = m_plan.sections[i];
        QVariantList cells;
        for (const int c : m_plan.cells[i]) cells << c;
        out << QVariantMap { { "name", s.name }, { "bars", s.bars }, { "color", arranging::sectionColor(s.name) }, { "cells", cells } };
    }
    return out;
}

QString SongBuilder::length() const {
    const int bars = m_plan.bars(), seconds = int(std::lround(bars * m_secondsPerBar));
    return QStringLiteral("%1:%2  ·  %3 bars").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0')).arg(bars);
}

const Form& SongBuilder::formNow() const {
    const auto& all = songform::forms();
    return m_form < int(all.size()) ? all[size_t(m_form)] : m_heard;
}

void SongBuilder::replan() {
    m_plan = plan(m_plan.rows, formNow(), m_shorter);
    emit changed();
}

void SongBuilder::setForm(int i) {
    if (i < 0 || i >= int(songform::forms().size()) + (m_heard.sections.empty() ? 0 : 1)) return;
    m_form = i;
    replan();
}

void SongBuilder::chooseSong() {
    // The finished song that the mix is compared with, then the last one that was heard
    QString before;
    { auto& p = App::get().project(); auto g = p.lock(); before = p.reference; }
    if (before.isEmpty()) before = QSettings().value(QStringLiteral("songbuilder/like")).toString();
    const QString file = QFileDialog::getOpenFileName(nullptr, QStringLiteral("Choose a finished song"), before, QStringLiteral("Audio (*.wav *.mp3 *.flac *.ogg *.aif *.aiff)"));
    if (!file.isEmpty()) like(file);
}

bool SongBuilder::like(const QString& file) {
    auto& a = App::get();
    double bpm;
    int beats;
    { auto g = a.project().lock(); bpm = a.project().tempoAt(a.project().loopStart); beats = a.project().meter.barTicks() == 3 * PPQ ? 3 : 4; }
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    QString error;
    const SamplePtr sound = SampleCache::decodeFile(file, 44100, &error);
    Form heard = sound ? listen(*sound, bpm, beats) : Form {};
    QGuiApplication::restoreOverrideCursor();
    m_problem = !sound ? QStringLiteral("This file cannot be read as a sound.")
              : heard.sections.size() < 2 ? QStringLiteral("No parts were heard in this sound: it has no regular beat, or it is the same from beginning to end.") : QString();
    if (m_problem.isEmpty()) {
        const QString title = QFileInfo(file).completeBaseName();
        heard.name = QStringLiteral("Like “%1”").arg(title.size() > 18 ? title.left(17).trimmed() + QChar(0x2026) : title);
        heard.hint = QStringLiteral("The parts that were heard in %1. Names and lengths can be corrected: click the top of a part").arg(title);
        m_heard = std::move(heard);
        m_form = int(songform::forms().size());
        m_shorter = false;
        QSettings().setValue(QStringLiteral("songbuilder/like"), file);
    }
    replan();
    return m_problem.isEmpty();
}

void SongBuilder::setShorter(bool on) { if (on != m_shorter) { m_shorter = on; replan(); } }
void SongBuilder::setBreath(int b) { m_options.breath = Breath(std::clamp(b, 0, 3)); emit changed(); }
void SongBuilder::setAfter(bool on) { m_options.after = on; emit changed(); }

void SongBuilder::start() {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        const Project& p = a.project();
        m_plan.rows = songform::rows(p);
        m_more = hasMore(p);
        m_secondsPerBar = double(p.meter.barTicks()) / PPQ * 60.0 / p.tempoAt(p.loopStart);
    }
    if (m_plan.rows.empty()) {
        emit a.statusMessage(QStringLiteral("Nothing plays in the loop section yet. Make a few bars that you like, then build a song from them."));
        return;
    }
    m_problem.clear();
    m_options.after = m_more;       // what is already arranged is never lost unless it is asked for
    replan();
    emit openRequested();
}

void SongBuilder::toggle(int section, int row) {
    if (!has(section) || row < 0 || row >= int(m_plan.rows.size())) return;
    int& cell = m_plan.cells[size_t(section)][size_t(row)];
    cell = cell == Out ? In : cell == In ? Late : Out;
    emit changed();
}

void SongBuilder::setBars(int section, int bars) {
    if (!has(section)) return;
    m_plan.sections[size_t(section)].bars = std::clamp(bars, 1, 64);
    emit changed();
}

void SongBuilder::rename(int section, const QString& name) {
    if (!has(section) || name.trimmed().isEmpty()) return;
    m_plan.sections[size_t(section)].name = name.trimmed();
    emit changed();
}

void SongBuilder::duplicateSection(int section) {
    if (!has(section) || m_plan.sections.size() >= 40) return;
    const Section copy = m_plan.sections[size_t(section)];
    const std::vector<int> cells = m_plan.cells[size_t(section)];
    m_plan.sections.insert(m_plan.sections.begin() + section + 1, copy);
    m_plan.cells.insert(m_plan.cells.begin() + section + 1, cells);
    emit changed();
}

void SongBuilder::moveSection(int section, int by) {
    if (!has(section) || !has(section + by)) return;
    std::swap(m_plan.sections[size_t(section)], m_plan.sections[size_t(section + by)]);
    std::swap(m_plan.cells[size_t(section)], m_plan.cells[size_t(section + by)]);
    emit changed();
}

void SongBuilder::removeSection(int section) {
    if (!has(section) || m_plan.sections.size() < 2) return;
    m_plan.sections.erase(m_plan.sections.begin() + section);
    m_plan.cells.erase(m_plan.cells.begin() + section);
    emit changed();
}

void SongBuilder::build() {
    if (m_plan.rows.empty()) return;
    auto& a = App::get();
    a.engine().stop();
    int at = 0;
    {
        auto g = a.project().lock();
        at = write(a.project(), m_plan, m_options);
    }
    a.engine().setPosition(at);
    a.notifyChanged(true);
    a.commit(QStringLiteral("Build a song"));
    if (auto* s = Studio::instance()) emit s->panelRequested(QStringLiteral("arrangement"));
    emit a.statusMessage(QStringLiteral("Your song is in the Arrangement. Copies of a clip are linked: change one and all of them follow, or make it unique."));
}

} // namespace halfstar
