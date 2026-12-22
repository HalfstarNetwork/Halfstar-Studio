// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar FLAC — FLAC export, without any library.
#include "FlacEncoder.h"
#include "core/Extensions.h"

#include <QCryptographicHash>
#include <QSaveFile>
#include <algorithm>
#include <cmath>
#include <random>

namespace halfstar {

static bool encodeFlac(const QString& path, const float* L, const float* R, size_t frames, int sampleRate, int bits, QString* error) {
    bits = bits == 16 ? 16 : 24;
    const double scale = double(1 << (bits - 1));
    std::vector<int32_t> l(frames), r(frames);
    QByteArray raw(qsizetype(frames) * 2 * (bits / 8), Qt::Uninitialized);
    auto* byte = reinterpret_cast<uint8_t*>(raw.data());
    std::minstd_rand rng(1);
    std::uniform_real_distribution<double> half(-0.5, 0.5);
    for (size_t i = 0; i < frames; ++i)
        for (const bool right : { false, true }) {
            // A trace of noise in 16 bits: quiet tails fade out instead of breaking up. Silence stays silent
            const float x = right ? R[i] : L[i];
            const double noise = bits == 16 && x != 0.f ? half(rng) + half(rng) : 0.0;
            const int32_t v = int32_t(std::clamp(std::floor(double(x) * scale + noise + 0.5), -scale, scale - 1));
            (right ? r : l)[i] = v;
            for (int b = 0; b < bits; b += 8) *byte++ = uint8_t(v >> b);
        }
    const QByteArray md5 = QCryptographicHash::hash(raw, QCryptographicHash::Md5);
    const auto file = flac::encode(l, r, bits, sampleRate, reinterpret_cast<const uint8_t*>(md5.constData()));
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(reinterpret_cast<const char*>(file.data()), qint64(file.size())) != qint64(file.size()) || !f.commit()) {
        if (error) *error = f.errorString();
        return false;
    }
    return true;
}

class FlacModule : public Module {
public:
    void startup() override {
        // Its "bitrates" are the bits of a sample: nothing else changes the quality
        Extensions::get().encoders.push_back({ QStringLiteral("flac"), QStringLiteral("FLAC"), QStringLiteral("flac"), { 24, 16 }, &encodeFlac });
    }
};

HALFSTAR_IMPLEMENT_MODULE(FlacModule, "HalfstarFlac");

} // namespace halfstar
