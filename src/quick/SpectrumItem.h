#pragma once
// Live spectrum of the selected track (after its effects and fader), in the mixer
#include "CrispItem.h"
#include "SpectrumAnalyser.h"

namespace halfstar {

class SpectrumItem : public CrispItem {
    Q_OBJECT
public:
    explicit SpectrumItem(QQuickItem* parent = nullptr);
    void paint(QPainter* p) override;
private:
    void tick();
    SpectrumAnalyser m_spectrum;
    int m_frame = 0;
};

} // namespace halfstar
