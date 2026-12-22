#pragma once
// Between Halfstar Studio and the Plugin Kit only: how a plugin whose descriptor has a "File" gets
// its sound (Processor::setSound). Other hosts do not know this interface, and lose nothing else.
#include "pluginterfaces/base/funknown.h"

namespace halfstar::kit {

class ISoundReceiver : public Steinberg::FUnknown {
public:
    // Two sides of the same length; samples 0: none. On any thread but the audio one
    virtual Steinberg::tresult PLUGIN_API setSound(const float* left, const float* right, Steinberg::int32 samples, float sampleRate) = 0;
    static const Steinberg::FUID iid;
};
DECLARE_CLASS_IID(ISoundReceiver, 0x7384A3C1, 0x9D1E4F6B, 0xA2C05E17, 0x4B8F6D29)

} // namespace halfstar::kit
