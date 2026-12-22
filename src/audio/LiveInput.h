#pragma once
// The microphone, heard while it is played or sung. It arrives in the thread of its own sound
// device and leaves in that of the speakers: two clocks that never agree exactly. Without a lock
#include <array>
#include <atomic>
#include <cstddef>

namespace halfstar {

class LiveInput {
public:
    static constexpr size_t SIZE = 1 << 14;

    // From the microphone, interleaved: which of its channels go left and right (-1: silence)
    void push(const float* in, int frames, int channels = 2, int left = 0, int right = 1);
    // Adds the voice to what is there. block: frames asked at once by the speakers, period: given at once
    // by the microphone. Silent until enough has arrived
    void pull(float* L, float* R, int n, bool on, int block, int period, float sampleRate);
    void reset() { m_forget = true; }

    float delay(float sampleRate) const { return m_waiting.load() / sampleRate; }   // seconds it waits here
    // It was cut because it came back from the speakers, louder and louder. true once
    bool howled() { return m_howled.exchange(false); }

private:
    std::array<float, SIZE> m_l {}, m_r {};
    std::atomic<size_t> m_written { 0 };
    std::atomic<bool> m_forget { true }, m_howled { false };
    std::atomic<float> m_waiting { 0 };
    // Reader
    double m_at = 0;            // place of the next frame, between two of them
    double m_fill = 0;          // frames waiting, on average
    float m_gain = 0;           // comes in and goes softly
    bool m_running = false;
    float m_powerL = 0, m_powerR = 0;
    float m_loud = 0;           // seconds it has been too loud
};

} // namespace halfstar
