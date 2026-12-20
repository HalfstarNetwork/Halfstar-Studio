#pragma once
#include <QWidget>

class QVBoxLayout;

namespace halfstar {

class ParamPanel;
class WaveformView;

// Réglages de l'instrument sélectionné (sampler, 808, synthé, VST3)
class InspectorPanel : public QWidget {
    Q_OBJECT
public:
    explicit InspectorPanel(QWidget* parent = nullptr);

protected:
    void dragEnterEvent(QDragEnterEvent*) override;
    void dropEvent(QDropEvent*) override;

private:
    void rebuild();
    void loadSample(const QString& path);
    void updateSlices();
    void fillPatternWithSlices();
    QWidget* m_content = nullptr;
    QVBoxLayout* m_layout;
    ParamPanel* m_params = nullptr;
    WaveformView* m_wave = nullptr;
    int m_channel = -1;
};

} // namespace halfstar
