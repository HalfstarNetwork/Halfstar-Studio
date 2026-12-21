#pragma once
#include <QDialog>
#include <functional>

class QListWidget;
class QStackedWidget;

namespace halfstar {

// Preferences: general, audio device, appearance, folders, MIDI
class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit SettingsDialog(QWidget* parent = nullptr);
    void showPage(int index);
    // Extra pages registered by other modules (e.g. MIDI)
    static void registerPage(const QString& name, std::function<QWidget*()> factory);

private:
    QWidget* generalPage();
    QWidget* audioPage();
    QWidget* appearancePage();
    QWidget* editingPage();
    QWidget* foldersPage();
    void addPage(const QString& name, QWidget* page);
    QListWidget* m_nav;
    QStackedWidget* m_pages;
};

} // namespace halfstar
