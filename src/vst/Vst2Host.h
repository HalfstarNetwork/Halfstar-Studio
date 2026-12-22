#pragma once
// Plugins in the older format, VST 2: .dll on Windows, .so on Linux. They are used through
// PluginHost, like the VST3 ones.
#include "PluginHost.h"

namespace halfstar::vst2 {

QStringList searchPaths();
// Files of this format are told by their name; a plugin of a shell (Waves...) has its number after it:
// "C:/Plugins/Shell.dll#1234"
bool isPlugin(const QString& path);
// Each file is only opened once: what was found is remembered. One that made the application stop is
// left out from then on
QList<PluginDescription> scan();
std::unique_ptr<PluginInstance> load(const QString& path, float sampleRate, int maxBlock, QString* error);

// What is in a file, asked to the plugin itself
QList<PluginDescription> describe(const QString& file, QString* error);

} // namespace halfstar::vst2
