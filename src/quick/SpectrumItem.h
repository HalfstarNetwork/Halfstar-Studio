#pragma once
// Live spectrum of the selected track (after its effects and fader), in the mixer
#include "CrispItem.h"
#include "SpectrumAnalyser.h"
#include "core/Masking.h"

namespace halfstar {

class SpectrumItem : public CrispItem {
    Q_OBJECT
    Q_PROPERTY(int against READ against WRITE setAgainst NOTIFY againstChanged)     // another track, 0: none
    Q_PROPERTY(bool crowded READ crowded NOTIFY crowdedChanged)                    // it covers this one somewhere
public:
    explicit SpectrumItem(QQuickItem* parent = nullptr);
    void paint(QPainter* p) override;
    int against() const { return m_against; }
    void setAgainst(int track);
    bool crowded() const { return m_crowded; }
    // The other track steps back where it covers this one, only while this one plays
    Q_INVOKABLE void makeRoom();
signals:
    void againstChanged();
    void crowdedChanged();
private:
    void tick();
    void startAgain();
    SpectrumAnalyser m_spectrum, m_other;
    Masking m_masking { SpectrumAnalyser::BANDS, SpectrumAnalyser::LOW, SpectrumAnalyser::HIGH };
    int m_against = 0;
    bool m_crowded = false;
    int m_frame = 0;
};

} // namespace halfstar
