#include "FlowLayout.h"
#include <QWidget>

namespace halfstar {

FlowLayout::FlowLayout(QWidget* parent, int h, int v) : QLayout(parent), m_h(h), m_v(v) {}

FlowLayout::~FlowLayout() {
    while (QLayoutItem* it = takeAt(0)) delete it;
}

QSize FlowLayout::minimumSize() const {
    QSize s;
    for (auto* it : m_items) s = s.expandedTo(it->minimumSize());
    const QMargins m = contentsMargins();
    return s + QSize(m.left() + m.right(), m.top() + m.bottom());
}

int FlowLayout::doLayout(const QRect& rect, bool testOnly) const {
    const QMargins m = contentsMargins();
    const QRect r = rect.adjusted(m.left(), m.top(), -m.right(), -m.bottom());
    int x = r.x(), y = r.y(), lineH = 0;
    QList<QPair<QLayoutItem*, QRect>> line;   // items of the current row share its height
    auto flush = [&] {
        if (!testOnly)
            for (auto& [it, g] : line) it->setGeometry(QRect(g.topLeft(), QSize(g.width(), lineH)));
        line.clear();
    };
    for (auto* it : m_items) {
        if (it->widget() && !it->widget()->isVisibleTo(it->widget()->parentWidget())) continue;
        const QSize sz = it->sizeHint();
        if (x + sz.width() > r.right() + 1 && lineH > 0) {
            flush();
            x = r.x();
            y += lineH + m_v;
            lineH = 0;
        }
        line.append({ it, QRect(QPoint(x, y), sz) });
        x += sz.width() + m_h;
        lineH = std::max(lineH, sz.height());
    }
    flush();
    return y + lineH - rect.y() + m.bottom();
}

} // namespace halfstar
