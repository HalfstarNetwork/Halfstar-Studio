#pragma once
// Halfstar Plugin Kit — parameter descriptions.
//
// A plugin describes its parameters once with a table of ParamSpec. The same
// table drives the VST3 parameters exposed to any host, and the knobs that
// Halfstar Studio draws for the plugin. Plain values are what the DSP reads;
// normalized values (0..1) are what VST3 hosts automate.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace halfstar::kit {

enum class Kind { Linear, Log, Int, Bool, Choice };

struct ParamSpec {
    std::string name;
    float min = 0.f, max = 1.f, def = 0.f;
    Kind kind = Kind::Linear;
    std::string unit;                 // "dB", "s", "Hz", "%", "st", "ms"... "track": the sidechain source, shown as a list of tracks
    std::string group;                // visual grouping in editors
    std::vector<std::string> choices; // Kind::Choice

    int steps() const {
        switch (kind) {
        case Kind::Bool: return 1;
        case Kind::Int: return int(std::round(max - min));
        case Kind::Choice: return std::max(1, int(choices.size()) - 1);
        default: return 0;
        }
    }
    float toValue(float norm) const {
        norm = std::clamp(norm, 0.f, 1.f);
        switch (kind) {
        case Kind::Log: return min * std::pow(max / min, norm);
        case Kind::Int: return std::round(min + norm * (max - min));
        case Kind::Bool: return norm >= 0.5f ? 1.f : 0.f;
        case Kind::Choice: return std::round(norm * float(std::max<size_t>(1, choices.size() - 1)));
        default: return min + norm * (max - min);
        }
    }
    float toNorm(float v) const {
        switch (kind) {
        case Kind::Log: return std::clamp(std::log(std::max(v, min) / min) / std::log(max / min), 0.f, 1.f);
        case Kind::Bool: return v >= 0.5f ? 1.f : 0.f;
        case Kind::Choice: return choices.size() > 1 ? std::clamp(v / float(choices.size() - 1), 0.f, 1.f) : 0.f;
        default: return max > min ? std::clamp((v - min) / (max - min), 0.f, 1.f) : 0.f;
        }
    }
    std::string format(float v) const {
        char b[64];
        switch (kind) {
        case Kind::Bool: return v >= 0.5f ? "On" : "Off";
        case Kind::Choice: {
            const int i = int(std::round(v));
            return i >= 0 && i < int(choices.size()) ? choices[size_t(i)] : std::to_string(i);
        }
        case Kind::Int:
            if (unit == "track") return v < 0.5f ? "None" : "Track " + std::to_string(int(std::round(v)));
            return std::to_string(int(std::round(v))) + (unit.empty() ? "" : " " + unit);
        default: break;
        }
        if (unit == "s") {
            if (v < 1.f) std::snprintf(b, sizeof b, v < 0.01f ? "%.1f ms" : "%.0f ms", double(v * 1000.f));
            else std::snprintf(b, sizeof b, "%.2f s", double(v));
            return b;
        }
        if (unit == "Hz") {
            if (v >= 1000.f) std::snprintf(b, sizeof b, "%.1f kHz", double(v / 1000.f));
            else std::snprintf(b, sizeof b, v < 10 ? "%.2f Hz" : "%.0f Hz", double(v));
            return b;
        }
        if (unit == "%") { std::snprintf(b, sizeof b, "%d %%", int(std::round(v * 100.f))); return b; }
        std::snprintf(b, sizeof b, std::abs(v) < 10 ? "%.1f" : "%.0f", double(v));
        return std::string(b) + (unit.empty() ? "" : " " + unit);
    }
};

using ParamTable = std::vector<ParamSpec>;

// Table helpers
inline ParamSpec P(std::string n, float mn, float mx, float d, Kind k = Kind::Linear, std::string unit = {}, std::string group = {}) {
    ParamSpec p; p.name = std::move(n); p.min = mn; p.max = mx; p.def = d; p.kind = k; p.unit = std::move(unit); p.group = std::move(group);
    return p;
}
inline ParamSpec C(std::string n, std::vector<std::string> ch, int d, std::string group = {}) {
    ParamSpec p = P(std::move(n), 0, float(ch.size() - 1), float(d), Kind::Choice, {}, std::move(group));
    p.choices = std::move(ch);
    return p;
}
inline ParamSpec B(std::string n, bool d, std::string group = {}) {
    return P(std::move(n), 0, 1, d ? 1.f : 0.f, Kind::Bool, {}, std::move(group));
}

} // namespace halfstar::kit
