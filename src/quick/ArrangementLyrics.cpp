// The words of the song, under the bars of the Arrangement: each line where it is sung
#include "ArrangementView.h"
#include "ArrangementStyle.h"
#include "core/App.h"

#include <QMenu>
#include <QPainter>
#include <algorithm>
#include <climits>
#include <cmath>

namespace halfstar {

int ArrangementView::wordsAt(double x) const {
    const double tick = tickAt(x);
    auto g = App::get().project().lock();
    const auto& all = App::get().project().lyrics;
    int found = -1;
    for (int i = 0; i < int(all.size()); ++i)
        if (all[size_t(i)].sung() && all[size_t(i)].tick <= tick && (found < 0 || all[size_t(i)].tick >= all[size_t(found)].tick)) found = i;
    return found;
}

void ArrangementView::drawLyrics(QPainter& p, const QRect& vis) {
    const auto& t = Theme::c();
    const Project& pr = App::get().project();
    const double top = scrollY + RULER_H;
    crisp::fill(p, QRectF(vis.left(), top, vis.width() + 1, LYRICS_H), t.panel);
    crisp::fill(p, QRectF(vis.left(), top + LYRICS_H - 1, vis.width() + 1, 1), t.border);
    // Where something begins: a line, or the silence of an empty one
    std::vector<int> starts;
    for (const auto& l : pr.lyrics) if (l.tick >= 0) starts.push_back(l.tick);
    std::sort(starts.begin(), starts.end());
    p.setFont(Theme::uiFont(8.5));
    const QFontMetrics fm = p.fontMetrics();
    for (int i = 0; i < int(pr.lyrics.size()); ++i) {
        const LyricLine& l = pr.lyrics[size_t(i)];
        if (!l.sung()) continue;
        const auto next = std::upper_bound(starts.begin(), starts.end(), l.tick);
        const double x = std::round(xOf(l.tick)), end = next == starts.end() ? 1e9 : std::round(xOf(*next));
        const QString words = l.text.trimmed();
        const double right = std::min(end - 1, x + fm.horizontalAdvance(words) + 13);
        if (x > vis.right() || right < vis.left()) continue;
        const bool held = m_drag == Drag::Words && m_dragPoint == i;
        QColor back = t.accent;
        back.setAlpha(held ? 110 : t.dark ? 48 : 30);
        crisp::fill(p, QRectF(x, top + 2, right - x, LYRICS_H - 5), back);
        crisp::fill(p, QRectF(x, top + 2, 2, LYRICS_H - 5), t.accent);
        // The beginning of a long line stays readable when it is scrolled away
        const double left = std::max(x + 6, double(scrollX + HEADER_W + 6)), room = right - left - 2;
        if (room < 12) continue;
        p.setPen(t.text);
        p.drawText(QRectF(left, top + 1, room + 2, LYRICS_H - 3), Qt::AlignVCenter | Qt::AlignLeft, fm.elidedText(words, Qt::ElideRight, int(room + 2)));
    }
}

void ArrangementView::pressLyrics(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton) return;
    auto& a = App::get();
    const int line = wordsAt(e->position().x());
    int tick = std::max(0, snap(tickAt(e->position().x())));
    if (line >= 0) {
        auto g = a.project().lock();
        tick = a.project().lyrics[size_t(line)].tick;
        m_drag = Drag::Words;
        m_dragPoint = line;
        m_loopAnchor = tick;
    }
    a.engine().setPosition(tick);
    update();
}

void ArrangementView::moveLyrics(QMouseEvent* e) {
    const double dx = e->position().x() - m_pressPos.x();
    if (!m_changed && std::abs(dx) < 4) return;         // a click that trembles
    {
        auto g = App::get().project().lock();
        auto& all = App::get().project().lyrics;
        if (m_dragPoint < 0 || m_dragPoint >= int(all.size())) return;
        double tick = m_loopAnchor + dx / pxPerTick;
        if (!(e->modifiers() & Qt::AltModifier)) tick = std::round(tick / TICKS_PER_STEP) * TICKS_PER_STEP;
        // Between the lines before and after it
        int lo = 0, hi = INT_MAX;
        for (int i = 0; i < int(all.size()); ++i) {
            if (all[size_t(i)].tick < 0) continue;
            if (i < m_dragPoint) lo = std::max(lo, all[size_t(i)].tick + 1);
            else if (i > m_dragPoint) hi = std::min(hi, all[size_t(i)].tick - 1);
        }
        if (lo > hi) return;
        all[size_t(m_dragPoint)].tick = std::clamp(int(std::lround(tick)), lo, hi);
    }
    m_changed = true;
    update();
}

void ArrangementView::lyricsMenu(double x, const QPoint& globalPos) {
    auto& a = App::get();
    const int line = wordsAt(x);
    QMenu m;
    m.addAction(QStringLiteral("Write the lyrics"), this, [&a] { emit a.lyricsRequested(); });
    if (line >= 0) {
        m.addAction(QStringLiteral("Forget the time of this line"), this, [&a, line] {
            { auto g = a.project().lock(); if (line < int(a.project().lyrics.size())) a.project().lyrics[size_t(line)].tick = -1; }
            a.notifyChanged(false);
            a.commit(QStringLiteral("Forget a time"));
        });
    }
    m.exec(globalPos);
}

} // namespace halfstar
