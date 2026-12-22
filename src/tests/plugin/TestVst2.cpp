// A shell of two VST2 plugins, to test the host: a gain, and an instrument that plays a square wave
#ifndef _WIN32
#define __cdecl
#endif
#include <vst.h>

#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace {

struct Plugin {
    vst_effect_t effect {};
    vst_host_callback_t host = nullptr;
    bool tone = false;
    float gain = 0.5f, colour = 0.25f, bend = 0.5f;
    float rate = 44100;
    int program = 0;
    int key = -1, starts = 0, stops = 0;
    double phase = 0;
    struct Event { int offset; unsigned char data[3]; };
    std::vector<Event> events;
    float chunk[2] = {};
    int opened = 0;
    void* window = nullptr;         // where it was asked to draw
    // A note of its own, told to the host
    void tell(vst_effect_t* e, int status, int note, int velocity, int offset) const {
        vst_event_midi_t event;
        std::memset(&event, 0, sizeof event);
        event.event.type = VST_EVENT_TYPE_MIDI;
        event.event.size = int32_t(sizeof event);
        event.event.offset = offset;
        event.midi.data[0] = char(status);
        event.midi.data[1] = char(note);
        event.midi.data[2] = char(velocity);
        struct { int32_t count; intptr_t reserved; void* list[2]; } all { 1, 0, { &event, nullptr } };
        host(e, 8, 0, 0, reinterpret_cast<const char*>(&all), 0);
    }
};
// An editor: a plain orange square with a smaller blue one, in the window of the host
constexpr int WIDTH = 520, HEIGHT = 300;
void draw(void* window) {
#ifdef _WIN32
    CreateWindowExA(0, "STATIC", "Test Tone", WS_CHILD | WS_VISIBLE, 0, 0, WIDTH, HEIGHT, static_cast<HWND>(window), nullptr, nullptr, nullptr);
#else
    static void* x11 = dlopen("libX11.so.6", RTLD_NOW);
    if (!x11) return;
    using Open = void* (*)(const char*);
    using Make = unsigned long (*)(void*, unsigned long, int, int, unsigned, unsigned, unsigned, unsigned long, unsigned long);
    using Do = int (*)(void*, unsigned long);
    static void* display = reinterpret_cast<Open>(dlsym(x11, "XOpenDisplay"))(nullptr);
    if (!display) return;
    const auto make = reinterpret_cast<Make>(dlsym(x11, "XCreateSimpleWindow"));
    const auto show = reinterpret_cast<Do>(dlsym(x11, "XMapWindow")), sync = reinterpret_cast<Do>(dlsym(x11, "XSync"));
    const unsigned long back = make(display, reinterpret_cast<unsigned long>(window), 0, 0, WIDTH, HEIGHT, 0, 0, 0xe08030);
    show(display, back);
    show(display, make(display, back, 40, 40, 200, 80, 0, 0, 0x3060c0));
    sync(display, 0);
#endif
}

Plugin& of(vst_effect_t* e) { return *static_cast<Plugin*>(e->effect_internal); }

void VST_FUNCTION_INTERFACE setParameter(vst_effect_t* e, uint32_t i, float v) {
    Plugin& p = of(e);
    (i == 0 ? p.gain : p.colour) = v;
    p.host(e, 0, int32_t(i), 0, nullptr, v);        // some plugins tell the host what it has just said
}
float VST_FUNCTION_INTERFACE getParameter(vst_effect_t* e, uint32_t i) { return i == 0 ? of(e).gain : of(e).colour; }

void VST_FUNCTION_INTERFACE process(vst_effect_t* e, const float* const* in, float** out, int32_t n) {
    Plugin& p = of(e);
    if (!p.tone) {
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) out[c][i] = in[c][i] * p.gain;
        return;
    }
    size_t next = 0;
    for (int i = 0; i < n; ++i) {
        for (; next < p.events.size() && p.events[next].offset <= i; ++next) {
            const auto& d = p.events[next].data;
            if ((d[0] & 0xf0) == 0x90 && d[2]) { p.key = d[1]; ++p.starts; p.phase = 0; }
            else if ((d[0] & 0xf0) == 0x80 || (d[0] & 0xf0) == 0x90) { ++p.stops; if (p.key == d[1]) p.key = -1; }
            else if ((d[0] & 0xf0) == 0xe0) p.bend = float(d[1] | d[2] << 7) / 16383.f;
        }
        const float s = p.key < 0 ? 0.f : (p.phase < 0.5 ? p.gain : -p.gain);
        if (p.key >= 0) { p.phase += 440 * std::pow(2.0, (p.key - 69) / 12.0) / p.rate; p.phase -= std::floor(p.phase); }
        out[0][i] = out[1][i] = s;
        out[2][i] = 0.25f;                  // other outputs are not a part of the sound
        out[3][i] = -0.125f;
    }
    p.events.clear();
    // Its arpeggiator: an octave above what is held, a note each sixteenth while the song plays
    const auto* t = reinterpret_cast<const double*>(p.host(e, 7, 0, 0, nullptr, 0));
    const bool runs = t && reinterpret_cast<const int*>(t + 8)[5] & 2;
    for (int i = 0; runs && p.key >= 0 && i < n; ++i) {
        const double perSample = t[4] / 60 / p.rate * 4, step = t[3] * 4 + i * perSample;
        const double part = step + 1e-6 - std::floor(step + 1e-6);
        if (part < perSample) p.tell(e, 0x90, p.key + 12, 100, i);
        else if (part >= 0.5 && part < 0.5 + perSample) p.tell(e, 0x80, p.key + 12, 0, i);
    }
}

intptr_t VST_FUNCTION_INTERFACE control(vst_effect_t* e, int32_t opcode, int32_t index, intptr_t value, void* ptr, float opt) {
    Plugin& p = of(e);
    const auto say = [&](const char* t) { std::strcpy(static_cast<char*>(ptr), t); return intptr_t(1); };
    switch (opcode) {
    case VST_EFFECT_OPCODE_DESTROY: delete &p; return 1;
    case VST_EFFECT_OPCODE_SET_SAMPLE_RATE: p.rate = opt; return 1;
    case VST_EFFECT_OPCODE_CATEGORY: return p.tone ? VST_EFFECT_CATEGORY_INSTRUMENT : VST_EFFECT_CATEGORY_EFFECT;
    case VST_EFFECT_OPCODE_EFFECT_NAME: return say(p.tone ? "Test Tone" : "Test Gain");
    case VST_EFFECT_OPCODE_VENDOR_NAME: return say("Halfstar Network");
    case VST_EFFECT_OPCODE_PARAM_NAME: return say(index == 0 ? "Gain" : "Colour");
    case VST_EFFECT_OPCODE_PARAM_LABEL: return say(index == 0 ? "%" : "");
    case VST_EFFECT_OPCODE_PARAM_VALUE_TO_STRING: return say(index == 0 ? "half" : "blue");
    case VST_EFFECT_OPCODE_SET_PROGRAM: p.program = int(value); p.gain = 0.25f * float(value + 1); return 1;
    case VST_EFFECT_OPCODE_GET_PROGRAM: return p.program;
    case 0x1d: return index == 2 ? 0 : say(index == 0 ? "Soft" : "Loud");       // the last one has no name
    case VST_EFFECT_OPCODE_GET_CHUNK_DATA: p.chunk[0] = p.gain; p.chunk[1] = p.colour; *static_cast<void**>(ptr) = p.chunk; return sizeof p.chunk;
    case VST_EFFECT_OPCODE_SET_CHUNK_DATA: if (value != intptr_t(sizeof p.chunk)) return 0; std::memcpy(p.chunk, ptr, sizeof p.chunk); /* as some do, it forgets one: the gain */ p.colour = p.chunk[1]; return 1;
    case VST_EFFECT_OPCODE_OUTPUT_GET_PROPERTIES: if (index != 2) return 0; std::strcpy(static_cast<vst_stream_properties_t*>(ptr)->name, "Ring"); return 1;
    case VST_EFFECT_OPCODE_EVENT: {
        // The number of events, a word, then their places
        const int n = *static_cast<int32_t*>(ptr);
        auto** list = reinterpret_cast<vst_event_midi_t**>(static_cast<char*>(ptr) + 2 * sizeof(intptr_t));
        for (int i = 0; i < n; ++i) p.events.push_back({ list[i]->midi._pad_00[2], { static_cast<unsigned char>(list[i]->midi.data[0]), static_cast<unsigned char>(list[i]->midi.data[1]), static_cast<unsigned char>(list[i]->midi.data[2]) } });
        return 1;
    }
    case VST_EFFECT_OPCODE_EDITOR_GET_RECT: {
        static vst_rect_t size;
        size = {};
        size.right = WIDTH;
        size.bottom = HEIGHT;
        *static_cast<vst_rect_t**>(ptr) = &size;
        return 1;
    }
    case VST_EFFECT_OPCODE_EDITOR_OPEN: ++p.opened; p.window = ptr; draw(ptr); return 1;
    case VST_EFFECT_OPCODE_EDITOR_CLOSE: p.window = nullptr; return 1;
    case VST_EFFECT_OPCODE_CUSTOM:      // the questions of the test
        if (index == 1) return p.starts;
        if (index == 2) return p.stops;
        if (index == 3) { const auto* t = reinterpret_cast<const double*>(p.host(e, 7, 0, 0, nullptr, 0)); return t ? intptr_t(std::lround(t[4] * 100)) : 0; }      // tempo
        if (index == 4) { p.gain = opt; p.host(e, 0, 0, 0, nullptr, opt); return 1; }        // a knob of its window
        if (index == 5) return intptr_t(std::lround(p.bend * 1000));
        return 0;
    default: return 0;
    }
}

intptr_t VST_FUNCTION_INTERFACE shell(vst_effect_t* e, int32_t opcode, int32_t, intptr_t, void* ptr, float) {
    static int next = 0;
    if (opcode == VST_EFFECT_OPCODE_CATEGORY) return VST_EFFECT_CATEGORY_CONTAINER;
    if (opcode == VST_EFFECT_OPCODE_DESTROY) { delete &of(e); return 1; }
    if (opcode == VST_EFFECT_OPCODE_CONTAINER_NEXT_EFFECT_ID) {
        next = next == 2 ? 0 : next + 1;
        if (next) std::strcpy(static_cast<char*>(ptr), next == 1 ? "Test Gain" : "Test Tone");
        return next;
    }
    return 0;
}

} // namespace

#ifdef _WIN32
extern "C" __declspec(dllexport)
#else
extern "C" __attribute__((visibility("default")))
#endif
vst_effect_t* VST_FUNCTION_INTERFACE VSTPluginMain(vst_host_callback_t host) {
    // Plugins as there are: one that waits for ever, one that crashes
    if (const char* mood = std::getenv("HALFSTAR_TEST_MOOD")) {
        if (std::strcmp(mood, "wait") == 0) for (;;) std::this_thread::sleep_for(std::chrono::seconds(1));
        if (std::strcmp(mood, "crash") == 0) std::abort();
    }
    const intptr_t wanted = host(nullptr, VST_HOST_OPCODE_CURRENT_EFFECT_ID, 0, 0, nullptr, 0);
    auto* p = new Plugin;
    p->host = host;
    p->tone = wanted == 2;
    vst_effect_t& e = p->effect;
    e.magic_number = int32_t(VST_MAGICNUMBER);
    e.effect_internal = p;
    e.control = wanted ? &control : &shell;
    e.process_float = &process;
    e.set_parameter = &setParameter;
    e.get_parameter = &getParameter;
    e.num_params = wanted ? 2 : 0;
    e.num_programs = wanted == 1 ? 3 : 1;
    e.num_inputs = p->tone ? 0 : 2;
    e.num_outputs = p->tone ? 4 : 2;
    e.flags = VST_EFFECT_FLAG_SUPPORTS_FLOAT | (p->tone ? VST_EFFECT_FLAG_EDITOR | VST_EFFECT_FLAG_INSTRUMENT | VST_EFFECT_FLAG_CHUNKS : 0);
    e.delay = p->tone ? 0 : 32;
    e.unique_id = int32_t(1000 + wanted);
    return &e;
}
