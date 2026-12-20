#include "PluginsDialog.h"
#include "Icons.h"
#include "Theme.h"
#include "core/PluginManager.h"

#include <QCheckBox>
#include <QDesktopServices>
#include <QDir>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QScrollArea>
#include <QUrl>
#include <QVBoxLayout>

namespace halfstar {

static QColor categoryTint(const QString& c) {
    if (c == QStringLiteral("Instruments")) return QColor("#ff5f8f");
    if (c == QStringLiteral("Effects")) return QColor("#9a6bff");
    if (c == QStringLiteral("Tools")) return QColor("#ffb72b");
    if (c == QStringLiteral("Content")) return QColor("#5fd0a0");
    return QColor("#8a8590");
}

static QString typeLabel(const PluginDescriptor& d) {
    if (d.type == QStringLiteral("VST3")) return QStringLiteral("VST3");
    if (d.type == QStringLiteral("Module")) return QStringLiteral("Module");
    if (d.provides.contains(QStringLiteral("sounds"))) return QStringLiteral("Sound library");
    if (d.provides.contains(QStringLiteral("presets"))) return QStringLiteral("Preset bank");
    return QStringLiteral("Content");
}

PluginsDialog::PluginsDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(QStringLiteral("Plugins"));
    resize(900, 620);
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Restart banner
    m_banner = new QFrame(this);
    m_banner->setProperty("card", true);
    m_banner->setStyleSheet(QStringLiteral("QFrame{background:%1;border:none;border-radius:0;}").arg([] { QColor c = Theme::c().accent; c.setAlpha(40); return c.name(QColor::HexArgb); }()));
    auto* bl = new QHBoxLayout(m_banner);
    bl->setContentsMargins(16, 8, 16, 8);
    auto* bt = new QLabel(QStringLiteral("Restart Halfstar Studio to apply your plugin changes."), m_banner);
    bl->addWidget(bt, 1);
    auto* restart = new QPushButton(QStringLiteral("Restart now"), m_banner);
    restart->setProperty("primary", true);
    connect(restart, &QPushButton::clicked, this, [this] { emit restartRequested(); accept(); });
    bl->addWidget(restart);
    m_banner->setVisible(PluginManager::instance().restartRequired());
    root->addWidget(m_banner);

    auto* body = new QHBoxLayout;
    body->setContentsMargins(16, 16, 16, 12);
    body->setSpacing(14);
    root->addLayout(body, 1);

    // Categories
    m_categories = new QListWidget(this);
    m_categories->setFixedWidth(180);
    m_categories->setFrameShape(QFrame::NoFrame);
    QStringList cats = { QStringLiteral("All plugins") };
    for (const auto& p : PluginManager::instance().plugins())
        if (!cats.contains(p.category)) cats << p.category;
    cats << QStringLiteral("Installed by you");
    m_categories->addItems(cats);
    m_categories->setCurrentRow(0);
    body->addWidget(m_categories);

    auto* right = new QVBoxLayout;
    right->setSpacing(10);
    auto* top = new QHBoxLayout;
    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(QStringLiteral("Search plugins"));
    m_search->setProperty("search", true);
    top->addWidget(m_search, 1);
    auto* folder = new QPushButton(Icons::get(Icons::Id::Folder), QStringLiteral("Your plugins folder"), this);
    folder->setToolTip(QStringLiteral("Drop sound libraries and preset banks (folders with a .hsplugin file) here."));
    connect(folder, &QPushButton::clicked, this, [] {
        QDir().mkpath(PluginManager::userPluginsDir());
        QDesktopServices::openUrl(QUrl::fromLocalFile(PluginManager::userPluginsDir()));
    });
    top->addWidget(folder);
    right->addLayout(top);

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_listHost = new QWidget(scroll);
    m_list = new QVBoxLayout(m_listHost);
    m_list->setContentsMargins(0, 0, 6, 0);
    m_list->setSpacing(8);
    scroll->setWidget(m_listHost);
    right->addWidget(scroll, 1);
    body->addLayout(right, 1);

    auto* foot = new QHBoxLayout;
    foot->setContentsMargins(16, 0, 16, 14);
    auto* note = new QLabel(QStringLiteral("Built-in instruments and effects are standard VST3 plugins: you can also use them in other music software."), this);
    note->setProperty("hint", true);
    note->setWordWrap(true);
    foot->addWidget(note, 1);
    auto* close = new QPushButton(QStringLiteral("Close"), this);
    connect(close, &QPushButton::clicked, this, &QDialog::accept);
    foot->addWidget(close);
    root->addLayout(foot);

    connect(m_categories, &QListWidget::currentRowChanged, this, &PluginsDialog::rebuild);
    connect(m_search, &QLineEdit::textChanged, this, &PluginsDialog::rebuild);
    rebuild();
}

void PluginsDialog::rebuild() {
    while (QLayoutItem* it = m_list->takeAt(0)) {
        if (it->widget()) it->widget()->deleteLater();
        delete it;
    }
    auto& pm = PluginManager::instance();
    const QString cat = m_categories->currentItem() ? m_categories->currentItem()->text() : QString();
    const QString q = m_search->text().trimmed();
    int shown = 0;
    for (const auto& d : pm.plugins()) {
        if (cat == QStringLiteral("Installed by you") ? d.builtIn : (cat != QStringLiteral("All plugins") && d.category != cat)) continue;
        if (!q.isEmpty() && !d.friendlyName.contains(q, Qt::CaseInsensitive) && !d.description.contains(q, Qt::CaseInsensitive) &&
            !d.genres.join(' ').contains(q, Qt::CaseInsensitive))
            continue;
        ++shown;
        auto* card = new QFrame(m_listHost);
        card->setProperty("card", true);
        auto* l = new QHBoxLayout(card);
        l->setContentsMargins(14, 12, 14, 12);
        l->setSpacing(14);

        // Tile with the plugin's initial
        const QColor tint = categoryTint(d.category);
        auto* tile = new QLabel(d.friendlyName.left(1).toUpper(), card);
        tile->setFixedSize(44, 44);
        tile->setAlignment(Qt::AlignCenter);
        tile->setStyleSheet(QStringLiteral("QLabel{border-radius:10px;font-size:15pt;font-weight:600;color:%1;"
                                           "background:qlineargradient(x1:0,y1:0,x2:1,y2:1,stop:0 %2,stop:1 %3);}")
                                .arg(tint.name(), QColor(tint.red(), tint.green(), tint.blue(), 60).name(QColor::HexArgb),
                                     QColor(tint.red(), tint.green(), tint.blue(), 20).name(QColor::HexArgb)));
        l->addWidget(tile, 0, Qt::AlignTop);

        auto* text = new QVBoxLayout;
        text->setSpacing(3);
        auto* head = new QHBoxLayout;
        head->setSpacing(8);
        auto* name = new QLabel(d.friendlyName, card);
        name->setFont(Theme::uiFont(10.5, QFont::DemiBold));
        head->addWidget(name);
        auto* meta = new QLabel(QStringLiteral("%1 · %2%3").arg(typeLabel(d), d.version.isEmpty() ? QStringLiteral("—") : d.version,
                                                                 d.builtIn ? QStringLiteral(" · Built-in") : QString()), card);
        meta->setProperty("hint", true);
        head->addWidget(meta);
        head->addStretch(1);
        text->addLayout(head);
        auto* desc = new QLabel(d.description, card);
        desc->setWordWrap(true);
        desc->setMinimumWidth(120);
        text->addWidget(desc);
        QStringList extra;
        if (!d.genres.isEmpty() && d.genres != QStringList { QStringLiteral("All") })
            extra << QStringLiteral("Genres: ") + d.genres.join(QStringLiteral(", "));
        if (!d.createdBy.isEmpty()) extra << QStringLiteral("By ") + d.createdBy;
        if (d.type == QStringLiteral("VST3") && !QFileInfo::exists(d.binaryPath())) extra << QStringLiteral("Binary missing");
        if (!extra.isEmpty()) {
            auto* ex = new QLabel(extra.join(QStringLiteral("   ·   ")), card);
            ex->setProperty("hint", true);
            ex->setWordWrap(true);
            text->addWidget(ex);
        }
        l->addLayout(text, 1);

        auto* side = new QVBoxLayout;
        auto* enabled = new QCheckBox(QStringLiteral("Enabled"), card);
        enabled->setChecked(pm.isEnabledSetting(d.name));
        const QString pluginName = d.name;
        connect(enabled, &QCheckBox::toggled, this, [this, pluginName](bool on) {
            PluginManager::instance().setEnabled(pluginName, on);
            m_banner->setVisible(PluginManager::instance().restartRequired());
        });
        side->addWidget(enabled, 0, Qt::AlignRight);
        auto* show = new QPushButton(QStringLiteral("Show files"), card);
        show->setProperty("flat", true);
        const QString dir = d.dir;
        connect(show, &QPushButton::clicked, this, [dir] { QDesktopServices::openUrl(QUrl::fromLocalFile(dir)); });
        side->addWidget(show, 0, Qt::AlignRight);
        side->addStretch(1);
        l->addLayout(side);
        m_list->addWidget(card);
    }
    if (!shown) {
        auto* none = new QLabel(cat == QStringLiteral("Installed by you")
                                    ? QStringLiteral("No plugin installed yet. Put sound libraries or preset banks in your plugins folder.")
                                    : QStringLiteral("No plugin found."), m_listHost);
        none->setProperty("hint", true);
        none->setWordWrap(true);
        m_list->addWidget(none);
    }
    m_list->addStretch(1);
}

} // namespace halfstar
