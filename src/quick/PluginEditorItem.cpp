#include "PluginEditorItem.h"

#include "audio/AudioEngine.h"
#include "core/App.h"
#include "vst/EditorWindow.h"

#include <QEvent>
#include <QGuiApplication>
#include <QPainter>
#include <QQuickWindow>
#include <QScreen>
#include <QWindow>
#include <algorithm>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace halfstar {

static constexpr int AWAY = -20000;         // out of the window, where nobody sees it

PluginEditorItem::PluginEditorItem(QQuickItem* parent) : QQuickPaintedItem(parent) {
    connect(&m_clock, &QTimer::timeout, this, &PluginEditorItem::follow);
    m_clock.start(30);
}

PluginEditorItem::~PluginEditorItem() { leave(); }

void PluginEditorItem::setTrackId(int id) {
    if (id == m_track) return;
    leave();
    m_track = id;
    m_failed = false;
    emit shownChanged();
    emit trackIdChanged();
}

void PluginEditorItem::setWanted(bool on) {
    if (on == m_wanted) return;
    m_wanted = on;
    m_failed = false;
    emit shownChanged();
    if (!on) leave();
    emit wantedChanged();
}

void PluginEditorItem::setFrame(QQuickItem* f) {
    if (f == m_frame) return;
    m_frame = f;
    emit frameChanged();
}

EditorWindow* PluginEditorItem::editorOf() const {
    auto* p = m_track ? App::get().engine().trackPlugin(m_track) : nullptr;
    return p ? p->editorWindow() : nullptr;
}

void PluginEditorItem::setState(bool shown, bool apart) {
    if (shown == m_shown && apart == m_apart) return;
    m_shown = shown;
    m_apart = apart;
    emit shownChanged();
}

void PluginEditorItem::openApart() {
    leave();
    if (auto* e = editorOf()) e->open();
    follow();
}

void PluginEditorItem::leave() {
    if (m_editor) {
        m_editor->removeEventFilter(this);
        auto* e = static_cast<EditorWindow*>(m_editor.data());
        if (m_place && e->parentWidget() == m_place.get()) {
            e->closeEditor();
            e->hide();
            e->setParent(nullptr, Qt::Window);
        }
        m_editor = nullptr;
    }
    if (m_place) {
        // Out of the window of the application first, which would take it along when it closes
        if (auto* w = m_place->windowHandle()) w->setParent(nullptr);
        m_place.reset();
    }
    if (m_home) m_home->removeEventFilter(this);
    m_home = nullptr;
    m_picture = {};
    m_away = false;
    setImplicitSize(0, 0);
    setState(false, m_apart);
}

// Something drawn by Qt Quick that is above this place: menus, dialogs, hints
bool PluginEditorItem::covered(const QRectF& where) const {
    for (const QQuickItem* layer : window()->contentItem()->childItems()) {
        if (!layer->inherits("QQuickOverlay") || !layer->isVisible()) continue;
        for (const QQuickItem* over : layer->childItems())
            if (over->isVisible() && over->opacity() > 0 && over->mapRectToScene(QRectF(0, 0, over->width(), over->height())).intersects(where)) return true;
    }
    return false;
}

void PluginEditorItem::follow() {
    QQuickWindow* home = window();
    // Not behind the welcome screen, nor in a tab that is not looked at
    const bool seen = home && home->isVisible() && isVisible() && isEnabled() && m_wanted;
    if (m_editor && !seen && ++m_hidden > 1000) { leave(); return; }        // half a minute later it stops working
    if (seen) m_hidden = 0;
    if (!m_editor && m_place) leave();      // the plugin is gone, or another one plays
    if (!m_editor) {
        if (!seen) return;
        auto* e = editorOf();
        if (!e) {       // still loading, or a plugin that has no editor
            setState(false, false);
            if (!m_failed && App::get().engine().trackPlugin(m_track)) { m_failed = true; emit shownChanged(); }
            return;
        }
        if (e->isOpen() && !e->isInside()) { setState(false, true); return; }      // its own window is open: it stays there
        setState(m_shown, false);
        if (m_failed) return;
        m_place = std::make_unique<QWidget>(nullptr, Qt::Window | Qt::FramelessWindowHint);
        m_place->setAttribute(Qt::WA_NativeWindow);
        m_place->winId();
        m_place->windowHandle()->setParent(home);
        m_place->setGeometry(AWAY, 0, 10, 10);
        m_place->show();
        m_home = home;
        home->installEventFilter(this);
        m_editor = e;
        if (!e->openIn(m_place.get())) { leave(); m_failed = true; emit shownChanged(); return; }        // the button still opens a window
        e->installEventFilter(this);
        setImplicitSize(e->width(), e->height());
        m_filled = {};
        setState(true, false);
        return;         // it takes its place at the next turn, once the page knows its size
    }
    auto* e = static_cast<EditorWindow*>(m_editor.data());
    if (editorOf() != e || !e->isInside()) { leave(); return; }

    // As large as the page allows. While the window is being resized, it waits for the hand to stop
    if (m_frame && seen) {
        const QSize room(int(m_frame->width()), int(m_frame->height()));
        m_steady = room == m_room ? m_steady + 1 : 0;
        m_room = room;
        if (room != m_filled && m_steady >= (m_filled.isEmpty() ? 1 : 4)) {
            m_filled = room;
            e->fill(room);
            setImplicitSize(e->width(), e->height());
            return;
        }
    }

    const QRectF whole = mapRectToScene(QRectF(0, 0, width(), height()));
    QRectF part = whole.intersected(QRectF(0, 0, home ? home->width() : 0, home ? home->height() : 0));
    if (m_frame) part = part.intersected(m_frame->mapRectToScene(QRectF(0, 0, m_frame->width(), m_frame->height())));
    const bool away = !seen || part.width() < 1 || part.height() < 1 || covered(part);
    if (away != m_away) {
        if (away && seen && m_place->screen()) {
            QImage picture = m_place->screen()->grabWindow(e->winId()).toImage();
            // Some draw in a way that cannot be photographed: better nothing than a black square
            bool plain = picture.isNull();
            if (!plain) {
                plain = true;
                const QRgb first = picture.pixel(0, 0);
                for (int y = 0; plain && y < picture.height(); y += 7) for (int x = 0; plain && x < picture.width(); x += 7) plain = picture.pixel(x, y) == first;
            }
            m_picture = plain ? QImage() : picture;
        }
        m_away = away;
        update();
    }
    const QRect cut = part.toRect();
    const QRect place = away ? QRect(AWAY, 0, std::max(1, m_place->width()), std::max(1, m_place->height())) : cut;
    if (m_place->geometry() != place) m_place->setGeometry(place);
    if (!away) if (const QPoint at = (whole.topLeft() - QPointF(cut.topLeft())).toPoint(); e->pos() != at) e->move(at);
}

void PluginEditorItem::paint(QPainter* p) {
    if (!m_away || m_picture.isNull()) return;
    p->setRenderHint(QPainter::SmoothPixmapTransform);
    p->drawImage(QRectF(0, 0, width(), height()), m_picture);
}

bool PluginEditorItem::eventFilter(QObject* o, QEvent* e) {
    if (o == m_editor && e->type() == QEvent::Resize) setImplicitSize(m_editor->width(), m_editor->height());
    // The plugin had the keyboard: a click elsewhere gives it back to the application
    if (o == m_home && e->type() == QEvent::MouseButtonPress) {
#ifdef _WIN32
        const HWND own = reinterpret_cast<HWND>(m_home->winId());
        if (GetFocus() != own) SetFocus(own);
#else
        if (QGuiApplication::focusWindow() != m_home) m_home->requestActivate();
#endif
    }
    return QQuickPaintedItem::eventFilter(o, e);
}

void PluginEditorItem::itemChange(ItemChange change, const ItemChangeData& data) {
    if (change == ItemSceneChange && data.window != m_home) leave();
    QQuickPaintedItem::itemChange(change, data);
}

} // namespace halfstar
