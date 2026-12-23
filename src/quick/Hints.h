#pragma once
// Tooltips of the whole window: one place decides when they show, one item draws them
// (HintLayer.qml). Controls use Tip.qml; painted items (knobs, editors) call hover().
//
// A hint is a name, then what it does: "Swing\nDelays every other step". A single line works too.
#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QRectF>
#include <QTimer>

namespace halfstar {

class Hints : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool shown READ shown NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString body READ body NOTIFY changed)
    Q_PROPERTY(QRectF place READ place NOTIFY changed)     // what it is about, in the window
public:
    explicit Hints(QObject* parent = nullptr);
    static Hints* instance();

    bool shown() const { return m_shown; }
    QString title() const { return m_text.section('\n', 0, 0); }
    QString body() const { return m_text.section('\n', 1); }
    QRectF place() const { return m_place; }

    Q_INVOKABLE void enter(QQuickItem* item, const QString& text);
    Q_INVOKABLE void leave(QQuickItem* item);
    // A menu opens over it, or it is being used: put away until the mouse goes to something else
    Q_INVOKABLE void putAway() { hide(); }
    // For painted items: the part under the mouse (item coordinates). Empty text: nothing there.
    void hover(QQuickItem* item, const QString& text, const QRectF& part);

signals:
    void changed();

private:
    void hide();
    QPointer<QQuickItem> m_item;
    QString m_text;
    QRectF m_part, m_place;
    QTimer m_delay, m_warm;     // m_warm: a hint was just shown, the next one comes at once
    bool m_shown = false;
};

} // namespace halfstar
