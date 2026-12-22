// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Minimal stand-in for the base class Airwindows' effects derive from. Written for
// Halfstar Studio: it only declares what those sources use.
#ifndef __audioeffect__
#define __audioeffect__

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// Where the dither of the left and of the right side starts. The plugins ask rand() for it when they
// are made: with numbers that are always the same, so is an export, whatever thread makes them
inline int halfstarDitherSeed() {
    static thread_local bool right = false;
    right = !right;
    return right ? 1804289383 : 846930886;
}
#define rand() halfstarDitherSeed()

using VstInt32 = int32_t;
using audioMasterCallback = void*;
enum VstPlugCategory { kPlugCategEffect = 1 };
enum { kVstMaxProgNameLen = 64, kVstMaxParamStrLen = 64, kVstMaxProductStrLen = 64, kVstMaxVendorStrLen = 64 };

inline void vst_strncpy(char* dst, const char* src, size_t max) { std::snprintf(dst, max, "%s", src); }

class AudioEffect {
public:
    virtual ~AudioEffect() = default;
};

class AudioEffectX : public AudioEffect {
public:
    AudioEffectX(audioMasterCallback, VstInt32, VstInt32) {}
    float getSampleRate() const { return m_sampleRate; }
    void setSampleRate(float sr) { m_sampleRate = sr; }

protected:
    void setNumInputs(int) {}
    void setNumOutputs(int) {}
    void setUniqueID(unsigned long) {}
    void canProcessReplacing() {}
    void canDoubleReplacing() {}
    void programsAreChunks(bool) {}
    void float2string(float v, char* text, size_t max) { std::snprintf(text, max, "%.3f", double(v)); }
    void dB2string(float v, char* text, size_t max) { std::snprintf(text, max, "%.1f", double(v)); }
    void int2string(int v, char* text, size_t max) { std::snprintf(text, max, "%d", v); }

private:
    float m_sampleRate = 44100.f;
};

#endif
