#pragma once
// The wave of the sound over a beat, a bar… of the song: it is drawn at the same place each time round
#include "quick/CrispItem.h"

#include <QStringList>
#include <array>

namespace halfstar {

class WaveMeter : public CrispItem {
    Q_OBJECT
    Q_PROPERTY(QStringList spans READ spans CONSTANT)
    Q_PROPERTY(int span READ span WRITE setSpan NOTIFY spanChanged)
public:
    explicit WaveMeter(QQuickItem* parent = nullptr);
    void paint(QPainter* p) override;
    QStringList spans() const { return { QStringLiteral("1 step"), QStringLiteral("1 beat"), QStringLiteral("1/2 bar"), QStringLiteral("1 bar"), QStringLiteral("2 bars") }; }
    int span() const { return m_span; }
    void setSpan(int span);
    int spanTicks() const;

    static constexpr int COLUMNS = 800;
    struct Column { float low = 0, high = 0; };
    using Wave = std::array<Column, COLUMNS>;
    // Adds samples to a wave. last: the column that is being drawn, -1 at first
    template <class Points> static void add(Wave& wave, int& last, double& freeTick, const Points& points, int ticks, double ticksPerSample) {
        for (const auto& s : points) {
            double tick = s.tick;
            if (tick < 0) tick = freeTick += ticksPerSample;    // the song is stopped: time goes on by itself
            const int at = std::min(COLUMNS - 1, int((tick - double(int64_t(tick / ticks)) * ticks) / ticks * COLUMNS));
            const float v = (s.left + s.right) * 0.5f;
            if (at != last) { wave[size_t(at)] = { v, v }; last = at; }
            Column& c = wave[size_t(at)];
            c.low = std::min(c.low, v);
            c.high = std::max(c.high, v);
        }
    }
signals:
    void spanChanged();
private:
    void feed();
    void clear();
    int m_span = 1;
    Wave m_waves[2] {};
    int m_last[2] { -1, -1 };
    double m_free[2] {};
    float m_peak = 0.1f;
};

} // namespace halfstar
