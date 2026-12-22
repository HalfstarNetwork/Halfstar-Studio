#include "Workers.h"
#include "halfstar/kit/Dsp.h"

#include <algorithm>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <pthread.h>
#include <sched.h>
#endif
#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#endif

namespace halfstar {

static void pause() {
#if defined(__SSE2__) || defined(_M_X64)
    _mm_pause();
#elif defined(__aarch64__) && defined(__GNUC__)
    __asm__ __volatile__("yield");
#endif
}

// As urgent as the audio thread: it waits for them. Where this is not allowed, they work anyway
static void makeUrgent() {
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
#else
    sched_param p {};
    p.sched_priority = std::max(1, sched_get_priority_min(SCHED_RR) + 8);
    pthread_setschedparam(pthread_self(), SCHED_RR, &p);
#endif
}

int Workers::recommended() {
    const int cores = int(std::thread::hardware_concurrency());
    return cores < 2 ? 0 : std::clamp(cores - 2, 1, 7);
}

void Workers::resize(int threads) {
    if (threads == size()) return;
    m_quit = true;
    m_ticket += std::uint64_t(1) << 32;     // wakes them up
    m_ticket.notify_all();
    for (auto& t : m_threads) t.join();
    m_threads.clear();
    m_quit = false;
    for (int i = 0; i < threads; ++i) m_threads.emplace_back([this] { work(); });
}

void Workers::start(int count, Call call, const void* job) {
    if (m_threads.empty() || count == 1 || count > MAX_JOBS) {
        for (int i = 0; i < count; ++i) call(job, i);
        return;
    }
    m_call = call;
    m_job = job;
    m_left.store(count, std::memory_order_relaxed);
    const std::uint64_t number = (m_ticket.load(std::memory_order_relaxed) >> 32) + 1;
    m_ticket.store(number << 32 | std::uint64_t(count) << 16, std::memory_order_release);
    m_ticket.notify_all();
    while (takeOne()) {}
    // The others finish what they hold: a moment, unless the system took a core away
    for (int spins = 0; m_left.load(std::memory_order_acquire) > 0; ++spins) {
        if (spins < 4000) pause(); else std::this_thread::yield();
    }
}

bool Workers::takeOne() {
    std::uint64_t t = m_ticket.load(std::memory_order_acquire);
    for (;;) {
        const int next = int(t & 0xffff), count = int(t >> 16 & 0xffff);
        if (next >= count) return false;
        if (m_ticket.compare_exchange_weak(t, t + 1, std::memory_order_acq_rel, std::memory_order_acquire)) {
            m_call(m_job, next);
            m_left.fetch_sub(1, std::memory_order_acq_rel);
            return true;
        }
    }
}

void Workers::work() {
    makeUrgent();
    const dsp::NoDenormals fast;
    while (!m_quit) {
        while (takeOne()) {}
        // A block has several runs, one after the other: stay awake a little for the next one
        std::uint64_t seen = m_ticket.load(std::memory_order_acquire);
        bool more = false;
        for (int spins = 0; spins < 1500 && !more; ++spins) {
            pause();
            more = m_ticket.load(std::memory_order_acquire) != seen;
        }
        if (more || m_quit) continue;
        if (int(seen & 0xffff) >= int(seen >> 16 & 0xffff)) m_ticket.wait(seen, std::memory_order_acquire);
    }
}

} // namespace halfstar
