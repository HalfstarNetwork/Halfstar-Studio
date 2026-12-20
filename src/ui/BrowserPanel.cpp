#include "BrowserPanel.h"
#include "core/App.h"
#include "core/PluginManager.h"
#include <QMap>
#include <QStandardItemModel>
#include "vst/PluginHost.h"

#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTreeView>
#include <QVBoxLayout>

namespace halfstar {

static bool isAudio(const QString& path) {
    static const QStringList ext = { "wav", "mp3", "flac", "ogg", "aif", "aiff" };
    return ext.contains(QFileInfo(path).suffix().toLower());
}

int BrowserPanel::addSampleChannel(const QString& path) {
    auto& a = App::get();
    int id = 0;
    {
        auto g = a.project().lock();
        Channel& c = a.project().addChannel(InstrumentType::Sampler, QFileInfo(path).completeBaseName());
        c.samplePath = path;
        id = c.id;
    }
    a.notifyChanged(true);
    a.selectChannel(id);
    a.commit(QStringLiteral("Add \"%1\"").arg(QFileInfo(path).completeBaseName()));
    return id;
}

int BrowserPanel::addPluginChannel(const QString& path, const QString& name) {
    auto& a = App::get();
    int id = 0;
    {
        auto g = a.project().lock();
        Channel& c = a.project().addChannel(InstrumentType::Vst3, name);
        c.pluginPath = path;
        c.pluginName = name;
        id = c.id;
    }
    a.notifyChanged(true);
    a.selectChannel(id);
    a.commit(QStringLiteral("Add plugin %1").arg(name));
    if (!a.engine().channelPlugin(id))
        QMessageBox::warning(nullptr, QStringLiteral("Plugin"), a.engine().lastError());
    return id;
}

BrowserPanel::BrowserPanel(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(6, 6, 6, 6);
    auto* tabs = new QTabWidget(this);
    root->addWidget(tabs);

    // --- Sons ---
    auto* sounds = new QWidget;
    auto* sl = new QVBoxLayout(sounds);
    sl->setContentsMargins(0, 6, 0, 0);
    m_places = new QComboBox(sounds);
    auto add = [this](const QString& name, const QString& path) { if (!path.isEmpty()) m_places->addItem(name, path); };
    // Sound libraries (content plugins), grouped by kind, with their genres
    {
        QMap<QString, QList<const PluginDescriptor*>> groups;
        for (const auto* lib : PluginManager::instance().providers(QStringLiteral("sounds")))
            groups[lib->soundCategory.isEmpty() ? QStringLiteral("Sound libraries") : lib->soundCategory] << lib;
        for (auto it = groups.begin(); it != groups.end(); ++it) {
            m_places->addItem(it.key().toUpper());
            auto* model = qobject_cast<QStandardItemModel*>(m_places->model());
            if (model) {
                auto* header = model->item(m_places->count() - 1);
                header->setFlags(Qt::NoItemFlags);
                QFont f = header->font(); f.setBold(true); f.setPointSizeF(f.pointSizeF() * 0.85); header->setFont(f);
            }
            for (const auto* lib : it.value()) {
                const QString genres = lib->genres.mid(0, 3).join(QStringLiteral(", "));
                add(QStringLiteral("   %1%2").arg(lib->friendlyName, genres.isEmpty() ? QString() : QStringLiteral("  ·  ") + genres),
                    lib->contentDir(QStringLiteral("Sounds")));
            }
        }
        if (m_places->count()) m_places->insertSeparator(m_places->count());
    }
    add(QStringLiteral("My recordings"), App::get().engine().recordingsDir());
    add(QStringLiteral("Music"), QStandardPaths::writableLocation(QStandardPaths::MusicLocation));
    add(QStringLiteral("Downloads"), QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
    add(QStringLiteral("Documents"), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
    add(QStringLiteral("Desktop"), QStandardPaths::writableLocation(QStandardPaths::DesktopLocation));
    const QString custom = QSettings().value("browser/custom").toString();
    if (!custom.isEmpty()) add(QFileInfo(custom).fileName(), custom);
    m_places->addItem(QStringLiteral("Choose a folder…"), QString());
    sl->addWidget(m_places);

    m_model = new QFileSystemModel(this);
    m_model->setNameFilters({ "*.wav", "*.mp3", "*.flac", "*.ogg", "*.aif", "*.aiff" });
    m_model->setNameFilterDisables(false);
    m_model->setReadOnly(true);
    m_tree = new QTreeView(sounds);
    m_tree->setModel(m_model);
    m_tree->setHeaderHidden(true);
    for (int c = 1; c < 4; ++c) m_tree->hideColumn(c);
    m_tree->setDragEnabled(true);
    m_tree->setDragDropMode(QAbstractItemView::DragOnly);
    m_tree->setAnimated(true);
    m_tree->setToolTip(QStringLiteral("Click: preview · Double-click: add to the sequencer · Drag to the Arrangement: audio clip"));
    sl->addWidget(m_tree, 1);
    auto* hint = new QLabel(QStringLiteral("Click to preview · Double-click to add\nDrag a sound onto the Sequencer or the Arrangement"), sounds);
    hint->setProperty("dim", true);
    hint->setWordWrap(true);
    sl->addWidget(hint);
    tabs->addTab(sounds, QStringLiteral("Sounds"));

    connect(m_places, &QComboBox::activated, this, [this](int i) {
        QString path = m_places->itemData(i).toString();
        if (path.isEmpty()) {
            path = QFileDialog::getExistingDirectory(this, QStringLiteral("Sample folder"));
            if (path.isEmpty()) return;
            QSettings().setValue("browser/custom", path);
            m_places->insertItem(m_places->count() - 1, QFileInfo(path).fileName(), path);
            m_places->setCurrentIndex(m_places->count() - 2);
        }
        setRoot(path);
    });
    connect(m_tree, &QTreeView::clicked, this, [this](const QModelIndex& idx) {
        const QString p = m_model->filePath(idx);
        if (isAudio(p)) App::get().engine().previewSample(p);
    });
    connect(m_tree, &QTreeView::doubleClicked, this, [this](const QModelIndex& idx) {
        const QString p = m_model->filePath(idx);
        if (isAudio(p)) addSampleChannel(p);
    });
    // Start in the first sound library
    for (int i = 0; i < m_places->count(); ++i)
        if (!m_places->itemData(i).toString().isEmpty()) { m_places->setCurrentIndex(i); setRoot(m_places->itemData(i).toString()); break; }

    // --- Plugins ---
    auto* plugs = new QWidget;
    auto* pl = new QVBoxLayout(plugs);
    pl->setContentsMargins(0, 6, 0, 0);
    auto* scan = new QPushButton(QStringLiteral("Scan VST3 plugins"), plugs);
    pl->addWidget(scan);
    m_plugins = new QListWidget(plugs);
    m_plugins->setToolTip(QStringLiteral("Double-click an instrument to add a channel. Effects are added from the Mixer."));
    pl->addWidget(m_plugins, 1);
    auto* ph = new QLabel(PluginHost::available()
        ? QStringLiteral("Folders: %1").arg(PluginHost::searchPaths().join(", "))
        : QStringLiteral("VST3 support is disabled in this build."), plugs);
    ph->setProperty("dim", true);
    ph->setWordWrap(true);
    pl->addWidget(ph);
    tabs->addTab(plugs, QStringLiteral("Plugins"));
    connect(scan, &QPushButton::clicked, this, &BrowserPanel::scanPlugins);
    connect(m_plugins, &QListWidget::itemDoubleClicked, this, [](QListWidgetItem* it) {
        if (it->data(Qt::UserRole + 1).toBool())
            addPluginChannel(it->data(Qt::UserRole).toString(), it->data(Qt::UserRole + 2).toString());
    });
}

void BrowserPanel::setRoot(const QString& path) {
    m_tree->setRootIndex(m_model->setRootPath(path));
}

void BrowserPanel::scanPlugins() {
    m_plugins->clear();
    setCursor(Qt::WaitCursor);
    const auto list = PluginHost::scan();
    unsetCursor();
    for (auto& d : list) {
        auto* it = new QListWidgetItem(QStringLiteral("%1  ·  %2").arg(d.instrument ? QStringLiteral("Instrument") : QStringLiteral("Effect"), d.name));
        it->setToolTip(d.vendor + "\n" + d.path);
        it->setData(Qt::UserRole, d.path);
        it->setData(Qt::UserRole + 1, d.instrument);
        it->setData(Qt::UserRole + 2, d.name);
        m_plugins->addItem(it);
    }
    if (list.isEmpty()) m_plugins->addItem(QStringLiteral("No VST3 plugin found."));
}

} // namespace halfstar
