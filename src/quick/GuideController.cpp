#include "GuideController.h"
#include "Studio.h"
#include "core/App.h"

#include <QDir>
#include <QSettings>
#include <algorithm>
#include <functional>
#include <set>

namespace halfstar {

static const QString kDone = QStringLiteral("ui/tourDone");

GuideController::GuideController(Studio* studio) : QObject(studio), m_studio(studio) {
    // Offered to those who begin: nothing was ever made here
    if (!studio->automation() && !QSettings().contains(kDone) && QDir(App::projectsDir()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).isEmpty()) QSettings().setValue(kDone, false);
    m_pause.setSingleShot(true);
    m_pause.setInterval(1300);
    connect(&m_pause, &QTimer::timeout, this, &GuideController::next);
    auto& a = App::get();
    connect(&a, &App::historyChanged, this, &GuideController::check);
    connect(studio, &Studio::transportChanged, this, [this] { if (m_step == Listen && m_studio->playing()) succeed(); });
    connect(studio, &Studio::dialogRequested, this, [this](const QString& name) { if (m_step == Export && name == QStringLiteral("export")) succeed(); });
    // What was changed elsewhere does not count for this step
    connect(studio, &Studio::currentPanelChanged, this, [this] {
        if (m_step == Off) return;
        m_before = state();
        emit changed();
    });
    connect(&a, &App::projectReplaced, this, [this] {
        if (m_step != Off) m_before = state();
        if (m_waiting && ready()) go(Listen);
        else emit changed();
    });
    connect(studio, &Studio::projectOpened, this, [this] {
        if (m_step == Off && !m_studio->automation() && ready() && QSettings().contains(kDone) && !QSettings().value(kDone).toBool()) go(Offer);
    });
}

bool GuideController::ready() const {
    auto& a = App::get();
    auto g = a.project().lock();
    const Project& p = a.project();
    return std::any_of(p.clips.begin(), p.clips.end(), [&](const Clip& c) { const Pattern* pat = c.type == ClipType::Notes ? p.pattern(c.patternId) : nullptr; return pat && !pat->notes.empty(); });
}

GuideController::State GuideController::state() const {
    auto& a = App::get();
    auto g = a.project().lock();
    State s;
    const auto mix = [](size_t& to, size_t v) { to ^= v + 0x9e3779b9 + (to << 6) + (to >> 2); };
    for (const Pattern& p : a.project().patterns) for (const Note& n : p.notes) for (const int v : { n.start, n.length, n.key }) mix(s.notes, std::hash<int>()(v));
    s.clips = int(std::count_if(a.project().clips.begin(), a.project().clips.end(), [](const Clip& c) { return c.type != ClipType::Automation; }));
    for (const Track& t : a.project().tracks) mix(s.volumes, std::hash<float>()(t.volume));
    mix(s.volumes, std::hash<float>()(a.project().master.volume));
    return s;
}

QString GuideController::target() const {
    static const QString keys[] = { {}, QStringLiteral("play"), QStringLiteral("sequencer"), QStringLiteral("pianoroll"), QStringLiteral("arrangement"), QStringLiteral("mixer"), {}, {} };
    return m_step < 0 || m_succeeded ? QString() : keys[m_step];
}

void GuideController::start() {
    m_waiting = !ready();
    if (!m_waiting) { go(Listen); return; }
    go(Offer);
    emit m_studio->newProjectRequested();
}

void GuideController::go(int step) {
    m_pause.stop();
    m_step = step;
    m_succeeded = false;
    if (step != Offer) m_waiting = false;
    if (step == Off || step == End) QSettings().setValue(kDone, true);
    m_before = state();
    emit changed();
}
void GuideController::next() { if (m_step > Offer) go(m_step >= End ? int(Off) : m_step + 1); }
void GuideController::close() { go(Off); }

void GuideController::succeed() {
    if (m_succeeded) return;
    m_succeeded = true;
    m_pause.start();
    emit changed();
}

void GuideController::check() {
    if (m_step < Beat || m_step > Mix || m_succeeded) return;
    const State now = state();
    const QString panel = m_studio->currentPanel();
    if ((m_step == Beat && panel == QStringLiteral("Sequencer") && now.notes != m_before.notes) ||
        (m_step == Melody && panel == QStringLiteral("Piano roll") && now.notes != m_before.notes) ||
        (m_step == Longer && now.clips > m_before.clips) ||
        (m_step == Mix && now.volumes != m_before.volumes)) succeed();
}

void GuideController::showMe() {
    auto& a = App::get();
    if (m_step == Listen) { m_studio->togglePlay(); return; }
    if (m_step == Export) { m_studio->showExport(); return; }
    if (m_step == Melody) {
        // The track that has a melody, or chords: the one with the most different keys
        int best = 0, most = 0;
        {
            auto g = a.project().lock();
            const Project& p = a.project();
            for (const Clip& c : p.clips) {
                const Track* t = p.track(c.track);
                const Pattern* pat = c.type == ClipType::Notes ? p.pattern(c.patternId) : nullptr;
                if (!t || !pat || t->type == InstrumentType::DrumPads) continue;
                std::set<int> keys;
                for (const Note& n : pat->notes) keys.insert(n.key);
                if (int(keys.size()) > most) { most = int(keys.size()); best = c.id; }
            }
        }
        if (best) { a.openPianoRoll(best); return; }
    }
    if (const QString key = target(); !key.isEmpty()) emit m_studio->panelRequested(key);
}

} // namespace halfstar
