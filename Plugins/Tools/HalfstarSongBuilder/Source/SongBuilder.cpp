#include "SongBuilder.h"
#include "core/App.h"
#include "core/Arranging.h"
#include "quick/Studio.h"

#include <algorithm>
#include <cmath>

namespace halfstar {

using namespace songform;

QVariantList SongBuilder::forms() const {
    QVariantList out;
    for (const Form& f : songform::forms()) out << QVariantMap { { "name", f.name }, { "hint", f.hint } };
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

void SongBuilder::replan() {
    m_plan = plan(m_plan.rows, songform::forms()[size_t(m_form)], m_shorter);
    emit changed();
}

void SongBuilder::setForm(int i) {
    if (i < 0 || i >= int(songform::forms().size())) return;
    m_form = i;
    replan();
}

void SongBuilder::setShorter(bool on) { if (on != m_shorter) { m_shorter = on; replan(); } }
void SongBuilder::setBreath(int b) { m_options.breath = Breath(std::clamp(b, 0, 2)); emit changed(); }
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
