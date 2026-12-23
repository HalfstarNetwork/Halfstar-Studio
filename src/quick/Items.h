#pragma once
// Custom-painted controls and models for the Qt Quick interface.
#include "core/Params.h"

#include <QAbstractListModel>
#include <QPoint>
#include "CrispItem.h"

namespace halfstar {

// ---------------------------------------------------------------------------
// Rotary knob bound to a parameter ("tr/3/pan", "fx/2/7/0"...)
// ---------------------------------------------------------------------------
class KnobItem : public CrispItem {
    Q_OBJECT
    Q_PROPERTY(QString paramId READ paramId WRITE setParamId NOTIFY paramIdChanged)
    Q_PROPERTY(QString label READ label WRITE setLabel NOTIFY labelChanged)
    Q_PROPERTY(bool compact READ compact WRITE setCompact NOTIFY compactChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(double value READ value WRITE setValue NOTIFY valueChanged)
    Q_PROPERTY(double from READ from NOTIFY paramIdChanged)
    Q_PROPERTY(double to READ to NOTIFY paramIdChanged)
public:
    explicit KnobItem(QQuickItem* parent = nullptr);
    QString paramId() const { return m_paramId; }
    void setParamId(const QString& id);
    QString label() const { return m_label; }
    void setLabel(const QString& l) { m_customLabel = l; m_label = l; update(); emit labelChanged(); }
    bool compact() const { return m_compact; }
    void setCompact(bool c);
    QColor color() const { return m_color; }
    void setColor(const QColor& c) { m_color = c; update(); emit colorChanged(); }
    double value() const { return m_value; }
    void setValue(double v);        // by hand, as with the mouse
    double from() const { return m_info.min; }
    double to() const { return m_info.max; }
    void paint(QPainter* p) override;

signals:
    void paramIdChanged();
    void labelChanged();
    void compactChanged();
    void colorChanged();
    void valueChanged();

protected:
    void describe() override;
    void keyPressEvent(QKeyEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void mouseDoubleClickEvent(QMouseEvent* e) override;
    void wheelEvent(QWheelEvent* e) override;
    void hoverEnterEvent(QHoverEvent* e) override;
    void hoverLeaveEvent(QHoverEvent* e) override;

private:
    void paintName(QPainter* p, double top) const;
    float norm() const { return m_info.toNorm(m_value); }
    void setNorm(float n);
    void refresh();
    void write();
    void reset();
    void menu(const QPoint& at);
    void paintKnob(QPainter* p);
    QString valueText() const;
    bool m_linked = false;
    QString m_paramId, m_label, m_customLabel;
    ParamInfo m_info;
    float m_value = 0.f;
    bool m_compact = false;
    bool m_dragging = false;
    QPointF m_last;
    float m_dragNorm = 0.f;
    QColor m_color;
};

// ---------------------------------------------------------------------------
// Console fader of a track, with its dB scale and stereo meter
// ---------------------------------------------------------------------------
class FaderItem : public CrispItem {
    Q_OBJECT
    Q_PROPERTY(int trackId READ trackId WRITE setTrackId NOTIFY trackIdChanged)
    Q_PROPERTY(QString readout READ readout NOTIFY readoutChanged)
    Q_PROPERTY(double value READ value WRITE setValue NOTIFY readoutChanged)     // dB
    Q_PROPERTY(double from READ from CONSTANT)
    Q_PROPERTY(double to READ to CONSTANT)
public:
    explicit FaderItem(QQuickItem* parent = nullptr);
    int trackId() const { return m_track; }
    void setTrackId(int id);
    QString readout() const;
    double value() const;
    void setValue(double db);
    double from() const { return -90; }
    double to() const { return 3; }
    void paint(QPainter* p) override;

signals:
    void trackIdChanged();
    void readoutChanged();

protected:
    void describe() override;
    void keyPressEvent(QKeyEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void mouseDoubleClickEvent(QMouseEvent* e) override;
    void wheelEvent(QWheelEvent* e) override;
    void hoverEnterEvent(QHoverEvent* e) override;
    void hoverLeaveEvent(QHoverEvent* e) override;

private:
    void setGain(float g, bool write);
    void readGain();
    QRectF travel() const;
    float yForPos(float p) const;
    float posForY(float y) const;
    int m_track = -1;
    float m_gain = 1.f;
    bool m_drag = false;
    float m_grabOffset = 0, m_lastY = 0;
    float m_level[2] = { 0, 0 }, m_hold[2] = { 0, 0 };
    int m_holdAge[2] = { 0, 0 };
};

// ---------------------------------------------------------------------------
// The tracks of the project (sequencer rows, arrangement lanes, mixer strips)
// ---------------------------------------------------------------------------
class TrackListModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(bool includeMaster READ includeMaster WRITE setIncludeMaster NOTIFY includeMasterChanged)
    Q_PROPERTY(bool foldGroups MEMBER m_fold NOTIFY includeMasterChanged)    // leaves out what is in a folded group
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Role { IdRole = Qt::UserRole + 1, NameRole, ColorRole, KindRole, KindLabelRole, NumberRole, MutedRole, SoloRole,
                SelectedRole, IsMasterRole, IsInstrumentRole, IsGroupRole, FoldedRole, GroupColorsRole, CurrentRole };
    explicit TrackListModel(QObject* parent = nullptr);
    int rowCount(const QModelIndex& = {}) const override { return int(m_rows.size()); }
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    bool includeMaster() const { return m_master; }
    void setIncludeMaster(bool on) { if (on == m_master) return; m_master = on; reload(); emit includeMasterChanged(); }
    int count() const { return int(m_rows.size()); }

    Q_INVOKABLE void select(int trackId);           // those that are picked with it stay picked
    Q_INVOKABLE void pick(int trackId);             // a click, with the keys that are held
    Q_INVOKABLE void setMuted(int trackId, bool on);
    Q_INVOKABLE void setSolo(int trackId, bool on);
    Q_INVOKABLE void move(int trackId, int beforeId);   // visual order (0 = at the end)
    Q_INVOKABLE void showMenu(int trackId);          // context menu at the cursor
    Q_INVOKABLE void showAddMenu();                  // "add track" menu at the cursor
    Q_INVOKABLE void dropOn(int trackId, const QStringList& items);   // Browser drop (0 = new track)
    Q_INVOKABLE void openInstrument(int trackId);
    Q_INVOKABLE void fold(int trackId, bool folded);

signals:
    void includeMasterChanged();
    void countChanged();

private:
    struct Row { int id; QString name; QColor color; int kind; QString kindLabel; int number; bool muted, solo, master, instrument; bool group = false, folded = false; QVariantList groups = {}; };
    void reload();
    std::vector<Row> m_rows;
    bool m_master = false, m_fold = false;
};

} // namespace halfstar
