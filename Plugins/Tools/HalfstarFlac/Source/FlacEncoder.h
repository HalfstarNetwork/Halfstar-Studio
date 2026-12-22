#pragma once
// Writes FLAC files (RFC 9639): every sample comes back exactly as it was.
#include <cstdint>
#include <functional>
#include <vector>

namespace halfstar::flac {

// A stereo sound of whole numbers of `bits` bits (16 or 24). md5: 16 bytes, of the samples of both
// channels in turn, little-endian; players use it to check the file. Returns the whole file
std::vector<uint8_t> encode(const std::vector<int32_t>& left, const std::vector<int32_t>& right, int bits, int sampleRate, const uint8_t* md5);

} // namespace halfstar::flac
