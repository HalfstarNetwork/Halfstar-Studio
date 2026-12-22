#include "EditorWindow.h"

#include <QApplication>
#include <QCloseEvent>
#include <QScreen>
#include <algorithm>
#include <utility>

namespace halfstar {

EditorWindow::EditorWindow(const QString& title) : QWidget(nullptr, Qt::Window) {
    setWindowTitle(title + QStringLiteral(" — Halfstar Studio"));
    setAttribute(Qt::WA_NativeWindow);
    setAttribute(Qt::WA_DeleteOnClose, false);
}

bool EditorWindow::start() {
    fitToPlugin();
    show();     // it is attached to a window that is there
    m_open = attach();
    if (!m_open) hide(); else fitToPlugin();        // many only know their size now
    return m_open;
}

bool EditorWindow::open() {
    if (parentWidget()) { closeEditor(); setParent(nullptr, Qt::Window); m_placed = false; }
    if (!m_open && !start()) return false;
    if (!std::exchange(m_placed, true)) {       // in the middle of the screen, where its title can be seen
        const QRect room = (QApplication::activeWindow() ? QApplication::activeWindow()->screen() : screen())->availableGeometry();
        move(room.topLeft() + QPoint(std::max(0, (room.width() - width()) / 2), std::max(40, (room.height() - height()) / 2)));
    }
    if (isMinimized()) showNormal(); else show();
    raise();
    activateWindow();
    return true;
}

bool EditorWindow::openIn(QWidget* place) {
    if (m_open && parentWidget() == place) return true;
    closeEditor();
    hide();
    setParent(place, Qt::Widget);
    move(0, 0);
    return start();
}

void EditorWindow::closeEditor() { if (std::exchange(m_open, false)) detach(); }

void EditorWindow::closeEvent(QCloseEvent* e) {
    closeEditor();
    QWidget::closeEvent(e);
}

} // namespace halfstar
