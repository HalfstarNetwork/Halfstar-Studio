#pragma once
#include <QMainWindow>
#include <QSet>
#include "CommandPalette.h"

namespace ads { class CDockManager; class CDockWidget; }

namespace halfstar {

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow();
    ~MainWindow() override;
    bool openFile(const QString& path);
    void addCommand(const Command& c) { m_extraCommands.append(c); }

signals:
    void firstShown();
    void homeRequested();

protected:
    void closeEvent(QCloseEvent*) override;
    void showEvent(QShowEvent*) override;
    bool eventFilter(QObject* obj, QEvent* ev) override;

private:
    void buildMenus();
    void buildDocks();
    void resetLayout();
    void updateTitle();
    bool maybeSave();
    bool save(bool saveAs);
    void showShortcuts();
    void showAbout();
    void showCommandPalette();
    void showSettings();
    void showHome();
    ads::CDockWidget* addPanel(QWidget* w, const QString& title, const QString& objectName);

    ads::CDockManager* m_docks = nullptr;
    QList<ads::CDockWidget*> m_panels;
    QByteArray m_defaultState;
    QSet<int> m_heldKeys;
    QList<Command> m_extraCommands;
    bool m_firstShow = true;
};

} // namespace halfstar
