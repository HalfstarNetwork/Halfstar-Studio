#pragma once
// The tunings that come with the plugin
#include "core/Tuning.h"

#include <vector>

namespace halfstar::scales {

struct Known {
    QString family;             // "Maqams"
    QString hint;               // where it is heard, what it changes
    Tuning tuning;
};
const std::vector<Known>& known();      // the first one is that of a piano

} // namespace halfstar::scales
