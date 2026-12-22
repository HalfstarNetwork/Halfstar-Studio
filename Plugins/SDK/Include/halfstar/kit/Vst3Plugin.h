#pragma once
// Halfstar Plugin Kit — turns a Processor and a ParamTable into a VST3 plugin.
//
// Each plugin module defines HALFSTAR_PLUGIN_MODULE with one or more
// PluginDefinitions (a module with several is a "plugin library"):
//
//   HALFSTAR_PLUGIN_MODULE({ myReverbDefinition() })
//
// Conventions shared with Halfstar Studio:
//   - parameter IDs are the indices of the ParamTable;
//   - notes received on MIDI channel 2 glide (808 slides);
//   - the meter, if any, is the read-only parameter kMeterParamId.
#include "ParamSpec.h"
#include "Processor.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace halfstar::kit {

constexpr unsigned kMeterParamId = 9000;
constexpr unsigned kBendParamId = 9001;     // instruments: pitch bend, not saved with the settings
constexpr float kBendRange = 12.f;          // semitones, each way

struct PluginDefinition {
    std::string name;            // "Halfstar Reverb"
    std::string subCategories;   // VST3 categories, e.g. "Fx|Reverb" or "Instrument|Synth"
    unsigned uid[4] = {};        // unique class ID — never change it once released
    bool instrument = false;
    bool sidechain = false;      // adds an auxiliary "Sidechain" stereo input
    std::string meterName;       // e.g. "Gain reduction" (empty = no meter)
    std::function<const ParamTable&()> params;
    std::function<std::unique_ptr<Processor>()> create;
    // Optional: draws one cycle of a wave of the plugin (-1..1, n points) with these parameters, for
    // the editor of Halfstar Studio, or how the sound of an effect dies. Called on the main thread. False: there is no such wave
    std::function<bool(int which, const float* params, const Sound& sound, float* out, int n)> picture = {};
};

// Implemented by each plugin module (see HALFSTAR_PLUGIN_MODULE)
std::vector<PluginDefinition> moduleDefinitions();

} // namespace halfstar::kit

#define HALFSTAR_PLUGIN_MODULE(...) \
    std::vector<halfstar::kit::PluginDefinition> halfstar::kit::moduleDefinitions() { return __VA_ARGS__; }
