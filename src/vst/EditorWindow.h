#pragma once
// Where the editor of a plugin is drawn: a window of its own, or a place in the Instrument window. The
// plugin draws by itself, in a window of the system that is given to it
#include <QWidget>

namespace halfstar {

class EditorWindow : public QWidget {
public:
    explicit EditorWindow(const QString& title);

    bool open();                        // in its own window; false: it has nothing to show
    bool openIn(QWidget* place);        // at the top left of place
    // As large as it can be in this room, with its own proportions. Does nothing for a plugin that has one size
    void fill(QSize room) { if (isInside() && room.width() > 50 && room.height() > 50) grow(room); }
    void closeEditor();                 // the plugin forgets it. Always called before the plugin goes
    bool isOpen() const { return m_open; }
    bool isInside() const { return m_open && parentWidget(); }

protected:
    // The window is there, with its size: the plugin draws in it from now on
    virtual bool attach() = 0;
    virtual void detach() = 0;
    virtual void fitToPlugin() = 0;
    virtual void grow(QSize room) { (void)room; }
    void closeEvent(QCloseEvent* e) override;

private:
    bool start();
    bool m_open = false;
    bool m_placed = false;      // its own window has a place on the screen
};

} // namespace halfstar
