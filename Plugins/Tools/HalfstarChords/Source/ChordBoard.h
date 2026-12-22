// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// What the Chords tab shows and does. Nothing is kept beside the project: the chords are read from the
// notes of the selected track, and written as notes, like in the Piano roll
#include "Harmony.h"

#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <set>

namespace halfstar {

class ChordBoard : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool ready READ ready NOTIFY changed)            // an instrument that plays notes is selected
    Q_PROPERTY(QString trackName READ trackName NOTIFY changed)
    Q_PROPERTY(QVariantList slots READ slotList NOTIFY changed)     // [{ start, length, bar, name, degree, inKey }], ticks of the section
    Q_PROPERTY(int bars READ bars NOTIFY changed)
    Q_PROPERTY(int barTicks READ barTicks NOTIFY changed)
    Q_PROPERTY(int selected READ selected NOTIFY selectionChanged)  // index in slots
    Q_PROPERTY(int playing READ playing NOTIFY playingChanged)      // the slot that is heard, -1: none
    Q_PROPERTY(QVariantList options READ options NOTIFY selectionChanged)   // [{ index, name, degree, inKey, follows, current }]
    Q_PROPERTY(QStringList kinds READ kinds CONSTANT)
    Q_PROPERTY(QStringList voicings READ voicings CONSTANT)
    Q_PROPERTY(QStringList rhythms READ rhythms CONSTANT)
    Q_PROPERTY(QStringList moods READ moods CONSTANT)
    Q_PROPERTY(QStringList rootNames READ rootNames CONSTANT)
    Q_PROPERTY(QStringList scaleNames READ scaleNames CONSTANT)
    Q_PROPERTY(int kind READ kind WRITE setKind NOTIFY selectionChanged)
    Q_PROPERTY(int voicing READ voicing WRITE setVoicing NOTIFY playedChanged)
    Q_PROPERTY(int rhythm READ rhythm WRITE setRhythm NOTIFY playedChanged)
    Q_PROPERTY(int octave READ octave WRITE setOctave NOTIFY playedChanged)     // -2 to 2
    Q_PROPERTY(bool bass READ bass WRITE setBass NOTIFY playedChanged)
    Q_PROPERTY(int scaleRoot READ scaleRoot NOTIFY changed)
    Q_PROPERTY(int scaleIndex READ scaleIndex NOTIFY changed)
public:
    explicit ChordBoard(QObject* parent = nullptr);

    bool ready() const { return m_track > 0; }
    QString trackName() const { return m_name; }
    QVariantList slotList() const;
    int bars() const { return m_bars; }
    int barTicks() const { return m_barTicks; }
    int selected() const { return m_selected; }
    int playing() const { return m_playing; }
    QVariantList options() const;
    QStringList kinds() const;
    QStringList voicings() const;
    QStringList rhythms() const;
    QStringList moods() const;
    QStringList rootNames() const;
    QStringList scaleNames() const;
    int kind() const { return m_kind; }
    void setKind(int k);
    int voicing() const { return m_voicing; }
    void setVoicing(int v);
    int rhythm() const { return m_rhythm; }
    void setRhythm(int r);
    int octave() const { return m_octave; }
    void setOctave(int o);
    bool bass() const { return m_bass; }
    void setBass(bool on);
    int scaleRoot() const { return m_root; }
    int scaleIndex() const { return int(m_scale); }

    Q_INVOKABLE void setKey(int root, int scale);
    Q_INVOKABLE void select(int slot);                  // and hears it
    Q_INVOKABLE void step(int by);
    Q_INVOKABLE void hear(int option);
    Q_INVOKABLE void choose(int option);                // writes it in the selected slot, and goes to the next one
    Q_INVOKABLE void clear();                           // the selected slot
    Q_INVOKABLE void split();                           // a chord for each half of the bar
    Q_INVOKABLE void join();
    Q_INVOKABLE bool isHalf(int slot) const;
    Q_INVOKABLE void applyMood(int mood);               // over the whole section
    // The tracks that play or sing something else in the section: [{ track, name }]
    Q_INVOKABLE QVariantList melodies() const;
    // Chords that fit what a track plays, or what is sung on it. Asked again: other ones
    Q_INVOKABLE void under(int track);

signals:
    void changed();
    void selectionChanged();
    void playedChanged();
    void playingChanged();

private:
    struct Slot { int start = 0, length = 0; bool filled = false; QString name; harmony::Chord chord; bool known = false; };
    void reload();
    void follow();
    std::vector<Note> melodyOf(int track) const;    // in ticks of the section
    void writeSlots(const std::vector<std::pair<Slot, harmony::Chord>>& what, const QString& label);
    void writeOne(Project& p, int track, const Slot& s, const harmony::Chord* c, std::vector<int>& before) const;
    void again(const QString& label);       // the same chords, played another way
    void sound(const std::vector<int>& keys, int bass);
    void silence();
    std::vector<int> keysOf(int slot) const;        // what is played in it now, without the bass
    int centre() const { return 60 + 12 * m_octave; }

    std::vector<Slot> m_slots;
    std::set<int> m_halves;             // bars of the song that the user split: ticks
    int m_track = 0, m_bars = 0, m_barTicks = TICKS_PER_BAR, m_root = 0;
    ScaleType m_scale = ScaleType::None;
    QString m_name;
    int m_selected = 0, m_playing = -1;
    int m_melody = 0, m_variant = 0;    // the track that chords were found for, and how many times
    int m_kind = 0, m_voicing = 0, m_rhythm = 0, m_octave = 0;
    bool m_bass = true;
    std::vector<int> m_sounding;
    int m_soundingTrack = 0;
    QTimer m_release;
};

} // namespace halfstar
