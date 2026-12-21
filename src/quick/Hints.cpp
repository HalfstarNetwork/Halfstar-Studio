#include "Hints.h"

#include <QQuickWindow>
#include <QSettings>

namespace halfstar {

static Hints* s_hints = nullptr;
Hints* Hints::instance() { return s_hints; }

Hints::Hints(QObject* parent) : QObject(parent) {
    s_hints = this;
    m_delay.setSingleShot(true);
    m_warm.setSingleShot(true);
    m_warm.setInterval(500);
    connect(&m_delay, &QTimer::timeout, this, [this] {
        if (!m_item || !m_item->window() || !m_item->isVisible()) return;
        m_place = m_item->mapRectToScene(m_part);
        m_shown = true;
        emit changed();
    });
}

void Hints::hide() {
    m_delay.stop();
    if (!m_shown) return;
    m_shown = false;
    m_warm.start();
    emit changed();
}

void Hints::hover(QQuickItem* item, const QString& text, const QRectF& part) {
    if (text.isEmpty()) { leave(item); return; }
    if (m_item == item && m_text == text) {     // still there, or the same button on another row
        const bool moved = m_part.top() != part.top();
        if (!m_shown || moved) m_part = part;
        if (m_shown && moved) { m_place = item->mapRectToScene(part); emit changed(); }
        return;
    }
    hide();
    if (!QSettings().value("ui/hints", true).toBool()) return;
    m_item = item;
    m_text = text;
    m_part = part;
    m_delay.start(m_warm.isActive() ? 60 : 450);
}

void Hints::enter(QQuickItem* item, const QString& text) {
    if (item) hover(item, text, QRectF(0, 0, item->width(), item->height()));
}

void Hints::leave(QQuickItem* item) {
    if (m_item && m_item != item) return;       // the mouse is already on something else
    m_item = nullptr;
    m_text.clear();
    hide();
}

} // namespace halfstar
