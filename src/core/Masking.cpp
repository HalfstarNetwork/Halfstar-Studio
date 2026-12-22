#include "Masking.h"
#include "Params.h"

#include <algorithm>
#include <cmath>

namespace halfstar {

Masking::Masking(int bands, double low, double high) : m_bands(bands), m_low(low), m_high(high) { clear(); }

void Masking::clear() {
    m_seen = 0;
    m_covered.assign(size_t(m_bands), 0.f);
    m_level.assign(size_t(m_bands), -120.f);
}

void Masking::feed(const std::vector<float>& mine, const std::vector<float>& theirs) {
    if (mine.size() != size_t(m_bands) || theirs.size() != size_t(m_bands)) return;
    const float top = *std::max_element(mine.begin(), mine.end()), over = *std::max_element(theirs.begin(), theirs.end());
    if (top < -60 || over < -60) return;
    ++m_seen;
    const float part = std::max(1.f / float(m_seen), 0.008f);       // the last seconds count the most
    for (int b = 0; b < m_bands; ++b) {
        const float a = mine[size_t(b)], c = theirs[size_t(b)];
        // It matters where mine is one of its strong places, and theirs is nearly as loud, or louder
        const float strong = std::clamp((a - top + 24) / 18, 0.f, 1.f), close = std::clamp((c - a + 12) / 10, 0.f, 1.f);
        m_covered[size_t(b)] += (strong * close - m_covered[size_t(b)]) * part;
        m_level[size_t(b)] += (a - m_level[size_t(b)]) * part;
    }
}

float Masking::covered(int band) const {
    if (!known() || band < 0 || band >= m_bands) return 0;
    // An ear does not tell apart what is within a third of an octave
    float sum = 0, weights = 0;
    for (int k = -2; k <= 2; ++k) if (band + k >= 0 && band + k < m_bands) { const float w = 3.f - float(std::abs(k)); sum += w * m_covered[size_t(band + k)]; weights += w; }
    return sum / weights;
}

std::vector<Masking::Zone> Masking::zones(int most) const {
    std::vector<Zone> out;
    std::vector<bool> taken(size_t(m_bands), false);
    const double octave = m_bands / std::log2(m_high / m_low);
    while (int(out.size()) < most) {
        int best = -1;
        float much = 0.2f;
        for (int b = 0; b < m_bands; ++b) if (!taken[size_t(b)] && covered(b) > much) { much = covered(b); best = b; }
        if (best < 0) break;
        Zone z { m_low * std::pow(m_high / m_low, (best + 0.5) / m_bands), -120.f, much };
        const int near = std::max(1, int(octave / 6)), apart = int(octave * 0.8);
        for (int b = std::max(0, best - near); b <= std::min(m_bands - 1, best + near); ++b) z.level = std::max(z.level, m_level[size_t(b)] - 3.f * float(std::log2(m_low * std::pow(m_high / m_low, (b + 0.5) / m_bands) / 1000)));
        for (int b = std::max(0, best - apart); b <= std::min(m_bands - 1, best + apart); ++b) taken[size_t(b)] = true;
        out.push_back(z);
    }
    std::sort(out.begin(), out.end(), [](const Zone& a, const Zone& b) { return a.hz < b.hz; });
    return out;
}

bool roomFor(const std::vector<Masking::Zone>& zones, int number, EffectSlot& e) {
    const auto& infos = effectParams(e.type);
    if (zones.empty() || infos.empty()) return false;
    if (e.params.size() != infos.size()) e.params = defaultValues(infos);
    int found = 0;
    const auto set = [&](const QString& name, float v) {
        for (size_t i = 0; i < infos.size(); ++i) if (infos[i].name == name) { e.params[i] = std::clamp(v, infos[i].min, infos[i].max); ++found; }
    };
    for (int b = 0; b < 4; ++b) {
        const QString n = QStringLiteral(" %1").arg(b + 1);
        if (b >= int(zones.size())) { set(QStringLiteral("Type") + n, 0); continue; }
        const Masking::Zone& z = zones[size_t(b)];
        set(QStringLiteral("Type") + n, 1);
        set(QStringLiteral("Freq") + n, float(z.hz));
        set(QStringLiteral("Gain") + n, -(3 + 4 * z.much));
        set(QStringLiteral("Q") + n, 1.4f);
        set(QStringLiteral("Threshold") + n, z.level - 10);       // it moves as soon as the other one is there
        set(QStringLiteral("Hears") + n, 1);
    }
    set(QStringLiteral("Other track"), float(number));
    return found == 4 + int(zones.size()) * 5 + 1;
}

} // namespace halfstar
