#pragma once
// Note effects: they change the notes on their way from a clip, or a keyboard, to the instrument
// (arpeggiator, chords, echoes...). What is written in the clip stays as it is.
//
// The effects come from plugins (Plugins/Tools/HalfstarNoteEffects): a NoteEffectType describes one and
// makes the NoteProcessor that does the work, and is registered in Extensions::noteEffects. A track has
// a chain of them (Track::noteEffects), and the engine one NoteChain for each track.
#include "NoteEvent.h"
#include "Project.h"

#include <functional>
#include <memory>
#include <vector>

namespace halfstar {

// The part of the song that is being played, a few milliseconds long
struct NoteClock {
    double tick = 0;            // place in the song of the first sample: it jumps when the song loops
    double now = 0;             // the same without jumps: what is planned for later is noted with it
    double ticksPerSample = 0.004;
    int frames = 0;
    double from = 0, to = 0;    // what begins in this part: from <= tick < to. See begins()
    bool playing = false;       // otherwise `tick` only counts the time
    bool jumped = false;        // this part does not follow the previous one
    bool ending = false;        // the song is over, its last notes ring out
    unsigned pass = 0;          // times the song or its loop has started
    int scaleRoot = 0;
    ScaleType scale = ScaleType::None;
    int barTicks = TICKS_PER_BAR;
    double ticksPerSecond = 192;

    // Every tick belongs to one part and to one of its samples, however the song is cut
    static constexpr double EARLY = 0.48;       // of a sample
    int sampleOf(double songTick) const { return at(songTick - tick); }
    int sampleOfNow(double later) const { return at(later - now); }
    double tickOf(int offset) const { return tick + offset * ticksPerSample; }
    double nowOf(int offset) const { return now + offset * ticksPerSample; }
    double toNow(double songTick) const { return songTick - tick + now; }
private:
    int at(double ticks) const;
};

class NoteProcessor {
public:
    virtual ~NoteProcessor() = default;
    // Forgets the keys that are down and what was planned
    virtual void reset() {}
    // in: sorted by offset, releases first. A release is known by its voiceTag, its key can be another
    // one. out: in any order. Every note that is started must be stopped, with the tag it was given.
    // Called by the audio thread
    virtual void process(const std::vector<NoteEvent>& in, std::vector<NoteEvent>& out, const std::vector<float>& params, const NoteClock& clock) = 0;

protected:
    // For the notes that an effect adds. Two effects of a chain do not give the same ones
    int newTag() { return 0x20000000 | (m_seed & 0xff) << 20 | int(m_tags++ & 0xfffff); }
    // From 0 to 1, the same each time the song is exported
    float chance(int a, int b = 0) const;
private:
    friend class NoteChain;
    int m_seed = 1;             // number of the effect in the project
    unsigned m_tags = 0;
};

struct NoteEffectType {
    QString id;                 // stored in projects: never change it
    QString name, tip;
    QString icon, color;
    std::vector<ParamInfo> params;
    std::function<std::unique_ptr<NoteProcessor>()> create;
};

namespace notefx {
const NoteEffectType* find(const QString& id);              // nullptr when its plugin is missing or off
const std::vector<ParamInfo>& paramsOf(const QString& id);
QString nameOf(const NoteSlot& slot);
NoteSlot make(Project& p, const QString& id);               // with its own number

// Writes what is heard into the clips of a track, and takes its note effects away. Returns how many
// clips changed. Clips that shared their notes still do
int write(Project& p, int track);
}

// The note effects of a track, with what they are doing
class NoteChain {
public:
    // Makes what is missing (main thread, project locked)
    void sync(const std::vector<NoteSlot>& effects);
    // True once after effects were added, removed, moved, turned on or off: the instrument must
    // let go of its notes, their releases may not come
    bool takeChanged(const std::vector<NoteSlot>& effects);
    bool active() const { return m_active; }
    // False between a change of the list and sync()
    bool follows(const std::vector<NoteSlot>& effects) const {
        return std::equal(effects.begin(), effects.end(), m_links.begin(), m_links.end(), [](const NoteSlot& s, const Link& l) { return s.uid == l.uid && s.type == l.type; });
    }
    void reset();
    // Every key goes up; what was planned (echoes) is still heard
    void releaseKeys();

    struct Part { int at = 0, frames = 0; double tick = 0, ticksPerSample = 0; unsigned pass = 0; };
    // The events of a block, whose parts follow each other in it
    void process(std::vector<NoteEvent>& events, const std::vector<NoteSlot>& effects, const Part* parts, int count, NoteClock clock);

    static void sort(std::vector<NoteEvent>& events);

private:
    struct Link { int uid = 0; QString type; bool on = true; std::unique_ptr<NoteProcessor> processor; size_t params = 0; };
    void guard(std::vector<NoteEvent>& events);
    std::vector<Link> m_links;
    bool m_active = false, m_changed = false, m_release = false, m_wasPlaying = false;
    double m_now = 0, m_next = 0, m_to = 0;
    struct Key { int tag, key; };
    std::vector<Key> m_down;        // what comes in
    std::vector<Key> m_heard;       // what goes to the instrument
    std::vector<NoteEvent> m_in, m_out, m_done;
};

} // namespace halfstar
