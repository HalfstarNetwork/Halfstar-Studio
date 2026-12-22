#pragma once
// What an effect does to a sound, measured on the effect itself: a copy of it, with the same
// settings, is given a wave, a click or a held note, and what comes out is drawn. The picture is
// then always true, whatever the effect does inside.
#include "Sample.h"
#include "core/Params.h"
#include "vst/PluginHost.h"

#include <QObject>
#include <atomic>
#include <memory>
#include <optional>
#include <thread>
#include <vector>

namespace halfstar {

class EffectProbe : public QObject {
    Q_OBJECT
public:
    enum class Test {
        Shape,      // two turns of a low note: `before` and `left` are the wave
        Echoes,     // a click: `left` and `right` are what comes back, 1 is the level of the click
        Hit,        // a drum: `before` and `left` are its level
        Level       // a held note: `left` and `right` are its volume, 1 is as it came in
    };
    struct Request {
        EffectType type {};
        std::vector<float> values;
        Test test = Test::Shape;
        double bpm = 120, beats = 4;        // Level: how much of the song
        SamplePtr sound;                    // the one that the effect was given
        bool operator==(const Request&) const = default;
    };
    struct Picture {
        std::vector<float> before, left, right;
        double seconds = 0;                 // from the first to the last
    };

    explicit EffectProbe(QObject* parent = nullptr) : QObject(parent) {}
    ~EffectProbe() override;
    // Main thread. Measured in another one, the last request wins
    void ask(const Request& r);
    bool busy() const { return m_worker.joinable(); }
    // The last one that was measured, empty before
    const Picture& picture() const { return m_picture; }

    static constexpr int BLOCK = 256;       // samples given to it at once, at the most
    static std::unique_ptr<PluginInstance> load(EffectType type, float sampleRate = 48000);     // main thread
    static Picture measure(PluginInstance& plugin, const Request& r, const std::atomic<bool>* stop = nullptr);

signals:
    void measured();

private:
    void start();
    void done();

    std::unique_ptr<PluginInstance> m_plugin;
    EffectType m_loaded {};
    SamplePtr m_given;
    std::optional<Request> m_next;
    std::thread m_worker;
    std::atomic<bool> m_stop { false };
    Picture m_result, m_picture;
};

} // namespace halfstar
