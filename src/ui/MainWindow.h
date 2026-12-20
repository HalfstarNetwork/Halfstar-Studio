#pragma once
#include <QMainWindow>
#include <QSet>
#include "CommandPalette.h"

#include "Icons.h"

namespace ads { class CDockManager; class CDockWidget; class CDockAreaWidget; }

namespace halfstar {

class HomePage;
class TitleBar;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow();
    ~MainWindow() override;
    bool openFile(const QString& path);
    void addCommand(const Command& c) { m_extraCommands.append(c); }
    void showHome();
    void showPanel(const QString& objectName);

signals:
    void firstShown();
    void homeRequested();

protected:
    void closeEvent(QCloseEvent*) override;
    void showEvent(QShowEvent*) override;
    void resizeEvent(QResizeEvent*) override;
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
    void showProjectInfo();
    void showVersions();
    ads::CDockWidget* addPanel(QWidget* w, const QString& title, const QString& objectName, Icons::Id icon);
    void openInstrument(int trackId);
    Qt::Edges edgesAt(const QPoint& globalPos) const;
    TitleBar* m_titleBar = nullptr;
    ads::CDockWidget* m_pianoRoll = nullptr;
    ads::CDockAreaWidget* m_mainArea = nullptr;
    bool m_edgeCursor = false;

    ads::CDockManager* m_docks = nullptr;
    QList<ads::CDockWidget*> m_panels;
    QByteArray m_defaultState;
    QSet<int> m_heldKeys;
    QList<Command> m_extraCommands;
    bool m_firstShow = true;
    HomePage* m_home = nullptr;
};

} // namespace halfstar
