#pragma once
#include <QWidget>

class QComboBox;
class QFileSystemModel;
class QListWidget;
class QTreeView;

namespace halfstar {

// Navigateur de sons (pré-écoute, glisser-déposer) et de plugins VST3
class BrowserPanel : public QWidget {
    Q_OBJECT
public:
    explicit BrowserPanel(QWidget* parent = nullptr);

    // Ajoute un sample comme nouveau canal dans le séquenceur
    static int addSampleChannel(const QString& path);
    // Ajoute un instrument VST3 comme nouveau canal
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
