#pragma once
// Tools › Plugins: lists the built-in and installed plugins by category and lets
// the user turn them on or off (applied at the next start).
#include <QDialog>

class QLineEdit;
class QListWidget;
class QVBoxLayout;
class QWidget;
class QFrame;

namespace halfstar {

class PluginsDialog : public QDialog {
    Q_OBJECT
public:
    explicit PluginsDialog(QWidget* parent = nullptr);

signals:
    void restartRequested();

private:
    void rebuild();
    QListWidget* m_categories;
    QLineEdit* m_search;
    QWidget* m_listHost;
    QVBoxLayout* m_list;
    QFrame* m_banner;
};

} // namespace halfstar
