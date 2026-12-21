#pragma once
// Loudness as streaming services measure it (ITU-R BS.1770 / EBU R 128), and the true peak:
// the highest level between the samples too, once the sound is played by a real converter.
#include <array>
#include <vector>

namespace halfstar {

class Loudness {
public:
    static constexpr float SILENCE = -100.f;

    void prepare(float sampleRate);         // and reset
    void reset();
    // Never allocates: safe on the audio thread
    void process(const float* L, const float* R, int n);

    float momentary() const { return m_momentary; }     // LUFS, the last 400 ms
    float shortTerm() const { return m_shortTerm; }     // LUFS, the last 3 seconds
    float integrated() const;                           // LUFS, since the reset, silences left out
    float truePeak() const;                             // dBTP, the highest since the reset

private:
    struct Filter {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        std::array<double, 2> z1 {}, z2 {};
        double run(double x, int ch) {
            const double y = b0 * x + z1[size_t(ch)];
            z1[size_t(ch)] = b1 * x - a1 * y + z2[size_t(ch)];
            z2[size_t(ch)] = b2 * x - a2 * y;
            return y;
        }
    };
    void hop();     // every 100 ms

    static constexpr int HOPS = 30, TAPS = 12, PHASES = 4;
    static constexpr int BINS = 800;        // blocks sorted by loudness, 0.1 LU each from -70 LUFS
    Filter m_shelf, m_highPass;
    std::array<double, HOPS> m_hops {};     // energy of the last 100 ms slices
    int m_hopCount = 0, m_hopSize = 4800, m_inHop = 0;
    double m_energy = 0;
    float m_momentary = SILENCE, m_shortTerm = SILENCE, m_peak = 0;
    std::array<double, BINS> m_binEnergy {};
    std::array<int, BINS> m_binCount {};
    std::array<std::array<float, TAPS>, PHASES> m_fir {};
    std::array<std::array<float, TAPS * 2>, 2> m_past {};
    int m_at = 0;
};

} // namespace halfstar
