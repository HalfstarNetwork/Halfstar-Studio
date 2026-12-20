#pragma once
// Crash reporting: on Windows, an unhandled exception writes a readable call
// stack and a minidump to <Music>/Halfstar Studio/Crash Reports, then tells the
// user where to find them. No-op on other platforms.
#include <QString>

namespace halfstar::CrashHandler {
void install(const QString& reportDir);
}
