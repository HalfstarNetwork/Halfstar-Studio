// A VST3 instrument with two outputs, to test the host: the first plays 0.5 while a note is held, the
// second 0.25 on the left and -0.125 on the right, and only when the host has turned it on
#include "public.sdk/source/main/pluginfactory.h"
#include "public.sdk/source/vst/vstsinglecomponenteffect.h"

#include <algorithm>
#include <pluginterfaces/vst/ivstevents.h>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

class TwoOutputs : public SingleComponentEffect {
public:
    static FUnknown* create(void*) { return static_cast<IAudioProcessor*>(new TwoOutputs); }

    tresult PLUGIN_API initialize(FUnknown* context) override {
        const tresult r = SingleComponentEffect::initialize(context);
        if (r != kResultOk) return r;
        addEventInput(STR16("Notes"), 1);
        addAudioOutput(STR16("Main"), SpeakerArr::kStereo);
        addAudioOutput(STR16("Ring"), SpeakerArr::kStereo, kAux, 0);
        return kResultOk;
    }
    // As the format says, outputs change while the plugin is stopped
    tresult PLUGIN_API activateBus(MediaType type, BusDirection way, int32 index, TBool state) override {
        if (m_active) return kResultFalse;
        if (type == kAudio && way == kOutput && index == 1) m_ring = state;
        return SingleComponentEffect::activateBus(type, way, index, state);
    }
    tresult PLUGIN_API setActive(TBool state) override {
        m_active = state;
        if (!state) m_held = 0;
        return SingleComponentEffect::setActive(state);
    }
    tresult PLUGIN_API process(ProcessData& data) override {
        if (data.inputEvents)
            for (int32 i = 0; i < data.inputEvents->getEventCount(); ++i) {
                Event e {};
                data.inputEvents->getEvent(i, e);
                m_held += e.type == Event::kNoteOnEvent ? 1 : e.type == Event::kNoteOffEvent ? -1 : 0;
            }
        const float levels[2][2] = { { 0.5f, 0.5f }, { 0.25f, -0.125f } };
        for (int32 b = 0; b < std::min<int32>(data.numOutputs, 2); ++b) {
            const bool on = m_held > 0 && (b == 0 || m_ring);
            for (int32 c = 0; c < std::min<int32>(data.outputs[b].numChannels, 2); ++c) std::fill_n(data.outputs[b].channelBuffers32[c], data.numSamples, on ? levels[b][c] : 0.f);
        }
        return kResultOk;
    }

private:
    bool m_active = false, m_ring = false;
    int m_held = 0;
};

} // namespace

BEGIN_FACTORY_DEF("Tests", "", "")
    DEF_CLASS2(INLINE_UID(0x2b8e6a10, 0x5d3f4c71, 0x9a0c51e7, 0x7f2d4e93), PClassInfo::kManyInstances, kVstAudioEffectClass, "Test Two Outputs",
               0, Vst::PlugType::kInstrument, "1.0", kVstVersionString, TwoOutputs::create)
END_FACTORY
