// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar MP3 — MP3 export with the LAME encoder.
#include "core/Extensions.h"

#include <QFile>
#include <lame.h>
#include <vector>

namespace halfstar {

static bool encodeMp3(const QString& path, const float* L, const float* R, size_t frames, int sampleRate, int kbps,
                      QString* error) {
    lame_global_flags* gf = lame_init();
    lame_set_in_samplerate(gf, sampleRate);
    lame_set_out_samplerate(gf, sampleRate > 48000 ? 48000 : sampleRate);
    lame_set_num_channels(gf, 2);
    lame_set_brate(gf, kbps);
    lame_set_mode(gf, JOINT_STEREO);
    lame_set_quality(gf, 2);
    if (lame_init_params(gf) < 0) {
        lame_close(gf);
        if (error) *error = QStringLiteral("Failed to initialize the MP3 encoder.");
        return false;
    }
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        lame_close(gf);
        if (error) *error = f.errorString();
        return false;
    }
    std::vector<unsigned char> mp3(size_t(1.25 * 8192 + 7200));
    bool whole = true;
    const auto write = [&](qint64 n) { whole &= f.write(reinterpret_cast<const char*>(mp3.data()), n) == n; };
    for (size_t i = 0; i < frames; i += 8192) {
        const int m = int(std::min<size_t>(8192, frames - i));
        const int bytes = lame_encode_buffer_ieee_float(gf, L + i, R + i, m, mp3.data(), int(mp3.size()));
        if (bytes > 0) write(bytes);
    }
    const int bytes = lame_encode_flush(gf, mp3.data(), int(mp3.size()));
    if (bytes > 0) write(bytes);
    // The first frame says how long the song is: players show the right length, and leave out the
    // silence that MP3 adds at both ends
    if (const size_t n = lame_get_lametag_frame(gf, mp3.data(), mp3.size()); n > 0 && n <= mp3.size() && f.seek(0))
        write(qint64(n));
    lame_close(gf);
    if (f.flush() && whole && f.error() == QFileDevice::NoError) return true;
    if (error) *error = f.errorString();        // the disk is full, or was unplugged
    f.close();
    f.remove();
    return false;
}

class Mp3Module : public Module {
public:
    void startup() override {
        Extensions::get().encoders.push_back({ QStringLiteral("mp3"), QStringLiteral("MP3"), QStringLiteral("mp3"),
                                               { 128, 192, 256, 320 }, &encodeMp3 });
    }
};

HALFSTAR_IMPLEMENT_MODULE(Mp3Module, "HalfstarMp3");

} // namespace halfstar
