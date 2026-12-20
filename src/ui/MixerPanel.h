#pragma once
#include <QWidget>

class QHBoxLayout;
class QLabel;
class QListWidget;
class QScrollArea;
class QVBoxLayout;

namespace halfstar {

class ParamPanel;

// Mixer: channel strips (volume, pan, mute, solo, meter) + effects of the selected track
class MixerPanel : public QWidget {
    Q_OBJECT
public:
    explicit MixerPanel(QWidget* parent = nullptr);

private:
    void rebuildStrips();
    void rebuildEffects();
    void showEffect(int uid);
    void rebuildRouting();
    QWidget* makeStrip(int track);

    QScrollArea* m_scroll;
    QWidget* m_stripsHost;
    QHBoxLayout* m_strips;
    QLabel* m_fxTitle;
    QListWidget* m_fxList;
    QWidget* m_routing = nullptr;
    QVBoxLayout* m_routingLayout = nullptr;
    QWidget* m_fxEditorHost;
    QVBoxLayout* m_fxEditorLayout;
    ParamPanel* m_fxEditor = nullptr;
    int m_shownEffect = -1;
    int m_stripCount = 0;
};

} // namespace halfstar
