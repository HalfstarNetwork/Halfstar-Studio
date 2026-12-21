#pragma once
// Live spectrum of the selected track (after its effects and fader), in the mixer
#include "CrispItem.h"

#include <vector>

namespace halfstar {

class SpectrumItem : public CrispItem {
    Q_OBJECT
public:
    explicit SpectrumItem(QQuickItem* parent = nullptr);
    void paint(QPainter* p) override;
private:
    void tick();
    static constexpr int SIZE = 4096;
    std::vector<float> m_level;      // one per band, 0..1, falls slowly
    std::vector<float> m_hold;
    int m_frame = 0;
    bool m_quiet = true;
};

} // namespace halfstar
