// Halfstar Plugin Kit — generic VST3 wrapper around a kit::Processor.
#include "halfstar/kit/Vst3Plugin.h"
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/SoundReceiver.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "public.sdk/source/main/pluginfactory.h"
#include "public.sdk/source/vst/utility/stringconvert.h"
#include "public.sdk/source/vst/vstsinglecomponenteffect.h"

#include <cstdlib>
#include <cstring>
#include <locale>
#include <sstream>
#include <string>

#ifndef HALFSTAR_PLUGIN_VERSION
#define HALFSTAR_PLUGIN_VERSION "2026.0.3"
#endif

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace halfstar::kit {

DEF_CLASS_IID(ISoundReceiver)

namespace {

constexpr int32 kStateMagic = 0x48534B54; // "HSKT"
constexpr float kMeterRangeDb = 48.f;

// A VST3 parameter whose text and plain value come from a ParamSpec
class KitParameter : public Parameter {
public:
    KitParameter(const ParamSpec& spec, ParamID id)
        : Parameter(reinterpret_cast<const TChar*>(VST3::StringConvert::convert(spec.name).c_str()), id,
                    reinterpret_cast<const TChar*>(VST3::StringConvert::convert(spec.unit == "%" ? std::string() : spec.unit).c_str()),
                    spec.toNorm(spec.def), spec.steps(), ParameterInfo::kCanAutomate | (spec.kind == Kind::Choice ? ParameterInfo::kIsList : 0)),
          m_spec(spec) {}

    void toString(ParamValue norm, String128 out) const override {
        VST3::StringConvert::convert(m_spec.format(m_spec.toValue(float(norm))), out);
    }
    bool fromString(const TChar* text, ParamValue& norm) const override {
        const std::string s = VST3::StringConvert::convert(text);
        for (size_t i = 0; i < m_spec.choices.size(); ++i)
            if (m_spec.choices[i] == s) { norm = m_spec.toNorm(float(i)); return true; }
        char* end = nullptr;
        double v = std::strtod(s.c_str(), &end);
        if (end == s.c_str()) return false;
        if (m_spec.unit == "%") v /= 100.0;
        norm = m_spec.toNorm(float(v));
        return true;
    }
    ParamValue toPlain(ParamValue norm) const override { return m_spec.toValue(float(norm)); }
    ParamValue toNormalized(ParamValue plain) const override { return m_spec.toNorm(float(plain)); }

private:
    const ParamSpec& m_spec;
};

class KitEffect : public SingleComponentEffect, public ISoundReceiver {
public:
    explicit KitEffect(const PluginDefinition& def)
        : m_def(def), m_table(def.params()), m_proc(def.create()) {
        m_values.reserve(m_table.size());
        for (auto& p : m_table) m_values.push_back(p.def);
        m_events.reserve(1024);
        for (int k = 0; k < 128; ++k) m_tagForKey[k] = k;
    }

    tresult PLUGIN_API initialize(FUnknown* context) override {
        const tresult r = SingleComponentEffect::initialize(context);
        if (r != kResultOk) return r;
        if (!m_def.instrument) addAudioInput(STR16("Stereo In"), SpeakerArr::kStereo);
        addAudioOutput(STR16("Stereo Out"), SpeakerArr::kStereo);
        if (m_def.sidechain) addAudioInput(STR16("Sidechain"), SpeakerArr::kStereo, kAux, 0);
        if (m_def.instrument) addEventInput(STR16("Notes"), 16);
        for (size_t i = 0; i < m_table.size(); ++i) parameters.addParameter(new KitParameter(m_table[i], ParamID(i)));
        if (m_def.instrument)
            parameters.addParameter(new RangeParameter(STR16("Pitch bend"), kBendParamId, STR16("st"), -kBendRange, kBendRange, 0, 0, ParameterInfo::kCanAutomate));
        if (!m_def.meterName.empty()) {
            auto* meter = new Parameter(reinterpret_cast<const TChar*>(VST3::StringConvert::convert(m_def.meterName).c_str()),
                                        kMeterParamId, STR16("dB"), 0, 0, ParameterInfo::kIsReadOnly);
            parameters.addParameter(meter);
        }
        return kResultOk;
    }

    tresult PLUGIN_API canProcessSampleSize(int32 size) override { return size == kSample32 ? kResultTrue : kResultFalse; }

    tresult PLUGIN_API setBusArrangements(SpeakerArrangement* inputs, int32 numIns, SpeakerArrangement* outputs,
                                          int32 numOuts) override {
        // Stereo only (mono inputs are accepted and duplicated)
        for (int32 i = 0; i < numOuts; ++i) if (outputs[i] != SpeakerArr::kStereo) return kResultFalse;
        for (int32 i = 0; i < numIns; ++i)
            if (inputs[i] != SpeakerArr::kStereo && inputs[i] != SpeakerArr::kMono) return kResultFalse;
        return SingleComponentEffect::setBusArrangements(inputs, numIns, outputs, numOuts);
    }

    tresult PLUGIN_API setupProcessing(ProcessSetup& setup) override {
        const tresult r = SingleComponentEffect::setupProcessing(setup);
        m_proc->prepare(float(setup.sampleRate));
        m_ctx.sampleRate = float(setup.sampleRate);
        m_silence.assign(size_t(std::max(1, setup.maxSamplesPerBlock)), 0.f);
        return r;
    }

    uint32 PLUGIN_API getLatencySamples() override { return uint32(std::max(0, m_proc->latency())); }

    tresult PLUGIN_API setActive(TBool state) override {
        if (state) m_proc->reset();
        return SingleComponentEffect::setActive(state);
    }

    tresult PLUGIN_API process(ProcessData& data) override {
        readParameters(data.inputParameterChanges);
        readEvents(data.inputEvents);
        if (data.numSamples <= 0 || data.numOutputs == 0 || data.outputs[0].numChannels == 0) return kResultOk;
        if (data.symbolicSampleSize != kSample32) return kResultFalse;

        const int n = data.numSamples;
        float* L = data.outputs[0].channelBuffers32[0];
        float* R = data.outputs[0].numChannels > 1 ? data.outputs[0].channelBuffers32[1] : nullptr;
        std::vector<float>& scratch = m_silence;
        if (!R) { if (int(scratch.size()) < n) scratch.resize(size_t(n)); R = scratch.data(); }

        if (!m_def.instrument && data.numInputs > 0 && data.inputs[0].numChannels > 0) {
            const float* iL = data.inputs[0].channelBuffers32[0];
            const float* iR = data.inputs[0].numChannels > 1 ? data.inputs[0].channelBuffers32[1] : iL;
            if (iL != L) std::memmove(L, iL, size_t(n) * sizeof(float));
            if (iR != R) std::memmove(R, iR, size_t(n) * sizeof(float));
        } else {
            std::fill_n(L, n, 0.f);
            std::fill_n(R, n, 0.f);
        }

        m_ctx.sideL = m_ctx.sideR = nullptr;
        if (m_def.sidechain && data.numInputs > 1 && data.inputs[1].numChannels > 0 && audioInputs.size() > 1 &&
            audioInputs.at(1)->isActive()) {
            m_ctx.sideL = data.inputs[1].channelBuffers32[0];
            m_ctx.sideR = data.inputs[1].numChannels > 1 ? data.inputs[1].channelBuffers32[1] : m_ctx.sideL;
        }
        if (auto* pc = data.processContext) {
            if (pc->state & Vst::ProcessContext::kTempoValid) m_ctx.bpm = pc->tempo;
            if (pc->state & Vst::ProcessContext::kProjectTimeMusicValid) m_ctx.ppqPosition = pc->projectTimeMusic;
            m_ctx.playing = (pc->state & Vst::ProcessContext::kPlaying) != 0;
        }

        m_ctx.offline = data.processMode == kOffline;
        [[maybe_unused]] const dsp::NoDenormals noDenormals;
        m_proc->process(L, R, n, m_values.data(), m_ctx, m_events.data(), int(m_events.size()));
        m_events.clear();
        data.outputs[0].silenceFlags = 0;

        if (!m_def.meterName.empty() && data.outputParameterChanges) {
            int32 index = 0;
            if (auto* q = data.outputParameterChanges->addParameterData(kMeterParamId, index)) {
                int32 point = 0;
                q->addPoint(0, std::clamp(m_proc->meter() / kMeterRangeDb, 0.f, 1.f), point);
            }
        }
        return kResultOk;
    }

    tresult PLUGIN_API setSound(const float* left, const float* right, int32 samples, float sampleRate) override {
        m_proc->setSound(left && right && samples > 0 ? Sound { left, right, samples, sampleRate } : Sound {});
        return kResultOk;
    }
    tresult PLUGIN_API queryInterface(const TUID id, void** obj) override {
        QUERY_INTERFACE(id, obj, ISoundReceiver::iid, ISoundReceiver)
        return SingleComponentEffect::queryInterface(id, obj);
    }
    uint32 PLUGIN_API addRef() override { return SingleComponentEffect::addRef(); }
    uint32 PLUGIN_API release() override { return SingleComponentEffect::release(); }

    tresult PLUGIN_API setState(IBStream* state) override {
        IBStreamer s(state, kLittleEndian);
        int32 magic = 0, version = 0, count = 0;
        if (!s.readInt32(magic) || magic != kStateMagic || !s.readInt32(version) || !s.readInt32(count)) return kResultFalse;
        for (int32 i = 0; i < count; ++i) {
            float v = 0;
            if (!s.readFloat(v)) break;
            if (i < int32(m_values.size())) {
                m_values[size_t(i)] = v;
                setParamNormalized(ParamID(i), m_table[size_t(i)].toNorm(v));
            }
        }
        return kResultOk;
    }

    tresult PLUGIN_API getState(IBStream* state) override {
        IBStreamer s(state, kLittleEndian);
        s.writeInt32(kStateMagic);
        s.writeInt32(1);
        s.writeInt32(int32(m_values.size()));
        for (float v : m_values) s.writeFloat(v);
        return kResultOk;
    }

private:
    void readParameters(IParameterChanges* changes) {
        if (!changes) return;
        const int32 count = changes->getParameterCount();
        for (int32 i = 0; i < count; ++i) {
            IParamValueQueue* q = changes->getParameterData(i);
            if (!q) continue;
            const ParamID id = q->getParameterId();
            const int32 points = q->getPointCount();
            if ((id >= m_values.size() && id != kBendParamId) || points <= 0) continue;
            int32 offset = 0;
            ParamValue value = 0;
            if (id == kBendParamId) {
                if (q->getPoint(points - 1, offset, value) == kResultOk) m_ctx.bend = float(value * 2 - 1) * kBendRange;
                continue;
            }
            if (q->getPoint(points - 1, offset, value) == kResultOk)
                m_values[id] = m_table[id].toValue(float(value));
        }
    }

    void readEvents(IEventList* list) {
        if (!list) return;
        const int32 count = list->getEventCount();
        for (int32 i = 0; i < count; ++i) {
            Event e {};
            if (list->getEvent(i, e) != kResultOk) continue;
            NoteEvent n;
            n.offset = e.sampleOffset;
            if (e.type == Event::kNoteOnEvent && e.noteOn.velocity <= 0.f) {
                // Note-on with velocity 0 is a note-off
                e.type = Event::kNoteOffEvent;
                const auto pitch = e.noteOn.pitch;
                const auto id = e.noteOn.noteId;
                e.noteOff.pitch = pitch;
                e.noteOff.noteId = id;
            }
            if (e.type == Event::kNoteOnEvent) {
                n.on = true;
                n.key = e.noteOn.pitch;
                n.velocity = e.noteOn.velocity;
                n.slide = e.noteOn.channel == 1;
                n.tune = e.noteOn.tuning / 100.f;
                n.voiceTag = e.noteOn.noteId != -1 ? e.noteOn.noteId : e.noteOn.pitch;
                if (n.key >= 0 && n.key < 128) m_tagForKey[n.key] = n.voiceTag;
            } else if (e.type == Event::kNoteOffEvent) {
                n.on = false;
                n.key = e.noteOff.pitch;
                // Hosts without note IDs: release the last note started on this key
                n.voiceTag = e.noteOff.noteId != -1 ? e.noteOff.noteId
                                                    : (n.key >= 0 && n.key < 128 ? m_tagForKey[n.key] : n.key);
            } else if (e.type == Event::kNoteExpressionValueEvent && e.noteExpressionValue.typeId == kPanTypeID) {
                // The place of a note, given just after it
                for (NoteEvent& o : m_events) if (o.on && o.voiceTag == e.noteExpressionValue.noteId) o.pan = float(e.noteExpressionValue.value * 2 - 1);
                continue;
            } else {
                continue;
            }
            if (m_events.size() < m_events.capacity()) m_events.push_back(n);
        }
        std::stable_sort(m_events.begin(), m_events.end(),
                         [](const NoteEvent& a, const NoteEvent& b) { return a.offset < b.offset; });
    }

    const PluginDefinition& m_def;
    const ParamTable& m_table;
    std::unique_ptr<Processor> m_proc;
    std::vector<float> m_values;
    std::vector<NoteEvent> m_events;
    std::vector<float> m_silence;
    int m_tagForKey[128] = {};
    ProcessContext m_ctx;
};

FUnknown* createKitEffect(void* context) {
    return static_cast<IAudioProcessor*>(new KitEffect(*static_cast<const PluginDefinition*>(context)));
}

} // namespace

} // namespace halfstar::kit

// ---------------------------------------------------------------------------
// Self-description: Halfstar Studio reads the parameter table from here, so a
// plugin works in it (knobs, presets, automation) without any change to the app
// ---------------------------------------------------------------------------
static std::string jsonText(const std::string& s) {
    std::string out = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + "\"";
}

static std::string jsonNumber(float v) {
    // independent of the C locale (a host may use a decimal comma)
    std::ostringstream s;
    s.imbue(std::locale::classic());
    s.precision(9);
    s << v;
    return s.str();
}

extern "C" SMTG_EXPORT_SYMBOL const char* halfstarPluginDescription() {
    static const std::string json = [] {
        const auto defs = halfstar::kit::moduleDefinitions();
        std::string o = "{\"name\":" + jsonText(defs.empty() ? std::string() : defs.front().name) + ",\"params\":[";
        if (!defs.empty()) {
            bool first = true;
            for (const auto& p : defs.front().params()) {
                o += first ? "{" : ",{";
                first = false;
                o += "\"name\":" + jsonText(p.name) + ",\"min\":" + jsonNumber(p.min) + ",\"max\":" + jsonNumber(p.max) +
                     ",\"default\":" + jsonNumber(p.def) + ",\"kind\":" + std::to_string(int(p.kind)) +
                     ",\"unit\":" + jsonText(p.unit) + ",\"group\":" + jsonText(p.group) + ",\"choices\":[";
                for (size_t i = 0; i < p.choices.size(); ++i) o += (i ? "," : "") + jsonText(p.choices[i]);
                o += "]}";
            }
        }
        return o + "]}";
    }();
    return json.c_str();
}

extern "C" SMTG_EXPORT_SYMBOL int halfstarPluginPicture(int which, const float* params, const float* left, const float* right, int samples, float sampleRate, float* out, int n) {
    static const auto defs = halfstar::kit::moduleDefinitions();
    return !defs.empty() && defs.front().picture && defs.front().picture(which, params, { left, right, samples, sampleRate }, out, n);
}

// ---------------------------------------------------------------------------
// Module factory
// ---------------------------------------------------------------------------
SMTG_EXPORT_SYMBOL IPluginFactory* PLUGIN_API GetPluginFactory() {
    if (!gPluginFactory) {
        static PFactoryInfo info("Halfstar Network", "https://halfstar-app.com", "", PFactoryInfo::kUnicode);
        gPluginFactory = new CPluginFactory(info);
        static const std::vector<halfstar::kit::PluginDefinition> defs = halfstar::kit::moduleDefinitions();
        for (const auto& d : defs) {
            TUID tuid;
            FUID(d.uid[0], d.uid[1], d.uid[2], d.uid[3]).toTUID(tuid);
            PClassInfo2 ci(tuid, PClassInfo::kManyInstances, kVstAudioEffectClass, d.name.c_str(), 0,
                           d.subCategories.c_str(), "Halfstar Network", HALFSTAR_PLUGIN_VERSION, kVstVersionString);
            gPluginFactory->registerClass(&ci, &halfstar::kit::createKitEffect, const_cast<halfstar::kit::PluginDefinition*>(&d));
        }
    } else {
        gPluginFactory->addRef();
    }
    return gPluginFactory;
}
