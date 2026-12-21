#pragma once
// Native plugins the core does not know by name. Each one is discovered through its
// *.hsplugin descriptor and describes its own parameters: the module exports
// halfstarPluginDescription() (added by the Plugin Kit), which returns them as JSON.
#include "Params.h"

namespace halfstar::native {

int typeFor(const QString& feature);            // type value of a feature (NATIVE_TYPE_BASE and up)
QString feature(int type);                      // "instrument:Keys"
QString name(int type);                         // "Keys"
const std::vector<ParamInfo>& params(int type); // empty when the plugin is missing or disabled
QStringList features(const QString& prefix);    // of the enabled plugins ("instrument:", "effect:")

} // namespace halfstar::native
