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

// Draws a project card: colored artwork band, title, metadata, tags
class CardDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override { return { 236, 196 }; }
    void paint(QPainter* p, const QStyleOptionViewItem& opt, const QModelIndex& idx) const override {
        const auto& t = Theme::c();
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        QRectF r = QRectF(opt.rect).adjusted(6, 6, -6, -6);
        const bool hover = opt.state & QStyle::State_MouseOver;
        const bool sel = opt.state & QStyle::State_Selected;
        p->setPen(QPen(sel ? t.accent : (hover ? t.border.lighter(130) : t.border), sel ? 1.5 : 1));
        p->setBrush(t.raised);
        p->drawRoundedRect(r, 12, 12);

        // Artwork: soft gradient from the project color, with a waveform-like motif
        QRectF art(r.left() + 6, r.top() + 6, r.width() - 12, 92);
        QPainterPath clip;
        clip.addRoundedRect(art, 8, 8);
        p->setClipPath(clip);
        // Each project gets its own pair of brand colors (stable, based on its path)
        static const QColor brand[] = { QColor("#ffb72b"), QColor("#ff5f8f"), QColor("#9a6bff"), QColor("#5fd0a0"), QColor("#4aa8ff") };
        const uint hsh = qHash(idx.data(PathRole).toString());
        const QColor c1 = brand[hsh % 5], c2 = brand[(hsh / 5 + 1 + hsh % 4) % 5];
        QLinearGradient g(art.topLeft(), art.bottomRight());
        g.setColorAt(0, c1);
        g.setColorAt(1, c2.darker(t.dark ? 125 : 100));
        p->fillRect(art, g);
        p->setPen(Qt::NoPen);
        p->setBrush(QColor(255, 255, 255, 60));
        const uint seed = qHash(idx.data(PathRole).toString());
        for (int i = 0; i < 28; ++i) {
            const qreal h = 8 + ((seed >> (i % 24)) & 0x1F) * 1.6 + (i % 4 == 0 ? 14 : 0);
            p->drawRoundedRect(QRectF(art.left() + 12 + i * ((art.width() - 24) / 28.0), art.center().y() - h / 2, 4, h), 2, 2);
        }
        p->setClipping(false);
        if (idx.data(AutosaveRole).toBool()) {
            QRectF badge(art.right() - 92, art.top() + 8, 84, 20);
            p->setBrush(QColor(0, 0, 0, 120));
            p->drawRoundedRect(badge, 10, 10);
            p->setPen(QColor("#ffffff"));
            p->setFont(Theme::uiFont(7.5, QFont::DemiBold));
            p->drawText(badge, Qt::AlignCenter, QStringLiteral("UNSAVED WORK"));
        }

        // Text
        qreal y = art.bottom() + 10;
        p->setPen(t.text);
        p->setFont(Theme::uiFont(10.5, QFont::DemiBold));
        p->drawText(QRectF(r.left() + 12, y, r.width() - 24, 20), Qt::AlignLeft | Qt::AlignVCenter,
                    p->fontMetrics().elidedText(idx.data(TitleRole).toString(), Qt::ElideRight, int(r.width() - 24)));
        y += 20;
        p->setPen(t.textDim);
        p->setFont(Theme::monoFont(8, QFont::Medium));
        p->drawText(QRectF(r.left() + 12, y, r.width() - 24, 16), Qt::AlignLeft | Qt::AlignVCenter, idx.data(MetaRole).toString());
        y += 22;
        // Tags as chips
        qreal x = r.left() + 12;
        p->setFont(Theme::uiFont(7.5, QFont::DemiBold));
        for (const QString& tag : idx.data(TagsRole).toStringList()) {
            const qreal w = p->fontMetrics().horizontalAdvance(tag) + 14;
            if (x + w > r.right() - 10) break;
            QRectF chip(x, y, w, 18);
            p->setPen(Qt::NoPen);
            p->setBrush(QColor(t.accent.red(), t.accent.green(), t.accent.blue(), 36));
            p->drawRoundedRect(chip, 9, 9);
            p->setPen(t.accent);
            p->drawText(chip, Qt::AlignCenter, tag);
            x += w + 5;
        }
        p->restore();
    }
};

QColor categoryColor(const QString& category) {
    if (category == QStringLiteral("Beats")) return QColor("#ff5f8f");
    if (category == QStringLiteral("Electronic")) return QColor("#9a6bff");
    if (category == QStringLiteral("Songs")) return QColor("#ffb72b");
    if (category == QStringLiteral("Chill")) return QColor("#5fd0a0");
    return QColor("#8a8590");
}

QPushButton* templateCard(const QString& title, const QString& genre, const QString& description, const QString& category,
                          QWidget* parent, std::function<void()> onClick) {
    auto* b = new QPushButton(parent);
    b->setCursor(Qt::PointingHandCursor);
    b->setFixedSize(184, 118);
    b->setToolTip(description);
    const QColor c = categoryColor(category);
    b->setStyleSheet(QStringLiteral(
        "QPushButton{border:1px solid %1;border-radius:12px;text-align:left;padding:12px;"
        "background:qlineargradient(x1:0,y1:0,x2:1,y2:1,stop:0 %2,stop:1 %3);}"
        "QPushButton:hover{border-color:%4;}")
        .arg(Theme::c().border.name(), QColor(c.red(), c.green(), c.blue(), 70).name(QColor::HexArgb),
             Theme::c().raised.name(), c.name()));
    auto* l = new QVBoxLayout(b);
    l->setContentsMargins(14, 12, 14, 12);
    l->setSpacing(4);
    auto* name = new QLabel(title, b);
    name->setFont(Theme::displayFont(13.5));
    l->addWidget(name);
    if (!genre.isEmpty()) {
        auto* chip = new QLabel(genre.toUpper(), b);
        chip->setStyleSheet(QStringLiteral("QLabel{color:%1;font-size:7pt;font-weight:600;letter-spacing:0.6px;}").arg(c.name()));
        l->addWidget(chip);
    }
    auto* desc = new QLabel(description, b);
    desc->setWordWrap(true);
    desc->setProperty("hint", true);
    for (auto* w : b->findChildren<QLabel*>()) w->setAttribute(Qt::WA_TransparentForMouseEvents);
    l->addStretch(1);
    l->addWidget(desc);
    QObject::connect(b, &QPushButton::clicked, b, onClick);
    return b;
}

} // namespace

HomePage::HomePage(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_StyledBackground);
    setFocusPolicy(Qt::StrongFocus);
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(48, 28, 48, 20);
    root->setSpacing(14);

    auto* head = new QHBoxLayout;
    auto* hello = new QLabel(QStringLiteral("Projects"), this);
    hello->setFont(Theme::displayFont(26));
    head->addWidget(hello);
    head->addStretch(1);
    auto* openFile = new QPushButton(Icons::get(Icons::Id::Folder), QStringLiteral("Open file…"), this);
    auto* folder = new QPushButton(QStringLiteral("Show folder"), this);
    folder->setProperty("flat", true);
    m_close = new QPushButton(QStringLiteral("Back to studio"), this);
    head->addWidget(folder);
    head->addWidget(openFile);
    head->addWidget(m_close);
    root->addLayout(head);

    auto* newLabel = new QLabel(QStringLiteral("START SOMETHING NEW"), this);
    newLabel->setProperty("section", true);
    root->addWidget(newLabel);
    // Templates from the enabled template plugins, filtered by category
    auto* cats = new QHBoxLayout;
    cats->setSpacing(4);
    auto* catGroup = new QButtonGroup(this);
    QStringList categories = { QStringLiteral("All") };
    for (const auto& t : Extensions::get().templates)
        if (!categories.contains(t.category)) categories << t.category;
    for (const QString& c : categories) {
        auto* btn = new QPushButton(c, this);
        btn->setCheckable(true);
        btn->setProperty("pill", true);
        btn->setChecked(c == categories.first());
        catGroup->addButton(btn);
        cats->addWidget(btn);
    }
    cats->addStretch(1);
    root->addLayout(cats);

    auto* strip = new QScrollArea(this);
    strip->setFrameShape(QFrame::NoFrame);
    strip->setWidgetResizable(true);
    strip->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    strip->setFixedHeight(142);
    strip->setStyleSheet(QStringLiteral("QScrollArea{background:transparent;}"));
    auto* stripHost = new QWidget(strip);
    auto* templates = new QHBoxLayout(stripHost);
    templates->setContentsMargins(0, 0, 0, 12);
    templates->setSpacing(12);
    QList<QPair<QString, QPushButton*>> cards;
    auto create = [this](const QString& id, const QString& suggestion) {
        bool ok = false;
        const QString name = QInputDialog::getText(this, QStringLiteral("New project"), QStringLiteral("Project name:"),
                                                   QLineEdit::Normal, suggestion, &ok);
        if (ok && !name.trimmed().isEmpty()) emit createRequested(name, id);
    };
    for (const auto& t : Extensions::get().templates) {
        const QString id = t.id, suggestion = t.name + QStringLiteral(" idea");
        auto* card = templateCard(t.name, t.genre, t.description, t.category, stripHost, [create, id, suggestion] { create(id, suggestion); });
        templates->addWidget(card);
        cards << qMakePair(t.category, card);
    }
    auto* empty = templateCard(QStringLiteral("Empty"), QString(), QStringLiteral("Just the mixer and an empty pattern"),
                               QStringLiteral("Start"), stripHost, [create] { create(QString(), QStringLiteral("New project")); });
    templates->addWidget(empty);
    cards << qMakePair(QStringLiteral("Start"), empty);
    templates->addStretch(1);
    strip->setWidget(stripHost);
    root->addWidget(strip);
    connect(catGroup, &QButtonGroup::buttonClicked, this, [cards](QAbstractButton* b) {
        const QString cat = b->text();
        for (auto& [c, card] : cards) card->setVisible(cat == QStringLiteral("All") || c == cat);
    });
    root->addSpacing(8);

    auto* libHead = new QHBoxLayout;
    auto* libLabel = new QLabel(QStringLiteral("YOUR PROJECTS"), this);
    libLabel->setProperty("section", true);
    libHead->addWidget(libLabel);
    libHead->addStretch(1);
    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(QStringLiteral("Search by name, tag, key or notes"));
    m_search->setProperty("search", true);
    m_search->setFixedWidth(300);
    m_search->setClearButtonEnabled(true);
    libHead->addWidget(m_search);
    m_sort = new QComboBox(this);
    m_sort->addItems({ QStringLiteral("Last modified"), QStringLiteral("Name"), QStringLiteral("Tempo") });
    libHead->addWidget(m_sort);
    root->addLayout(libHead);

    m_list = new QListWidget(this);
    m_list->setViewMode(QListView::IconMode);
    m_list->setResizeMode(QListView::Adjust);
    m_list->setMovement(QListView::Static);
    m_list->setSpacing(4);
    m_list->setMouseTracking(true);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setItemDelegate(new CardDelegate(m_list));
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    m_list->setStyleSheet(QStringLiteral("QListWidget::item, QListWidget::item:hover, QListWidget::item:selected{background:transparent;}"));
    root->addWidget(m_list, 1);
    m_empty = new QLabel(QStringLiteral("No projects yet. Pick a template above to start your first beat."), this);
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setProperty("dim", true);
    root->addWidget(m_empty, 1);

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

void HomePage::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), Theme::c().window);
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
        meta += QStringLiteral(" · ") + relativeTime(info.modified);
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
