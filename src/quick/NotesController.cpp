#include "NotesController.h"
#include "core/App.h"
#include "core/Section.h"
#include "ui/widgets/Meter.h"

#include <algorithm>

namespace halfstar {

static bool place(section::SectionClip* out) {
    auto& a = App::get();
    return section::active(a.project(), a.selectedTrack(), a.selectedClip(), out);
}
// The note list being edited, with the project locked by the caller
static std::vector<Note>* list(section::SectionClip* s) {
    Pattern* p = place(s) ? App::get().project().pattern(s->patternId) : nullptr;
    return p ? &p->notes : nullptr;
}

NotesController::NotesController(QObject* parent) : QObject(parent) {
    auto& a = App::get();
    connect(&a, &App::projectChanged, this, &NotesController::changed);
    connect(&a, &App::notesChanged, this, &NotesController::changed);
    connect(&a, &App::trackSelected, this, &NotesController::changed);
    connect(&a, &App::clipSelected, this, &NotesController::changed);
    connect(&UiClock::instance(), &UiClock::tick, this, [this] {
        auto& app = App::get();
        double at = -1;
        if (app.engine().isPlaying()) {
            auto g = app.project().lock();
            at = app.engine().positionTicks() - app.project().loopStart;
            if (at < 0 || at >= section::length(app.project())) at = -1;
        }
        if (at != m_position) { m_position = at; emit moved(); }
    });
}

int NotesController::track() const {
    auto& a = App::get();
    auto g = a.project().lock();
    const Track* t = a.project().track(a.selectedTrack());
    return t && t->isInstrument() ? t->id : 0;
}
QString NotesController::trackName() const {
    auto& a = App::get();
    auto g = a.project().lock();
    const Track* t = a.project().track(a.selectedTrack());
    return t && t->isInstrument() ? t->name : QString();
}
int NotesController::length() const { auto& p = App::get().project(); auto g = p.lock(); return section::length(p); }
int NotesController::scaleRoot() const { auto& p = App::get().project(); auto g = p.lock(); return p.scaleRoot; }
QString NotesController::scale() const { auto& p = App::get().project(); auto g = p.lock(); return scaleName(p.scale); }

QVariantList NotesController::notes() const {
    QVariantList out;
    auto g = App::get().project().lock();
    section::SectionClip s;
    if (const auto* notes = list(&s))
        for (size_t i = 0; i < notes->size(); ++i)
            if (const Note& n = (*notes)[i]; s.shows(n))
                out << QVariantMap { { "index", int(i) }, { "start", s.viewOf(n.start) }, { "length", n.length }, { "key", n.key }, { "velocity", n.velocity } };
    return out;
}

int NotesController::add(int start, int length, int key, double velocity) {
    auto& a = App::get();
    int begin;
    { auto g = a.project().lock(); begin = a.project().loopStart; if (start < 0 || start >= section::length(a.project())) return -1; }
    if (!a.clipAtTick(a.selectedTrack(), begin + start, true)) return -1;
    int index = -1;
    {
        auto g = a.project().lock();
        section::SectionClip s;
        auto* notes = list(&s);
        if (!notes || start < s.from || start >= s.to) return -1;
        Note n;
        n.start = s.patternTickOf(start);
        n.length = std::max(1, length);
        n.key = std::clamp(key, 0, 127);
        n.velocity = std::clamp(float(velocity), 0.05f, 1.f);
        notes->push_back(n);
        index = int(notes->size()) - 1;
    }
    emit a.notesChanged(0);
    return index;
}

void NotesController::change(int index, const QVariantMap& values) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        section::SectionClip s;
        auto* notes = list(&s);
        if (!notes || index < 0 || index >= int(notes->size())) return;
        Note& n = (*notes)[size_t(index)];
        if (values.contains("start")) n.start = s.patternTickOf(std::clamp(values["start"].toInt(), s.from, std::max(s.from, s.to - 1)));
        if (values.contains("length")) n.length = std::max(1, values["length"].toInt());
        if (values.contains("key")) n.key = std::clamp(values["key"].toInt(), 0, 127);
        if (values.contains("velocity")) n.velocity = std::clamp(values["velocity"].toFloat(), 0.05f, 1.f);
    }
    emit a.notesChanged(0);
}

void NotesController::remove(int index) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        section::SectionClip s;
        auto* notes = list(&s);
        if (!notes || index < 0 || index >= int(notes->size())) return;
        notes->erase(notes->begin() + index);
    }
    emit a.notesChanged(0);
}

void NotesController::commit(const QString& label) { App::get().commit(label); }

void NotesController::play(int key, bool on, double velocity) {
    if (const int t = track()) App::get().engine().liveNote(t, std::clamp(key, 0, 127), float(velocity), on, true);
}

} // namespace halfstar
