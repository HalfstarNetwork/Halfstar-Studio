#include "CommandPalette.h"
#include "Theme.h"

#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPainterPath>
#include <QVBoxLayout>

namespace halfstar {

// Subsequence match with a bonus for word starts; returns -1 when no match
static int fuzzyScore(const QString& text, const QString& query) {
    if (query.isEmpty()) return 0;
    const QString t = text.toLower(), q = query.toLower();
    if (t.contains(q)) return 1000 - t.indexOf(q);
    int score = 0, ti = 0;
    for (QChar qc : q) {
        int found = t.indexOf(qc, ti);
        if (found < 0) return -1;
        score += (found == 0 || t[found - 1] == ' ') ? 20 : 5;
        score -= (found - ti);
        ti = found + 1;
    }
    return score;
}

CommandPalette::CommandPalette(const QList<Command>& commands, QWidget* parent)
    : QDialog(parent, Qt::FramelessWindowHint | Qt::Popup), m_commands(commands) {
    setAttribute(Qt::WA_TranslucentBackground);
    setFixedSize(560, 420);
    auto* l = new QVBoxLayout(this);
    l->setContentsMargins(14, 14, 14, 14);
    l->setSpacing(8);
    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(QStringLiteral("Search commands, panels, templates…"));
    m_search->setProperty("search", true);
    m_search->setMinimumHeight(34);
    m_search->setFont(Theme::uiFont(11));
    m_search->installEventFilter(this);
    l->addWidget(m_search);
    m_list = new QListWidget(this);
    m_list->setUniformItemSizes(true);
    l->addWidget(m_list, 1);
    auto* hint = new QLabel(QStringLiteral("↑↓ to navigate · Enter to run · Esc to close"), this);
    hint->setProperty("hint", true);
    l->addWidget(hint);

    connect(m_search, &QLineEdit::textChanged, this, &CommandPalette::filter);
    connect(m_list, &QListWidget::itemActivated, this, [this] { runCurrent(); });
    connect(m_list, &QListWidget::itemClicked, this, [this] { runCurrent(); });
    filter(QString());

    if (parent) {
        const QPoint c = parent->mapToGlobal(QPoint(parent->width() / 2, 110));
        move(c.x() - width() / 2, c.y());
    }
    m_search->setFocus();
}

void CommandPalette::paintEvent(QPaintEvent*) {
    const auto& t = Theme::c();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    // soft shadow
    for (int i = 6; i > 0; --i) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 10));
        p.drawRoundedRect(QRectF(rect()).adjusted(6 - i, 8 - i, -(6 - i), -(4 - i)), 16, 16);
    }
    p.setPen(QPen(t.border, 1));
    p.setBrush(t.raised);
    p.drawRoundedRect(QRectF(rect()).adjusted(6.5, 6.5, -6.5, -6.5), 14, 14);
}

void CommandPalette::filter(const QString& text) {
    m_list->clear();
    QList<QPair<int, int>> ranked;
    for (int i = 0; i < m_commands.size(); ++i) {
        int s = fuzzyScore(m_commands[i].title + " " + m_commands[i].category, text);
        if (s >= 0) ranked.append({ s, i });
    }
    std::stable_sort(ranked.begin(), ranked.end(), [](auto& a, auto& b) { return a.first > b.first; });
    for (auto& [score, i] : ranked) {
        const Command& c = m_commands[i];
        QString label = c.title;
        if (!c.shortcut.isEmpty()) label += QStringLiteral("    ") + c.shortcut;
        auto* it = new QListWidgetItem(label);
        it->setToolTip(c.category);
        it->setData(Qt::UserRole, i);
        m_list->addItem(it);
    }
    if (m_list->count()) m_list->setCurrentRow(0);
}

void CommandPalette::runCurrent() {
    auto* it = m_list->currentItem();
    if (!it) return;
    auto run = m_commands[it->data(Qt::UserRole).toInt()].run;
    accept();
    if (run) run();
}

bool CommandPalette::eventFilter(QObject* o, QEvent* e) {
    if (o == m_search && e->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(e);
        if (ke->key() == Qt::Key_Down || ke->key() == Qt::Key_Up) {
            int r = m_list->currentRow() + (ke->key() == Qt::Key_Down ? 1 : -1);
            m_list->setCurrentRow(std::clamp(r, 0, std::max(0, m_list->count() - 1)));
            return true;
        }
        if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) { runCurrent(); return true; }
        if (ke->key() == Qt::Key_Escape) { reject(); return true; }
    }
    return QDialog::eventFilter(o, e);
}

} // namespace halfstar
