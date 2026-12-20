#pragma once
#include <QWidget>

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QToolButton;

namespace halfstar {

// Barre de transport en haut de la fenêtre : lecture, tempo, mode, pattern courant
class TransportBar : public QWidget {
    Q_OBJECT
public:
    explicit TransportBar(QWidget* parent = nullptr);
    void refresh();

private:
    void rebuildPatterns();
    void applyStyle();
    QToolButton* m_play;
    QToolButton* m_stop;
    QToolButton* m_rec;
    QToolButton* m_modePattern;
    QToolButton* m_modeSong;
    QToolButton* m_metro;
    QComboBox* m_patterns;
    QDoubleSpinBox* m_bpm;
    QLabel* m_position;
    QLabel* m_logo;
};

} // namespace halfstar
