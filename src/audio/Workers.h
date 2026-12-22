#pragma once
// The other cores of the processor, that compute tracks next to the audio thread. No lock, and nothing
// is allocated: between two blocks they sleep, during a block they wait awake for a while, since a sleep
// would last longer than what they have to do. The thread that asks works too: without helpers, it does it all.
#include <atomic>
#include <cstdint>
#include <thread>
#include <type_traits>
#include <vector>

namespace halfstar {

class Workers {
public:
    ~Workers() { start(0); }
    // How many helpers (0: none). Not while a block is computed
    void start(int count);
    int count() const { return int(m_threads.size()); }
    static int advised();       // for this computer

    // Awake as long as this lives
    class Awake {
    public:
        Awake(Workers& w, bool on) : m_workers(on && w.count() > 0 && !w.m_ready ? &w : nullptr) { if (m_workers) m_workers->wake(); }
        ~Awake() { if (m_workers) m_workers->sleep(); }
        Awake(const Awake&) = delete;
        Awake& operator=(const Awake&) = delete;
    private:
        Workers* m_workers;
    };

    // Calls f(0) … f(count - 1), several at once, in any order. Back when all of them are done
    template <class F> void each(int count, F&& f) {
        if (!m_ready || count < 2) { for (int i = 0; i < count; ++i) f(i); return; }
        using Fn = std::remove_reference_t<F>;
        run(count, [](void* what, int i) { (*static_cast<Fn*>(what))(i); }, const_cast<void*>(static_cast<const void*>(&f)));
    }

private:
    using Call = void (*)(void*, int);
    void wake();
    void sleep();
    void run(int count, Call call, void* what);
    bool work();                // one task, false when there is none left
    void loop();

    std::vector<std::thread> m_threads;
    // Batch (32 bits), tasks of the batch (16), next task (16): taken in one go, so that a late helper
    // never takes a task of another batch than the one it saw
    std::atomic<uint64_t> m_tasks { 0 };
    std::atomic<int> m_left { 0 };
    std::atomic<uint32_t> m_awake { 0 };        // odd: awake
    std::atomic<uint32_t> m_batch { 0 };        // moves with each batch, for those that sleep meanwhile
    std::atomic<int> m_asleep { 0 };
    std::atomic<bool> m_end { false };
    Call m_call = nullptr;
    void* m_what = nullptr;
    bool m_ready = false;       // only for the thread that asks
};

} // namespace halfstar
