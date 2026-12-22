#pragma once
// The editor of a VST plugin, inside the Instrument window. The plugin draws in a window of the system,
// which is always above what Qt Quick draws: it is moved out of the way when a menu or a dialog comes
// over it, and a picture of it stays meanwhile
#include <QImage>
#include <QPointer>
#include <QQuickPaintedItem>
#include <QTimer>
#include <memory>

namespace halfstar {

class EditorWindow;

class PluginEditorItem : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(int trackId READ trackId WRITE setTrackId NOTIFY trackIdChanged)
    Q_PROPERTY(bool wanted READ wanted WRITE setWanted NOTIFY wantedChanged)        // turned on in the settings
    Q_PROPERTY(bool shown READ shown NOTIFY shownChanged)           // it is here: not in its own window, and it has one
    Q_PROPERTY(bool apart READ apart NOTIFY shownChanged)           // it is in its own window
    Q_PROPERTY(bool failed READ failed NOTIFY shownChanged)         // it could not open here
    Q_PROPERTY(QQuickItem* frame READ frame WRITE setFrame NOTIFY frameChanged)     // what is outside of it is cut
public:
    explicit PluginEditorItem(QQuickItem* parent = nullptr);
    ~PluginEditorItem() override;
    int trackId() const { return m_track; }
    void setTrackId(int id);
    bool wanted() const { return m_wanted; }
    void setWanted(bool on);
    bool shown() const { return m_shown; }
    bool apart() const { return m_apart; }
    bool failed() const { return m_failed; }
    QQuickItem* frame() const { return m_frame; }
    void setFrame(QQuickItem* f);
    Q_INVOKABLE void openApart();
    void paint(QPainter* p) override;

signals:
    void trackIdChanged();
    void wantedChanged();
    void shownChanged();
    void frameChanged();

protected:
    bool eventFilter(QObject* o, QEvent* e) override;
    void itemChange(ItemChange change, const ItemChangeData& data) override;

private:
    EditorWindow* editorOf() const;
    void follow();          // everything that may have changed since the last time
    bool covered(const QRectF& where) const;
    void leave();           // gives the editor back
    void setState(bool shown, bool apart);

    int m_track = 0;
    bool m_wanted = false, m_shown = false, m_apart = false, m_failed = false, m_away = false;
    QPointer<QQuickItem> m_frame;
    QPointer<QQuickWindow> m_home;
    std::unique_ptr<QWidget> m_place;       // cuts what is out of the frame
    QPointer<QWidget> m_editor;
    QImage m_picture;
    QTimer m_clock;
    QSize m_room, m_filled;                 // that there is, and that it was told about
    int m_steady = 0;                       // turns of the clock since the room changed
    int m_hidden = 0;                       // turns of the clock since it was last seen
};

} // namespace halfstar
