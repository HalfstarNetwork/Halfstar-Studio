#pragma once
#include <QWidget>

class QVBoxLayout;
class QFrame;
class QHBoxLayout;

namespace halfstar {

class ParamPanel;
class WaveformView;

// Settings of one instrument track (sampler, 808, synth, VST3), shown in its own tab
class InstrumentEditor : public QWidget {
    Q_OBJECT
public:
    explicit InstrumentEditor(int trackId, QWidget* parent = nullptr);
    int trackId() const { return m_channel; }

signals:
    void trackRemoved();
    void titleChanged(const QString& title);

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
    QFrame* m_header = nullptr;
    QHBoxLayout* m_headerLayout = nullptr;
    ParamPanel* m_params = nullptr;
    WaveformView* m_wave = nullptr;
    int m_channel = -1; // track id
    int m_type = -1;
};

} // namespace halfstar
