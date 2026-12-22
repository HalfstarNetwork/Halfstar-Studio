#include "Workers.h"

#include "halfstar/kit/Dsp.h"

#include <algorithm>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <pthread.h>
#include <sched.h>
#endif

namespace halfstar {

static constexpr int PATIENCE = 2000;     // turns of waiting awake, some tens of microseconds

static void breathe() {
#if defined(__SSE2__) || defined(_M_X64)
    _mm_pause();
#elif defined(__aarch64__) && defined(__GNUC__)
    __asm__ __volatile__("yield");
#endif
}

// As urgent as the audio thread; when the system refuses, they stay ordinary threads
static void hurry() {
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
#else
    sched_param p {};
    p.sched_priority = std::max(1, sched_get_priority_min(SCHED_RR));
    pthread_setschedparam(pthread_self(), SCHED_RR, &p);
#endif
}

int Workers::advised() {
    // One core is left to the interface
    const int cores = int(std::thread::hardware_concurrency());
    return cores <= 2 ? std::max(0, cores - 1) : std::min(cores - 2, 7);
}

void Workers::start(int count) {
    if (count == this->count()) return;
    m_end = true;
    m_awake.fetch_add(2);
    m_awake.notify_all();
    ++m_batch;
    m_batch.notify_all();
    for (auto& t : m_threads) t.join();
    m_threads.clear();
    m_end = false;
    for (int i = 0; i < count; ++i) m_threads.emplace_back([this] { loop(); });
}

void Workers::wake() {
    m_ready = true;
    m_awake.fetch_add(1, std::memory_order_release);
    m_awake.notify_all();
}

void Workers::sleep() {
    m_awake.fetch_add(1);
    if (m_asleep > 0) { ++m_batch; m_batch.notify_all(); }
    m_ready = false;
}

void Workers::run(int count, Call call, void* what) {
    m_call = call;
    m_what = what;
    m_left.store(count, std::memory_order_relaxed);
    const uint64_t batch = (m_tasks.load(std::memory_order_relaxed) >> 32) + 1;
    m_tasks.store(batch << 32 | uint64_t(count) << 16);
    ++m_batch;
    if (m_asleep > 0) m_batch.notify_all();
    while (work()) {}
    // The last ones are being done by the others
    for (int k = 0;; ++k) {
        const int left = m_left.load(std::memory_order_acquire);
        if (left <= 0) return;
        if (k < PATIENCE) breathe(); else m_left.wait(left, std::memory_order_acquire);
    }
}

bool Workers::work() {
    uint64_t now = m_tasks.load(std::memory_order_acquire);
    do {
        if ((now & 0xffff) >= (now >> 16 & 0xffff)) return false;
    } while (!m_tasks.compare_exchange_weak(now, now + 1, std::memory_order_acq_rel, std::memory_order_acquire));
    m_call(m_what, int(now & 0xffff));
    if (m_left.fetch_sub(1, std::memory_order_acq_rel) == 1) m_left.notify_one();
    return true;
}

void Workers::loop() {
    hurry();
    const dsp::NoDenormals quick;
    while (!m_end) {
        const uint32_t state = m_awake.load(std::memory_order_acquire);
        if (state % 2 == 0) { if (m_end) break; m_awake.wait(state, std::memory_order_acquire); continue; }
        for (int idle = 0; m_awake.load(std::memory_order_acquire) == state && !m_end;) {
            const uint32_t batch = m_batch.load();
            if (work()) { idle = 0; continue; }
            if (++idle < PATIENCE) { breathe(); continue; }
            // Nothing for long: the core is left to others
            ++m_asleep;
            if (m_batch.load() == batch && m_awake.load() == state && !m_end) m_batch.wait(batch);
            --m_asleep;
        }
    }
}

} // namespace halfstar
