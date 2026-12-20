#pragma once
#include <QWidget>

class QComboBox;
class QFileSystemModel;
class QListWidget;
class QTreeView;

namespace halfstar {

// Sound browser (preview, drag and drop) and VST3 plugin list
class BrowserPanel : public QWidget {
    Q_OBJECT
public:
    explicit BrowserPanel(QWidget* parent = nullptr);

    static bool isAudio(const QString& path);
    // Adds a sample as a new sequencer channel
    static int addSampleChannel(const QString& path);
    // Adds a VST3 instrument as a new channel
    static int addPluginChannel(const QString& path, const QString& name);

private:
    void setRoot(const QString& path);
    void scanPlugins();
    QComboBox* m_places;
    QFileSystemModel* m_model;
    QTreeView* m_tree;
    QListWidget* m_plugins;
};

} // namespace halfstar
