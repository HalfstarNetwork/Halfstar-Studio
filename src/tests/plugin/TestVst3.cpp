// A VST3 instrument with two outputs, to test the host: the first plays 0.5 while a note is held, the
// second 0.25 on the left and -0.125 on the right, and only when the host has turned it on
#include "public.sdk/source/main/pluginfactory.h"
#include "public.sdk/source/vst/vstsinglecomponenteffect.h"

#include <algorithm>
#include <pluginterfaces/vst/ivstevents.h>
#include "public.sdk/source/common/pluginview.h"
#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"
#include <cstdlib>
#include <cstring>
#ifdef _WIN32
#include <windows.h>
#elif !defined(__APPLE__)
#include <dlfcn.h>
#endif

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

// An editor of 400 by 250. Zoom 0: it can be any size with these proportions, up to 1600 wide.
// Zoom 1: it only knows how to draw everything larger, in steps of a quarter
class View : public CPluginView, public IPlugViewContentScaleSupport {
public:
    explicit View(bool zoom) : m_zoom(zoom) { rect = ViewRect(0, 0, 400, 250); }
    tresult PLUGIN_API isPlatformTypeSupported(FIDString) override { return kResultTrue; }
    tresult PLUGIN_API attached(void* parent, FIDString type) override { m_window = parent; draw(); return CPluginView::attached(parent, type); }
    tresult PLUGIN_API onSize(ViewRect* r) override { const tresult done = CPluginView::onSize(r); draw(); return done; }
    tresult PLUGIN_API canResize() override { return m_zoom ? kResultFalse : kResultTrue; }
    tresult PLUGIN_API checkSizeConstraint(ViewRect* r) override {
        const int32 w = std::clamp<int32>(r->getWidth(), 200, 1600);
        r->right = r->left + w;
        r->bottom = r->top + w * 5 / 8;
        return kResultTrue;
    }
    tresult PLUGIN_API setContentScaleFactor(ScaleFactor factor) override {
        if (!m_zoom) return kResultFalse;
        const float k = std::max(0.5f, float(int(factor * 4)) / 4);
        ViewRect r(0, 0, int32(400 * k), int32(250 * k));
        rect = r;
        if (plugFrame) plugFrame->resizeView(this, &r);
        return kResultTrue;
    }
    DELEGATE_REFCOUNT(CPluginView)
    tresult PLUGIN_API queryInterface(const TUID iid, void** obj) override {
        QUERY_INTERFACE(iid, obj, IPlugViewContentScaleSupport::iid, IPlugViewContentScaleSupport)
        return CPluginView::queryInterface(iid, obj);
    }

private:
    // Green, with a circle that would show if it was stretched
    void draw() {
#if !defined(_WIN32) && !defined(__APPLE__)
        if (!m_window || !std::getenv("DISPLAY")) return;
        static void* x11 = dlopen("libX11.so.6", RTLD_NOW);
        if (!x11) return;
        static void* display = reinterpret_cast<void* (*)(const char*)>(dlsym(x11, "XOpenDisplay"))(nullptr);
        if (!display) return;
        const auto call = [](const char* name) { return dlsym(x11, name); };
        const auto window = reinterpret_cast<unsigned long>(m_window);
        const unsigned w = unsigned(rect.getWidth()), h = unsigned(rect.getHeight());
        if (!m_picture) {
            m_picture = reinterpret_cast<unsigned long (*)(void*, unsigned long, int, int, unsigned, unsigned, unsigned, unsigned long, unsigned long)>(call("XCreateSimpleWindow"))(display, window, 0, 0, w, h, 0, 0, 0x2f8f5b);
            reinterpret_cast<int (*)(void*, unsigned long)>(call("XMapWindow"))(display, m_picture);
        }
        reinterpret_cast<int (*)(void*, unsigned long, unsigned, unsigned)>(call("XResizeWindow"))(display, m_picture, w, h);
        reinterpret_cast<int (*)(void*, int)>(call("XSync"))(display, 0);
        auto* gc = reinterpret_cast<void* (*)(void*, unsigned long, unsigned long, void*)>(call("XCreateGC"))(display, m_picture, 0, nullptr);
        reinterpret_cast<int (*)(void*, unsigned long)>(call("XClearWindow"))(display, m_picture);
        reinterpret_cast<int (*)(void*, void*, unsigned long)>(call("XSetForeground"))(display, gc, 0xf0f0f0);
        reinterpret_cast<int (*)(void*, unsigned long, void*, int, int, unsigned, unsigned, int, int)>(call("XFillArc"))(display, m_picture, gc, int(w / 2 - h / 4), int(h / 4), h / 2, h / 2, 0, 360 * 64);
        reinterpret_cast<int (*)(void*, void*)>(call("XFreeGC"))(display, gc);
        reinterpret_cast<int (*)(void*, int)>(call("XSync"))(display, 0);
#endif
    }
    bool m_zoom;
    void* m_window = nullptr;
    unsigned long m_picture = 0;
};

class TwoOutputs : public SingleComponentEffect {
public:
    static FUnknown* create(void*) { return static_cast<IAudioProcessor*>(new TwoOutputs); }

    tresult PLUGIN_API initialize(FUnknown* context) override {
        const tresult r = SingleComponentEffect::initialize(context);
        if (r != kResultOk) return r;
        addEventInput(STR16("Notes"), 1);
        addEventOutput(STR16("Played"), 1);
        addAudioOutput(STR16("Main"), SpeakerArr::kStereo);
        addAudioOutput(STR16("Ring"), SpeakerArr::kStereo, kAux, 0);
        return kResultOk;
    }
    IPlugView* PLUGIN_API createView(FIDString name) override {
        const char* zoom = std::getenv("HALFSTAR_TEST_ZOOM");
        return std::strcmp(name, ViewType::kEditor) == 0 ? new View(zoom && *zoom == '1') : nullptr;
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
                // It gives each note back, a fifth above
                if (e.type == Event::kNoteOnEvent) e.noteOn.pitch += 7;
                if (e.type == Event::kNoteOffEvent) e.noteOff.pitch += 7;
                if (data.outputEvents) data.outputEvents->addEvent(e);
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
