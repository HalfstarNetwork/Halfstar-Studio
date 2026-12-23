// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Note Effects — arpeggiator, chords, echoes… between the notes and the instrument.
#include "NoteEffectKit.h"
#include "core/Extensions.h"

namespace halfstar {

class NoteEffectsModule : public Module {
public:
    void startup() override {
        auto& all = Extensions::get().noteEffects;
        for (const auto make : { notefx::arpeggiator, notefx::chord, notefx::strum, notefx::guitarist, notefx::scale, notefx::echo, notefx::velocity, notefx::humanize, notefx::keyRange }) all.push_back(make());
    }
};

HALFSTAR_IMPLEMENT_MODULE(NoteEffectsModule, "HalfstarNoteEffects");

} // namespace halfstar
