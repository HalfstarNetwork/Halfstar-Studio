#include "PresetBar.h"
#include "ui/Icons.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QToolButton>

namespace halfstar {

PresetBar::PresetBar(const QString& kind, Getter get, Setter set, QWidget* parent)
    : QWidget(parent), m_kind(kind), m_get(std::move(get)), m_set(std::move(set)) {
    auto* l = new QHBoxLayout(this);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(4);
    auto* label = new QLabel(QStringLiteral("Preset"), this);
    label->setProperty("dim", true);
    l->addWidget(label);
    m_combo = new QComboBox(this);
    m_combo->setMinimumWidth(140);
    l->addWidget(m_combo, 1);

    auto mk = [this, l](Icons::Id icon, const QString& tip) {
        auto* b = new QToolButton(this);
        b->setIcon(Icons::get(icon));
        b->setToolTip(tip);
        b->setAutoRaise(true);
        l->addWidget(b);
        return b;
    };
    m_star = mk(Icons::Id::Star, QStringLiteral("Favorite: keep this preset at the top of the list"));
    m_star->setCheckable(true);
    m_save = mk(Icons::Id::Save, QStringLiteral("Save the current settings as a preset"));
    m_delete = mk(Icons::Id::Trash, QStringLiteral("Delete this user preset"));

    connect(m_combo, &QComboBox::activated, this, [this](int) {
        if (auto* p = current()) m_set(*p);
        updateButtons();
    });
    connect(m_star, &QToolButton::toggled, this, [this](bool on) {
        auto* p = current();
        if (!p || p->favorite == on) return;
        presets::setFavorite(*p, on);
        reload(p->name);
    });
    connect(m_save, &QToolButton::clicked, this, [this] {
        bool ok = false;
        const QString name = QInputDialog::getText(this, QStringLiteral("Save preset"), QStringLiteral("Preset name:"),
                                                   QLineEdit::Normal, QString(), &ok);
        if (!ok || name.trimmed().isEmpty()) return;
        QString err;
        if (!presets::save(m_kind, name, m_get(), &err)) QMessageBox::warning(this, QStringLiteral("Save preset"), err);
        reload(name.trimmed());
    });
    connect(m_delete, &QToolButton::clicked, this, [this] {
        auto* p = current();
        if (!p || p->factory) return;
        if (QMessageBox::question(this, QStringLiteral("Delete preset"), QStringLiteral("Delete the preset \"%1\"?").arg(p->name)) != QMessageBox::Yes) return;
        presets::remove(*p);
        reload();
    });
    reload();
}

void PresetBar::reload(const QString& select) {
    m_list = presets::list(m_kind);
    m_combo->clear();
    m_combo->addItem(QStringLiteral("— choose —"));
    int sel = 0;
    for (int i = 0; i < m_list.size(); ++i) {
        const auto& p = m_list[i];
        QString text = p.name;
        if (p.favorite) text = QStringLiteral("★ ") + text;
        else if (!p.factory) text += QStringLiteral("  (mine)");
        m_combo->addItem(text);
        if (p.name == select) sel = i + 1;
    }
    m_combo->setCurrentIndex(sel);
    updateButtons();
}

const presets::Preset* PresetBar::current() const {
    const int i = m_combo->currentIndex() - 1;
    return i >= 0 && i < m_list.size() ? &m_list[i] : nullptr;
}

void PresetBar::updateButtons() {
    const auto* p = current();
    m_star->setEnabled(p);
    m_star->blockSignals(true);
    m_star->setChecked(p && p->favorite);
    m_star->blockSignals(false);
    m_delete->setEnabled(p && !p->factory);
}

} // namespace halfstar
