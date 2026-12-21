#include "ProjectBrowser.h"
#include "core/Extensions.h"
#include <QButtonGroup>
#include <QScrollArea>
#include "Icons.h"
#include "Theme.h"
#include "core/App.h"
#include "core/ProjectStore.h"

#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QLocale>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStyledItemDelegate>
#include <QUrl>
#include <QVBoxLayout>
#include <QStackedWidget>
#include <QIcon>

namespace halfstar {

namespace {

enum Role { PathRole = Qt::UserRole + 1, TitleRole, MetaRole, TagsRole, ColorRole, WhenRole, AutosaveRole, ModifiedRole, BpmRole };

QString relativeTime(const QDateTime& t) {
    const qint64 s = t.secsTo(QDateTime::currentDateTime());
    if (s < 60) return QStringLiteral("just now");
    if (s < 3600) return QStringLiteral("%1 min ago").arg(s / 60);
    if (s < 86400) return QStringLiteral("%1 h ago").arg(s / 3600);
    if (s < 7 * 86400) return QStringLiteral("%1 d ago").arg(s / 86400);
    return QLocale().toString(t.date(), QLocale::ShortFormat);
}

// A project row, like the recent projects list of an IDE: initials badge, name, details, date
class RowDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem& opt, const QModelIndex&) const override { return { opt.rect.width(), 48 }; }
    void paint(QPainter* p, const QStyleOptionViewItem& opt, const QModelIndex& idx) const override {
        const auto& t = Theme::c();
        p->save();
        const QRect r = opt.rect;
        const bool hover = opt.state & QStyle::State_MouseOver;
        const bool sel = opt.state & QStyle::State_Selected;
        if (sel) p->fillRect(r, t.dark ? QColor("#2e436e") : QColor("#d4e2ff"));
        else if (hover) p->fillRect(r, t.hover);

        // Badge: two letters on the project's colour
        const QString title = idx.data(TitleRole).toString();
        const uint hsh = qHash(idx.data(PathRole).toString());
        const QColor c = Project::paletteColor(int(hsh % 12));
        QString initials;
        for (const QString& w : title.split(' ', Qt::SkipEmptyParts)) { initials += w.at(0).toUpper(); if (initials.size() == 2) break; }
        if (initials.isEmpty()) initials = QStringLiteral("?");
        p->setRenderHint(QPainter::Antialiasing);
        const QRectF badge(r.left() + 14, r.center().y() - 14, 28, 28);
        p->setPen(Qt::NoPen);
        p->setBrush(c);
        p->drawRoundedRect(badge, 6, 6);
        p->setPen(QColor(255, 255, 255));
        p->setFont(Theme::uiFont(9, QFont::DemiBold));
        p->drawText(badge, Qt::AlignCenter, initials);
        p->setRenderHint(QPainter::Antialiasing, false);

        // Right: when
        const QString when = relativeTime(idx.data(ModifiedRole).toDateTime());
        p->setFont(Theme::uiFont(8.5));
        const int whenW = p->fontMetrics().horizontalAdvance(when) + 16;
        p->setPen(t.textDim);
        p->drawText(QRect(r.right() - whenW, r.top(), whenW - 12, r.height()), Qt::AlignVCenter | Qt::AlignRight, when);

        // Name + tags, details below
        const int x = r.left() + 54;
        const int textW = r.width() - 54 - whenW - 8;
        p->setFont(Theme::uiFont(9.5, QFont::DemiBold));
        p->setPen(t.text);
        const QString name = p->fontMetrics().elidedText(title, Qt::ElideRight, textW);
        p->drawText(QRect(x, r.top() + 7, textW, 18), Qt::AlignLeft | Qt::AlignVCenter, name);
        int tx = x + p->fontMetrics().horizontalAdvance(name) + 8;
        p->setFont(Theme::uiFont(7.5, QFont::DemiBold));
        if (idx.data(AutosaveRole).toBool()) {
            const QString s = QStringLiteral("Unsaved work");
            const int w = p->fontMetrics().horizontalAdvance(s) + 10;
            p->setPen(QColor(0xe5, 0xa7, 0x2b));
            p->drawText(QRect(tx, r.top() + 7, w, 18), Qt::AlignVCenter | Qt::AlignLeft, s);
            tx += w;
        }
        for (const QString& tag : idx.data(TagsRole).toStringList()) {
            const int w = p->fontMetrics().horizontalAdvance(tag) + 10;
            if (tx + w > x + textW) break;
            const QRect chip(tx, r.top() + 9, w, 15);
            p->fillRect(chip, t.dark ? QColor(255, 255, 255, 18) : QColor(0, 0, 0, 12));
            p->setPen(t.textDim);
            p->drawText(chip, Qt::AlignCenter, tag);
            tx += w + 4;
        }
        p->setFont(Theme::uiFont(8.5));
        p->setPen(t.textDim);
        const QString details = idx.data(MetaRole).toString() + QStringLiteral("   ") +
                                QDir::toNativeSeparators(QFileInfo(idx.data(PathRole).toString()).absolutePath());
        p->drawText(QRect(x, r.top() + 25, textW, 16), Qt::AlignLeft | Qt::AlignVCenter,
                    p->fontMetrics().elidedText(details, Qt::ElideMiddle, textW));
        p->restore();
    }
};

// A template row in the "New project" page
class TemplateDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem& opt, const QModelIndex&) const override { return { opt.rect.width(), 52 }; }
    void paint(QPainter* p, const QStyleOptionViewItem& opt, const QModelIndex& idx) const override {
        const auto& t = Theme::c();
        p->save();
        const QRect r = opt.rect;
        if (opt.state & QStyle::State_Selected) p->fillRect(r, t.dark ? QColor("#2e436e") : QColor("#d4e2ff"));
        else if (opt.state & QStyle::State_MouseOver) p->fillRect(r, t.hover);
        const int x = r.left() + 16, w = r.width() - 32;
        p->setFont(Theme::uiFont(9.5, QFont::DemiBold));
        p->setPen(t.text);
        const QString name = idx.data(TitleRole).toString();
        p->drawText(QRect(x, r.top() + 8, w, 18), Qt::AlignLeft | Qt::AlignVCenter, name);
        const QString genre = idx.data(MetaRole).toString();
        if (!genre.isEmpty()) {
            const int nx = x + p->fontMetrics().horizontalAdvance(name) + 8;
            p->setFont(Theme::uiFont(8));
            p->setPen(t.textDim);
            p->drawText(QRect(nx, r.top() + 8, w, 18), Qt::AlignLeft | Qt::AlignVCenter, genre);
        }
        p->setFont(Theme::uiFont(8.5));
        p->setPen(t.textDim);
        p->drawText(QRect(x, r.top() + 27, w, 16), Qt::AlignLeft | Qt::AlignVCenter,
                    p->fontMetrics().elidedText(idx.data(Qt::ToolTipRole).toString(), Qt::ElideRight, w));
        p->restore();
    }
};

} // namespace

HomePage::HomePage(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_StyledBackground);
    setFocusPolicy(Qt::StrongFocus);
    auto* root = new QHBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // ---- Sidebar ----
    auto* side = new QFrame(this);
    side->setObjectName("homeSidebar");
    side->setFixedWidth(230);
    auto* sl = new QVBoxLayout(side);
    sl->setContentsMargins(14, 18, 14, 14);
    sl->setSpacing(2);
    auto* brand = new QHBoxLayout;
    brand->setSpacing(10);
    auto* logo = new QLabel(side);
    logo->setPixmap(QIcon(QStringLiteral(":/icons/halfstar.png")).pixmap(30, 30));
    brand->addWidget(logo);
    auto* brandText = new QVBoxLayout;
    brandText->setSpacing(0);
    auto* product = new QLabel(QStringLiteral("Halfstar Studio"), side);
    product->setFont(Theme::uiFont(10.5, QFont::DemiBold));
    auto* version = new QLabel(QStringLiteral("%1 Beta").arg(QStringLiteral(HALFSTAR_VERSION)), side);
    version->setProperty("dim", true);
    brandText->addWidget(product);
    brandText->addWidget(version);
    brand->addLayout(brandText, 1);
    sl->addLayout(brand);
    sl->addSpacing(18);
    auto* nav = m_nav = new QListWidget(side);
    nav->setObjectName("homeNav");
    nav->addItem(new QListWidgetItem(Icons::get(Icons::Id::Folder), QStringLiteral("Projects")));
    nav->addItem(new QListWidgetItem(Icons::get(Icons::Id::Plus), QStringLiteral("New project")));
    for (int i = 0; i < nav->count(); ++i) nav->item(i)->setSizeHint(QSize(0, 30));
    nav->setFixedHeight(64);
    nav->setIconSize(QSize(14, 14));
    nav->setCurrentRow(0);
    sl->addWidget(nav);
    sl->addStretch(1);
    m_close = new QPushButton(QStringLiteral("Back to studio"), side);
    sl->addWidget(m_close);
    root->addWidget(side);

    m_pages = new QStackedWidget(this);
    root->addWidget(m_pages, 1);

    // ---- Projects page ----
    auto* projects = new QWidget;
    auto* pl = new QVBoxLayout(projects);
    pl->setContentsMargins(24, 18, 24, 16);
    pl->setSpacing(12);
    auto* head = new QHBoxLayout;
    head->setSpacing(6);
    m_search = new QLineEdit(projects);
    m_search->setPlaceholderText(QStringLiteral("Search projects by name, tag, key or notes"));
    m_search->setClearButtonEnabled(true);
    m_search->addAction(Icons::get(Icons::Id::Search), QLineEdit::LeadingPosition);
    head->addWidget(m_search, 1);
    m_sort = new QComboBox(projects);
    m_sort->addItems({ QStringLiteral("Last modified"), QStringLiteral("Name"), QStringLiteral("Tempo") });
    head->addWidget(m_sort);
    head->addSpacing(8);
    auto* newBtn = new QPushButton(QStringLiteral("New project"), projects);
    newBtn->setProperty("primary", true);
    auto* openFile = new QPushButton(QStringLiteral("Open…"), projects);
    auto* folder = new QPushButton(QStringLiteral("Show folder"), projects);
    head->addWidget(newBtn);
    head->addWidget(openFile);
    head->addWidget(folder);
    pl->addLayout(head);

    m_list = new QListWidget(projects);
    m_list->setObjectName("projectList");
    m_list->setMouseTracking(true);
    m_list->setUniformItemSizes(true);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setItemDelegate(new RowDelegate(m_list));
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    pl->addWidget(m_list, 1);
    m_empty = new QLabel(QStringLiteral("No projects yet.\nClick “New project” to start your first track."), projects);
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setProperty("dim", true);
    pl->addWidget(m_empty, 1);
    m_pages->addWidget(projects);

    // ---- New project page: categories on the left, templates on the right ----
    auto* create = new QWidget;
    auto* cl = new QVBoxLayout(create);
    cl->setContentsMargins(24, 18, 24, 16);
    cl->setSpacing(12);
    auto* nameRow = new QHBoxLayout;
    auto* nameLabel = new QLabel(QStringLiteral("Name"), create);
    nameLabel->setProperty("dim", true);
    auto* nameEdit = new QLineEdit(QStringLiteral("New project"), create);
    nameRow->addWidget(nameLabel);
    nameRow->addWidget(nameEdit, 1);
    cl->addLayout(nameRow);
    auto* pickers = new QHBoxLayout;
    pickers->setSpacing(0);
    auto* cats = new QListWidget(create);
    cats->setObjectName("templateCategories");
    cats->setFixedWidth(170);
    QStringList categories = { QStringLiteral("All") };
    for (const auto& t : Extensions::get().templates)
        if (!categories.contains(t.category)) categories << t.category;
    if (!categories.contains(QStringLiteral("Start"))) categories << QStringLiteral("Start");
    for (const QString& c : categories) {
        auto* it = new QListWidgetItem(c, cats);
        it->setSizeHint(QSize(0, 28));
    }
    auto* templates = new QListWidget(create);
    templates->setObjectName("templateList");
    templates->setMouseTracking(true);
    templates->setItemDelegate(new TemplateDelegate(templates));
    auto addTemplate = [templates](const QString& id, const QString& name, const QString& genre, const QString& desc, const QString& cat) {
        auto* it = new QListWidgetItem(templates);
        it->setData(PathRole, id);
        it->setData(TitleRole, name);
        it->setData(MetaRole, genre);
        it->setData(TagsRole, cat);
        it->setData(Qt::ToolTipRole, desc);
    };
    for (const auto& t : Extensions::get().templates) addTemplate(t.id, t.name, t.genre, t.description, t.category);
    addTemplate(QString(), QStringLiteral("Empty"), QString(), QStringLiteral("Just the mixer, no tracks"), QStringLiteral("Start"));
    pickers->setContentsMargins(1, 1, 1, 1);
    pickers->addWidget(cats);
    auto* vline = new QFrame(create);
    vline->setProperty("vline", true);
    pickers->addWidget(vline);
    pickers->addWidget(templates, 1);
    auto* pickFrame = new QFrame(create);
    pickFrame->setObjectName("templatePicker");
    pickFrame->setLayout(pickers);
    cl->addWidget(pickFrame, 1);
    auto* createRow = new QHBoxLayout;
    createRow->addStretch(1);
    auto* cancel = new QPushButton(QStringLiteral("Cancel"), create);
    auto* createBtn = new QPushButton(QStringLiteral("Create"), create);
    createBtn->setProperty("primary", true);
    createRow->addWidget(cancel);
    createRow->addWidget(createBtn);
    cl->addLayout(createRow);
    m_pages->addWidget(create);

    connect(cats, &QListWidget::currentTextChanged, templates, [templates](const QString& cat) {
        for (int i = 0; i < templates->count(); ++i) {
            auto* it = templates->item(i);
            it->setHidden(cat != QStringLiteral("All") && it->data(TagsRole).toString() != cat);
        }
    });
    connect(templates, &QListWidget::currentItemChanged, nameEdit, [nameEdit](QListWidgetItem* it) {
        if (it) nameEdit->setText(it->data(PathRole).toString().isEmpty() ? QStringLiteral("New project")
                                                                        : it->data(TitleRole).toString() + QStringLiteral(" idea"));
    });
    auto doCreate = [this, templates, nameEdit] {
        auto* it = templates->currentItem();
        const QString name = nameEdit->text().trimmed();
        if (!it || name.isEmpty()) return;
        emit createRequested(name, it->data(PathRole).toString());
    };
    cats->setCurrentRow(0);
    templates->setCurrentRow(0);
    connect(createBtn, &QPushButton::clicked, this, doCreate);
    connect(templates, &QListWidget::itemDoubleClicked, this, doCreate);
    connect(nameEdit, &QLineEdit::returnPressed, this, doCreate);
    connect(cancel, &QPushButton::clicked, nav, [nav] { nav->setCurrentRow(0); });
    connect(newBtn, &QPushButton::clicked, nav, [nav] { nav->setCurrentRow(1); });
    connect(nav, &QListWidget::currentRowChanged, m_pages, &QStackedWidget::setCurrentIndex);

    connect(m_search, &QLineEdit::textChanged, this, &HomePage::applyFilter);
    connect(m_sort, &QComboBox::currentIndexChanged, this, &HomePage::applyFilter);
    connect(m_list, &QListWidget::itemActivated, this, [this](QListWidgetItem* it) { emit openRequested(it->data(PathRole).toString()); });
    connect(m_list, &QListWidget::customContextMenuRequested, this, &HomePage::showContextMenu);
    connect(m_close, &QPushButton::clicked, this, &HomePage::closeRequested);
    connect(folder, &QPushButton::clicked, this, [] { QDesktopServices::openUrl(QUrl::fromLocalFile(App::projectsDir())); });
    connect(openFile, &QPushButton::clicked, this, [this] {
        const QString f = QFileDialog::getOpenFileName(this, QStringLiteral("Open project"), App::projectsDir(),
                                                       QStringLiteral("Halfstar Studio projects (*.hstudio)"));
        if (!f.isEmpty()) emit openRequested(f);
    });
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
}

void HomePage::showNewProject() { m_nav->setCurrentRow(1); }

void HomePage::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), Theme::c().panel);
}

void HomePage::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Escape) { emit closeRequested(); return; }
    QWidget::keyPressEvent(e);
}

void HomePage::reload() {
    m_list->clear();
    for (const ProjectInfo& info : ProjectStore::listProjects()) {
        auto* it = new QListWidgetItem(m_list);
        QString meta = QStringLiteral("%1 BPM").arg(info.bpm, 0, 'f', info.bpm == int(info.bpm) ? 0 : 1);
        if (!info.keyLabel().isEmpty()) meta += QStringLiteral(" · ") + info.keyLabel();
        it->setData(PathRole, info.path);
        it->setData(TitleRole, info.title);
        it->setData(MetaRole, meta);
        it->setData(TagsRole, info.tags);
        it->setData(ColorRole, info.color);
        it->setData(AutosaveRole, info.hasAutosave);
        it->setData(ModifiedRole, info.modified);
        it->setData(BpmRole, info.bpm);
        it->setData(Qt::ToolTipRole, info.notes.isEmpty() ? QDir::toNativeSeparators(info.path) : info.notes);
        it->setData(Qt::UserRole, QStringList { info.title, info.tags.join(' '), info.keyLabel(), info.notes }.join(' '));
    }
    m_close->setVisible(true);
    applyFilter();
}

void HomePage::applyFilter() {
    const QString q = m_search->text().trimmed();
    int visible = 0;
    for (int i = 0; i < m_list->count(); ++i) {
        auto* it = m_list->item(i);
        const bool show = q.isEmpty() || it->data(Qt::UserRole).toString().contains(q, Qt::CaseInsensitive);
        it->setHidden(!show);
        visible += show;
    }
    // Sort: rebuild order through sortItems on a hidden key
    const int mode = m_sort->currentIndex();
    QList<QListWidgetItem*> items;
    while (m_list->count()) items << m_list->takeItem(0);
    std::stable_sort(items.begin(), items.end(), [mode](QListWidgetItem* a, QListWidgetItem* b) {
        if (mode == 1) return a->data(TitleRole).toString().compare(b->data(TitleRole).toString(), Qt::CaseInsensitive) < 0;
        if (mode == 2) return a->data(BpmRole).toDouble() < b->data(BpmRole).toDouble();
        return a->data(ModifiedRole).toDateTime() > b->data(ModifiedRole).toDateTime();
    });
    for (auto* it : items) m_list->addItem(it);
    m_list->setVisible(visible > 0);
    m_empty->setVisible(m_list->count() == 0);
}

void HomePage::showContextMenu(const QPoint& pos) {
    auto* it = m_list->itemAt(pos);
    if (!it) return;
    const QString path = it->data(PathRole).toString();
    QMenu m(this);
    m.addAction(QStringLiteral("Open"), this, [this, path] { emit openRequested(path); });
    m.addAction(QStringLiteral("Edit info…"), this, [this, path] {
        ProjectInfoDialog d(path, this);
        if (d.exec() == QDialog::Accepted) reload();
    });
    m.addAction(QStringLiteral("Rename…"), this, [this, path, it] {
        bool ok = false;
        const QString name = QInputDialog::getText(this, QStringLiteral("Rename project"), QStringLiteral("Name:"),
                                                   QLineEdit::Normal, it->data(TitleRole).toString(), &ok);
        if (!ok || name.trimmed().isEmpty()) return;
        QString err;
        if (path == App::get().projectPath()) { QMessageBox::information(this, QStringLiteral("Rename"), QStringLiteral("Close this project first (open another one), then rename it.")); return; }
        if (!ProjectStore::renameProject(path, name, nullptr, &err)) QMessageBox::warning(this, QStringLiteral("Rename"), err);
        reload();
    });
    m.addAction(QStringLiteral("Duplicate"), this, [this, path] {
        QString err;
        if (ProjectStore::duplicateProject(path, &err).isEmpty()) QMessageBox::warning(this, QStringLiteral("Duplicate"), err);
        reload();
    });
    m.addAction(QStringLiteral("Show in folder"), this, [path] { QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath())); });
    m.addSeparator();
    m.addAction(QStringLiteral("Move to Recycle Bin"), this, [this, path, it] {
        if (path == App::get().projectPath()) { QMessageBox::information(this, QStringLiteral("Delete"), QStringLiteral("This project is open. Open another one before deleting it.")); return; }
        if (QMessageBox::question(this, QStringLiteral("Delete project"),
                                  QStringLiteral("Move \"%1\" and its folder to the Recycle Bin?").arg(it->data(TitleRole).toString())) != QMessageBox::Yes)
            return;
        QString err;
        if (!ProjectStore::trashProject(path, &err)) QMessageBox::warning(this, QStringLiteral("Delete"), err);
        reload();
    });
    m.exec(m_list->viewport()->mapToGlobal(pos));
}

// ---------------------------------------------------------------------------
ProjectInfoDialog::ProjectInfoDialog(const QString& path, QWidget* parent) : QDialog(parent) {
    setWindowTitle(QStringLiteral("Project info"));
    setMinimumWidth(460);
    auto& a = App::get();
    const bool current = path.isEmpty();
    QString title, notes;
    QStringList tags;
    double bpm = 140;
    int root = 9;
    ScaleType scale = ScaleType::Minor;
    if (current) {
        auto g = a.project().lock();
        title = a.project().title; notes = a.project().notes; tags = a.project().tags;
        bpm = a.project().bpm; root = a.project().scaleRoot; scale = a.project().scale;
    } else {
        ProjectInfo info;
        ProjectStore::readInfo(path, info);
        title = info.title; notes = info.notes; tags = info.tags; bpm = info.bpm; root = info.scaleRoot; scale = info.scale;
    }
    auto* f = new QFormLayout(this);
    f->setSpacing(10);
    auto* nameEdit = new QLineEdit(title);
    auto* tagsEdit = new QLineEdit(tags.join(QStringLiteral(", ")));
    tagsEdit->setPlaceholderText(QStringLiteral("e.g. house, dark, for the EP"));
    auto* bpmEdit = new QDoubleSpinBox;
    bpmEdit->setRange(40, 300);
    bpmEdit->setDecimals(1);
    bpmEdit->setValue(bpm);
    auto* keyRow = new QHBoxLayout;
    auto* rootBox = new QComboBox;
    for (int k = 0; k < 12; ++k) rootBox->addItem(noteName(k).chopped(1), k);
    rootBox->setCurrentIndex(root);
    auto* scaleBox = new QComboBox;
    for (int s = 0; s < int(ScaleType::Count); ++s) scaleBox->addItem(scaleName(ScaleType(s)), s);
    scaleBox->setCurrentIndex(int(scale));
    keyRow->addWidget(rootBox);
    keyRow->addWidget(scaleBox, 1);
    auto* notesEdit = new QPlainTextEdit(notes);
    notesEdit->setPlaceholderText(QStringLiteral("Lyrics ideas, artist, deadline, mix notes…"));
    notesEdit->setMinimumHeight(110);
    f->addRow(QStringLiteral("Name"), nameEdit);
    f->addRow(QStringLiteral("Tags"), tagsEdit);
    f->addRow(QStringLiteral("Tempo"), bpmEdit);
    f->addRow(QStringLiteral("Key"), keyRow);
    f->addRow(QStringLiteral("Notes"), notesEdit);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    f->addRow(buttons);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, this, [=, this] {
        QStringList newTags;
        for (const QString& t : tagsEdit->text().split(',', Qt::SkipEmptyParts)) newTags << t.trimmed();
        if (current) {
            auto& a = App::get();
            {
                auto g = a.project().lock();
                a.project().title = nameEdit->text().trimmed().isEmpty() ? a.project().title : nameEdit->text().trimmed();
                a.project().tags = newTags;
                a.project().notes = notesEdit->toPlainText();
                a.project().bpm = bpmEdit->value();
                a.project().scaleRoot = rootBox->currentData().toInt();
                a.project().scale = ScaleType(scaleBox->currentData().toInt());
            }
            a.notifyChanged(true);
            a.commit(QStringLiteral("Project info"));
            emit a.titleChanged();
        } else {
            QString err;
            if (!ProjectStore::updateInfo(path, nameEdit->text(), newTags, notesEdit->toPlainText(), bpmEdit->value(),
                                          rootBox->currentData().toInt(), ScaleType(scaleBox->currentData().toInt()), &err)) {
                QMessageBox::warning(this, windowTitle(), err);
                return;
            }
        }
        accept();
    });
}

// ---------------------------------------------------------------------------
VersionsDialog::VersionsDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(QStringLiteral("Versions"));
    setMinimumSize(420, 380);
    auto* l = new QVBoxLayout(this);
    const QString path = App::get().projectPath();
    auto* info = new QLabel(path.isEmpty()
        ? QStringLiteral("Save the project once to start keeping versions.")
        : QStringLiteral("A copy is kept every time you save. Restoring opens that version; save to keep it."), this);
    info->setWordWrap(true);
    info->setProperty("dim", true);
    l->addWidget(info);
    auto* list = new QListWidget(this);
    l->addWidget(list, 1);
    if (!path.isEmpty())
        for (const VersionInfo& v : ProjectStore::versions(path)) {
            auto* it = new QListWidgetItem(QLocale().toString(v.when, QStringLiteral("dddd d MMMM yyyy · HH:mm")), list);
            it->setData(Qt::UserRole, v.path);
        }
    auto* row = new QHBoxLayout;
    auto* restore = new QPushButton(QStringLiteral("Restore"), this);
    restore->setProperty("primary", true);
    restore->setEnabled(false);
    auto* close = new QPushButton(QStringLiteral("Close"), this);
    row->addStretch(1);
    row->addWidget(close);
    row->addWidget(restore);
    l->addLayout(row);
    connect(list, &QListWidget::currentRowChanged, restore, [restore](int r) { restore->setEnabled(r >= 0); });
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    auto doRestore = [this, list] {
        if (!list->currentItem()) return;
        emit restoreRequested(list->currentItem()->data(Qt::UserRole).toString());
        accept();
    };
    connect(restore, &QPushButton::clicked, this, doRestore);
    connect(list, &QListWidget::itemDoubleClicked, this, doRestore);
}

} // namespace halfstar
