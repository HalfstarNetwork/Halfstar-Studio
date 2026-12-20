#pragma once
#include <QWidget>

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QToolButton;

namespace halfstar {

// Unified top bar: brand, transport "display" capsule, mode switch, pattern,
// search (command palette), settings and output meter.
class TransportBar : public QWidget {
    Q_OBJECT
public:
    explicit TransportBar(QWidget* parent = nullptr);
    void refresh();

signals:
    void searchRequested();
    void settingsRequested();
    void homeRequested();

protected:
    void paintEvent(QPaintEvent*) override;

private:
    void rebuildPatterns();
    void applyStyle();
    QToolButton* m_play;
    QToolButton* m_stop;
    QToolButton* m_rec;
    QToolButton* m_metro;
    QToolButton* m_modePattern;
    QToolButton* m_modeSong;
    QComboBox* m_patterns;
    QDoubleSpinBox* m_bpm;
    QLabel* m_position;
    QLabel* m_time;
    QLabel* m_logo;
    QWidget* m_capsule;
};

} // namespace halfstar
