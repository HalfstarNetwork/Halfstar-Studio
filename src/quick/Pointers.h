#pragma once
// QML singleton "Pointers": gives an item one of our mouse pointers (see ui/Cursors.h)
#include "ui/Cursors.h"

#include <QObject>
#include <QQuickItem>

namespace halfstar {

class Pointers : public QObject {
    Q_OBJECT
public:
    explicit Pointers(QObject* parent = nullptr) : QObject(parent) {}
    // "pointer", "grab", "grabbing", "size-v"...; anything else: the arrow
    Q_INVOKABLE void use(QQuickItem* item, const QString& name) const { if (item) item->setCursor(cursors::of(cursors::named(name))); }
};

} // namespace halfstar
