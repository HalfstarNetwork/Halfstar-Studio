#pragma once
// MIDI keyboard input (RtMidi). Notes play the selected instrument live; while
// "record MIDI" is on and the transport plays, they are written into the
// current pattern, quantized to the piano roll grid.
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <memory>

class RtMidiIn;

namespace halfstar {

class MidiInput : public QObject {
    Q_OBJECT
public:
    static MidiInput& instance();
    QStringList ports() const;
    QString currentPort() const { return m_port; }
    bool open(const QString& port); // empty = first available
    void close();
    bool recording() const { return m_record; }
    void setRecording(bool on);
    int bendRange() const;      // semitones at the end of the pitch wheel
    // On the main thread
    void controller(int channel, int number, int value);
    void bend(float amount);    // -1..1
    void pressure(int channel, int value);      // 0..127

signals:
    void portChanged(const QString& name);
    void activity();

private:
    MidiInput();
    ~MidiInput() override;
    static void callback(double delta, std::vector<unsigned char>* msg, void* user);
    void handle(unsigned char status, unsigned char d1, unsigned char d2);
    std::unique_ptr<RtMidiIn> m_in;
    QString m_port;
    bool m_record = false;
    // Notes that sound, on the track they were started on (another one may be selected meanwhile)
    struct Held { int key; double startTick; float vel; int track; bool recorded; bool down; int pressure = 0; };
    std::vector<Held> m_held;
    bool m_pedal = false;       // sustain: notes last until it goes up
    void release(const Held& h);
    int m_pressure = 0;         // of the keys that are held down
    void press(int channel, int value);
    void letGo();               // every key and the pedal, as if they went up
    void look();                // is the keyboard still there, or there again
    QTimer m_look;
    QString m_lost;             // unplugged while it was in use: opened again when it is back
};

} // namespace halfstar
