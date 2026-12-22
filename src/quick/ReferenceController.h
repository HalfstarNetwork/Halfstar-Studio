#pragma once
// QML singleton "Reference": a finished song to compare the mix with. It is heard in place of the
// mix, as loud as it, and is never exported, shared nor copied into the project
#include "CrispItem.h"
#include "audio/Sample.h"

#include <QObject>
#include <vector>

namespace halfstar {

class ReferenceController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString name READ name NOTIFY changed)           // empty: none was chosen
    Q_PROPERTY(bool ready READ ready NOTIFY changed)            // it is read and measured
    Q_PROPERTY(bool on READ on WRITE setOn NOTIFY changed)      // heard in place of the mix
    Q_PROPERTY(bool match READ match WRITE setMatch NOTIFY changed)     // as loud as the mix
    Q_PROPERTY(QString loudness READ loudness NOTIFY changed)   // "−8.9 LUFS"
public:
    explicit ReferenceController(QObject* parent = nullptr);
    static ReferenceController* instance() { return s_instance; }
    QString name() const;
    bool ready() const { return m_sample != nullptr; }
    bool on() const;
    void setOn(bool on);
    bool match() const;
    void setMatch(bool on);
    QString loudness() const;
    Q_INVOKABLE void choose();
    Q_INVOKABLE void remove();
    void setFile(const QString& path);

    // What an average moment of it holds, band by band like SpectrumAnalyser::level(), as loud as it is
    // heard; empty when there is none
    std::vector<float> tone() const;
    SamplePtr sample() const { return m_sample; }

    struct Measure { SamplePtr sample; float lufs = -100, peak = 1; std::vector<float> tone; };
    static Measure measure(const QString& path);

signals:
    void changed();

private:
    void follow();
    static inline ReferenceController* s_instance = nullptr;
    QString m_path;
    SamplePtr m_sample;
    float m_lufs = -100;
    std::vector<float> m_tone;
    int m_reading = 0;
};

// Its waveform: a click goes there
class ReferenceWave : public CrispItem {
    Q_OBJECT
public:
    explicit ReferenceWave(QQuickItem* parent = nullptr);
    void paint(QPainter* p) override;
protected:
    void mousePressEvent(QMouseEvent* e) override { go(e->position().x()); e->accept(); }
    void mouseMoveEvent(QMouseEvent* e) override { go(e->position().x()); }
private:
    void go(double x);
    double m_shown = -1;
};

} // namespace halfstar
