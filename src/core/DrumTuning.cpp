#include "DrumTuning.h"
#include "audio/Sample.h"
#include "audio/SampleAnalysis.h"

#include <QFileInfo>
#include <cmath>

namespace halfstar::drumtuning {

float away(double note, int root, ScaleType scale, bool low) {
    // The notes of the chord of the key that its scale has
    double best = 12;
    for (const int step : { 0, 7, 3, 4 }) {
        if ((low && step != 0 && step != 7) || (step != 0 && !noteInScale((root + step) % 12, root, scale))) continue;
        const double d = std::remainder(root + step - note, 12.0);
        if (std::abs(d) < std::abs(best) - 1e-6) best = d;
    }
    return float(best);
}

std::vector<Tuned> toKey(const Track& kit, int root, ScaleType scale) {
    std::vector<Tuned> out;
    for (int pad = 0; pad < pads::COUNT; ++pad) {
        const QString file = pads::path(kit, pad), role = pads::role(QFileInfo(file).completeBaseName());
        if (file.isEmpty() || role == QLatin1String("hat") || role == QLatin1String("openhat") || role == QLatin1String("clap") || role == QLatin1String("shaker")) continue;
        const SamplePtr s = SampleCache::instance().get(file);
        const double note = s ? analysis::drumNote(*s) : -1;
        if (note < 0) continue;
        const size_t at = size_t(pads::param(pad, PadP::Pitch));
        const float now = at < kit.params.size() ? kit.params[at] : 0.f;       // chosen by hand: it moves from there
        const float pitch = now + away(note + now, root, scale, role == QLatin1String("kick") || role == QLatin1String("bass") || note < 48);
        if (std::abs(pitch) <= 24) out.push_back({ pad, note, pitch });
    }
    return out;
}

} // namespace halfstar::drumtuning
