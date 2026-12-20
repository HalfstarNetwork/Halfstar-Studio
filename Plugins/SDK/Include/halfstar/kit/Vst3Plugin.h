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

struct PluginDefinition {
    std::string name;            // "Halfstar Reverb"
    std::string subCategories;   // VST3 categories, e.g. "Fx|Reverb" or "Instrument|Synth"
    unsigned uid[4] = {};        // unique class ID — never change it once released
    bool instrument = false;
    bool sidechain = false;      // adds an auxiliary "Sidechain" stereo input
    std::string meterName;       // e.g. "Gain reduction" (empty = no meter)
    std::function<const ParamTable&()> params;
    std::function<std::unique_ptr<Processor>()> create;
};

// Implemented by each plugin module (see HALFSTAR_PLUGIN_MODULE)
std::vector<PluginDefinition> moduleDefinitions();

} // namespace halfstar::kit

#define HALFSTAR_PLUGIN_MODULE(...) \
    std::vector<halfstar::kit::PluginDefinition> halfstar::kit::moduleDefinitions() { return __VA_ARGS__; }
