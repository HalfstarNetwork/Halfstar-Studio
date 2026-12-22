#pragma once
// Shares the work of an audio block between the cores of the processor.
//
//   workers.run(count, [&](int i) { ... });      // job(0) ... job(count - 1), in any order
//
// The caller takes its part, and run() comes back when all is done. Nothing is allocated and
// nothing is locked, so the audio thread can call it. Only one thread may call run() at a time.
#include <atomic>
#include <cstdint>
#include <thread>
#include <vector>

namespace halfstar {

class Workers {
public:
    ~Workers() { resize(0); }

    // Threads besides the one that calls run(). Not while run() is running
    void resize(int threads);
    int size() const { return int(m_threads.size()); }
    // For this computer: a core is left to the window and to the system
    static int recommended();

    template <class Job> void run(int count, const Job& job) {
        if (count <= 0) return;
        start(count, [](const void* j, int i) { (*static_cast<const Job*>(j))(i); }, &job);
    }

private:
    using Call = void (*)(const void*, int);
    static constexpr int MAX_JOBS = 0xffff;
    void start(int count, Call call, const void* job);
    bool takeOne();
    void work();

    std::vector<std::thread> m_threads;
    // Number of the run, count of its jobs, next job. In one word, so that a thread that was late
    // can never take a job of another run by mistake
    std::atomic<std::uint64_t> m_ticket { 0 };
    std::atomic<int> m_left { 0 };              // jobs that are not finished
    std::atomic<bool> m_quit { false };
    Call m_call = nullptr;                      // read only by who holds a job: run() waits for it
    const void* m_job = nullptr;
};

} // namespace halfstar
