#pragma once
// Playing by hand, whatever the keyboard: the octave of the letters, only the notes of the scale,
// and how hard the keys are to press. key() and velocity() can be called from any thread
#include "Project.h"

#include <QObject>
#include <atomic>

namespace halfstar {

class Playing : public QObject {
    Q_OBJECT
public:
    enum Touch { Normal, Light, Heavy, Always, TouchCount };    // Always: the same strength

    static Playing& instance();
    int octave() const { return m_octave; }         // of the letters of the computer keyboard, -3..3
    void setOctave(int o);
    bool inScale() const { return m_inScale; }
    void setInScale(bool on);
    int touch() const { return m_touch; }
    void setTouch(int t);

    // A key that is held strikes again and again: ticks between two notes, 0 for once
    int repeat() const;
    void setRepeat(int ticks);

    // The note that is heard for a key: the closest one of the scale. Drums have no scale
    int key(int key) const;
    float velocity(float v) const;

signals:
    void changed();

private:
    Playing();
    void look();                        // the scale of the song, and what is played
    std::atomic<int> m_notes { 0xfff }; // one bit for each of the twelve, from C
    std::atomic<bool> m_inScale { false };
    std::atomic<int> m_touch { Normal };
    int m_octave = 0;
};

} // namespace halfstar
