// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
//
// Renders one sound library: linked with the library's Source/Sounds.cpp into a small
// tool that CMake runs during the build (halfstar_add_sound_library).
//
//   <tool> <output folder>
#include "halfstar/soundgen/Voices.h"

#include <cstdio>
#include <filesystem>

using namespace halfstar::soundgen;
namespace fs = std::filesystem;

namespace {

// 24-bit PCM stereo WAV
bool writeWav(const fs::path& path, const Buf& b) {
    FILE* f = std::fopen(path.string().c_str(), "wb");
    if (!f) return false;
    const uint32_t frames = uint32_t(b.n()), dataSize = frames * 6;
    auto u32 = [f](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [f](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); u32(36 + dataSize); std::fwrite("WAVE", 1, 4, f);
    std::fwrite("fmt ", 1, 4, f); u32(16); u16(1); u16(2); u32(SR); u32(SR * 6); u16(6); u16(24);
    std::fwrite("data", 1, 4, f); u32(dataSize);
    std::vector<unsigned char> out(static_cast<size_t>(dataSize));
    size_t o = 0;
    for (uint32_t i = 0; i < frames; ++i)
        for (float s : { b.l[i], b.r[i] }) {
            const int32_t v = int32_t(std::lround(std::clamp(s, -1.f, 1.f) * 8388607.f));
            out[o++] = uint8_t(v & 0xff); out[o++] = uint8_t((v >> 8) & 0xff); out[o++] = uint8_t((v >> 16) & 0xff);
        }
    std::fwrite(out.data(), 1, out.size(), f);
    std::fclose(f);
    return true;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) { std::fprintf(stderr, "usage: %s <output folder>\n", argv[0]); return 2; }
    const fs::path out = fs::u8path(argv[1]);
    std::error_code ec;
    fs::remove_all(out, ec); // sounds that were renamed or removed do not linger
    for (const auto& [file, render] : sounds()) {
        Buf b = render();
        float peak = 0;
        for (const auto* ch : { &b.l, &b.r }) for (float x : *ch) peak = std::max(peak, std::abs(x));
        if (peak > 0.95f) b.normalize(0.95f); // never clips in the file
        // one-shots end on silence; loops have to join up with their own start
        if (file.find("Loop") == std::string::npos && file.find("(loop)") == std::string::npos) b.fadeOut();
        const fs::path path = out / fs::u8path(file);
        fs::create_directories(path.parent_path(), ec);
        if (!writeWav(path, b)) { std::fprintf(stderr, "cannot write %s\n", file.c_str()); return 1; }
    }
    return 0;
}
