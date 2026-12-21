#pragma once
// Custom title bar (IntelliJ style): logo, menus, project name, transport,
// search and settings, and the window buttons. Moving, snapping and
// double-click-to-maximize are handled natively by QWindowKit.
#include <QWidget>
#include <QToolButton>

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
    QWidget* logoButton() const { return m_logo; }
    QWidget* minimizeButton() const { return m_min; }
    QWidget* maximizeButton() const { return m_max; }
    QWidget* closeButton() const { return m_close; }
    QList<QWidget*> interactiveWidgets() const;

signals:
    void searchRequested();
    void settingsRequested();
    void homeRequested();
    void newProjectRequested();
    void projectInfoRequested();
    void openProjectRequested(const QString& path);

protected:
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
    QToolButton* m_min = nullptr;
    QToolButton* m_close = nullptr;
    QWidget* m_logo = nullptr;
};

} // namespace halfstar
