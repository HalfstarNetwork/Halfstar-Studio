#pragma once
// image://icons/<name>/<rrggbb>[/fine]  — the in-house vector icons, in any colour
#include "ui/Icons.h"

#include <QQuickImageProvider>

namespace halfstar {

class IconProvider : public QQuickImageProvider {
public:
    IconProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}
    QImage requestImage(const QString& id, QSize* size, const QSize& requested) override {
        const QString name = id.section('/', 0, 0);
        QString c = id.section('/', 1, 1);
        if (c.isEmpty()) c = QStringLiteral("ffffff");
        const QColor color(c.startsWith('#') ? c : QStringLiteral("#") + c);
        const int px = std::max(16, std::max(requested.width(), requested.height()));
        Icons::Id icon;
        QImage img = Icons::fromName(name, &icon) ? Icons::render(icon, color, px, id.section('/', 2, 2) == QLatin1String("fine")) : QImage(px, px, QImage::Format_ARGB32_Premultiplied);
        if (!Icons::fromName(name, &icon)) img.fill(Qt::transparent);
        if (size) *size = img.size();
        return img;
    }
};

} // namespace halfstar
