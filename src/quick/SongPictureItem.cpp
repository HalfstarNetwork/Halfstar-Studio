#include "SongPictureItem.h"
#include "core/Extensions.h"
#include "ui/Theme.h"

#include <QDateTime>
#include <QFileInfo>
#include <QHash>
#include <QPointer>
#include <QTimer>
#include <algorithm>
#include <deque>

namespace halfstar {

static const QString kTemplate = QStringLiteral("template:");

// Pictures are read one at a time, between two images of the interface: a long list appears at once
static void later(SongPictureItem* item, std::function<void()> work) {
    static std::deque<std::pair<QPointer<SongPictureItem>, std::function<void()>>> waiting;
    static bool running = false;
    static const std::function<void()> next = [] {
        while (!waiting.empty() && !waiting.front().first) waiting.pop_front();
        if (waiting.empty()) { running = false; return; }
        const auto job = std::move(waiting.front().second);
        waiting.pop_front();
        job();
        QTimer::singleShot(1, [] { next(); });
    };
    waiting.push_back({ item, std::move(work) });
    if (!std::exchange(running, true)) QTimer::singleShot(0, [] { next(); });
}

static QString keyOf(const QString& source) {
    const QString path = source.startsWith(kTemplate) ? source.mid(kTemplate.size()).section(QStringLiteral("user:"), 1) : source;
    const QFileInfo file(path);
    return path.isEmpty() ? source : QStringLiteral("%1|%2|%3").arg(source).arg(file.lastModified().toMSecsSinceEpoch()).arg(file.size());
}

static QHash<QString, std::shared_ptr<const SongPicture>>& known() {
    static QHash<QString, std::shared_ptr<const SongPicture>> pictures;
    return pictures;
}

SongPictureItem::SongPictureItem(QQuickItem* parent) : CrispItem(parent) {
    setAntialiasing(true);
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
}

std::shared_ptr<const SongPicture> SongPictureItem::pictureOf(const QString& source) {
    const QString key = keyOf(source);
    if (const auto it = known().constFind(key); it != known().constEnd()) return *it;
    Project p;
    if (source.startsWith(kTemplate)) buildFromTemplate(p, source.mid(kTemplate.size()));
    else if (!p.load(source)) p.clear();
    if (known().size() > 1000) known().clear();
    return known()[key] = std::make_shared<SongPicture>(SongPicture::of(p));
}

void SongPictureItem::setSource(const QString& s) {
    if (s == m_source) return;
    m_source = s;
    emit sourceChanged();
    load();
}

void SongPictureItem::load() {
    m_picture = m_source.isEmpty() ? nullptr : known().value(keyOf(m_source));
    if (!m_picture && !m_source.isEmpty())
        later(this, [this, asked = m_source] {
            if (asked != m_source) return;      // the item shows something else by now
            m_picture = pictureOf(asked);
            emit pictureChanged();
            update();
        });
    emit pictureChanged();
    update();
}

void SongPictureItem::paint(QPainter* p) {
    if (empty()) return;
    const SongPicture& s = *m_picture;
    // Few tracks do not make thick bars: they stay in the middle
    const double row = std::min(height() / s.rows, 16.0), top = (height() - row * s.rows) / 2, gap = row > 4 ? 1.0 : 0.5, inside = row - gap;
    const auto x = [&](int tick) { return width() * tick / s.length; };
    const bool dark = Theme::c().dark;
    for (const auto& m : s.marks) {
        const double left = x(m.from), y = top + m.row * row;
        QColor c = m.color;
        if (m.pitch < 0) {
            c.setAlphaF(m.sound ? 0.75f : dark ? 0.22f : 0.28f);
            p->setPen(Qt::NoPen);
            p->setBrush(c);
            p->drawRoundedRect(QRectF(left, y, std::max(1.5, x(m.to) - left - 1), inside), 1.5, 1.5);
        } else {
            const double thick = std::clamp(inside / 4, 1.5, 3.0);
            crisp::fill(*p, QRectF(left, y + 1 + (inside - 2 - thick) * (1 - m.pitch), std::max(1.5, x(m.to) - left - 0.5), thick), c);
        }
    }
}

} // namespace halfstar
