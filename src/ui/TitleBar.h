#pragma once
// Custom title bar (IntelliJ style): logo, menus, project name, transport,
// search and settings, and the window buttons. Dragging it moves the window,
// double-clicking maximizes.
#include <QWidget>

class QDoubleSpinBox;
class QLabel;
class QMenuBar;
class QToolButton;

namespace halfstar {

class TitleBar : public QWidget {
    Q_OBJECT
public:
    explicit TitleBar(QWidget* window);
    QMenuBar* menuBar() const { return m_menu; }
    void setProjectTitle(const QString& title);
    void refreshTransport();

signals:
    void searchRequested();
    void settingsRequested();
    void homeRequested();
    void newProjectRequested();
    void projectInfoRequested();
    void openProjectRequested(const QString& path);

protected:
    void mousePressEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    bool eventFilter(QObject* o, QEvent* e) override;

private:
    void updateMaximizeButton();
    QWidget* m_window;
    QMenuBar* m_menu;
    QToolButton* m_project;
    QToolButton* m_play;
    QToolButton* m_rec;
    QToolButton* m_metro;
    QToolButton* m_loop;
    QDoubleSpinBox* m_bpm;
    QLabel* m_position;
    QToolButton* m_max;
};

} // namespace halfstar
