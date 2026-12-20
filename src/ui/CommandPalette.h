#pragma once
// Ctrl+K: type to find and run any command (menus, panels, tools, settings).
#include <QDialog>
#include <QList>
#include <functional>

class QLineEdit;
class QListWidget;

namespace halfstar {

struct Command {
    QString title;
    QString category;
    QString shortcut;
    std::function<void()> run;
};

class CommandPalette : public QDialog {
    Q_OBJECT
public:
    CommandPalette(const QList<Command>& commands, QWidget* parent);

protected:
    bool eventFilter(QObject* o, QEvent* e) override;
    void paintEvent(QPaintEvent*) override;

private:
    void filter(const QString& text);
    void runCurrent();
    QList<Command> m_commands;
    QLineEdit* m_search;
    QListWidget* m_list;
};

} // namespace halfstar
