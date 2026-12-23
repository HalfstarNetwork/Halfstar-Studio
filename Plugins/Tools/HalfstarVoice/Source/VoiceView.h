// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// The notes of the selected audio clip on a keyboard, over the bars of the song. The outline is the
// voice as it will be heard; the thin line is what was sung
#include "audio/Voice.h"
#include "quick/CanvasItem.h"

#include <functional>
#include <memory>
#include <set>

namespace halfstar {

class VoiceView : public CanvasItem {
    Q_OBJECT
    Q_PROPERTY(QString name READ name NOTIFY stateChanged)          // of the clip; empty: none
    Q_PROPERTY(QString message READ message NOTIFY stateChanged)    // what to do, when there is nothing to show
    Q_PROPERTY(bool ready READ ready NOTIFY stateChanged)
    Q_PROPERTY(bool moved READ moved NOTIFY stateChanged)           // one of the picked notes is, or of all
    Q_PROPERTY(int picked READ picked NOTIFY stateChanged)
    Q_PROPERTY(double vibrato READ vibrato NOTIFY stateChanged)     // percent of what was sung
public:
    explicit VoiceView(QQuickItem* parent = nullptr);
    static constexpr int KEYS_W = 58, RULER_H = 24, LOW = 28, HIGH = 96;    // E1 to C7

    QString name() const { return m_name; }
    QString message() const;
    bool ready() const { return !m_notes.empty(); }
    bool moved() const;
    int picked() const { return int(selection.size()); }
    double vibrato() const;

    // On the picked notes, or on all of them
    Q_INVOKABLE void toKeys(double strength);   // to the nearest key, of the scale of the project
    Q_INVOKABLE void setVibrato(double percent, bool done);
    Q_INVOKABLE void asSung();
    void transpose(int semitones);

    const std::vector<VoiceNote>& notes() const { return m_notes; }
    void wait();                                // until the clip has been heard (tests)
    std::set<int> selection;

    QSize contentSize() const override;
    int leftMargin() const override { return KEYS_W; }
    int topMargin() const override { return RULER_H; }
    double xOf(double tick) const { return KEYS_W + (tick - m_from) * m_scale; }
    double yOf(double pitch) const { return RULER_H + (HIGH - pitch) * m_keyH; }      // middle of a key
    double tickOf(double seconds) const;

signals:
    void stateChanged();

protected:
    void paintCanvas(QPainter& p, const QRect& vis) override;
    void canvasPress(QMouseEvent*) override;
    void canvasMove(QMouseEvent*) override;
    void canvasRelease(QMouseEvent*) override;
    void canvasDoubleClick(QMouseEvent*) override;
    void canvasContextMenu(const QPoint& contentPos, const QPoint& globalPos) override;
    QString canvasHint(const QPointF& pos, QRectF* part) const override;
    void keyPressEvent(QKeyEvent*) override;
    void geometryChange(const QRectF& n, const QRectF& o) override;
    double* zoomValue(Qt::Orientation o) override { return o == Qt::Horizontal ? &m_scale : &m_keyH; }
    std::pair<double, double> zoomRange(Qt::Orientation o) const override { return o == Qt::Horizontal ? std::pair(0.05, 8.0) : std::pair(8.0, 40.0); }
    double zoomDefault(Qt::Orientation o) const override { return o == Qt::Horizontal ? 1.0 : 16.0; }

private:
    void follow();              // the selected clip
    void heard();               // its notes are known
    void showVoice();
    bool visible(const VoiceNote& n) const;
    int noteAt(const QPointF& p) const;
    std::vector<int> chosen() const;
    void edit(const std::function<void(VoiceNote&)>& fn, const QString& label);    // empty label: not finished
    void store(const QString& label);

    int m_clip = 0;
    Clip m_shown;               // as it was last seen
    QString m_name, m_path;
    double m_bpm = 120, m_from = 0, m_to = 0;       // ticks
    std::shared_ptr<const voice::Contour> m_contour;
    std::vector<voice::Sung> m_sung;
    std::vector<VoiceNote> m_notes, m_before;
    bool m_listening = false, m_toShow = false;
    int m_asked = 0;
    double m_scale = 1.0, m_keyH = 16;

    enum class Drag { None, Move, Band, Seek } m_drag = Drag::None;
    QPointF m_press, m_at;
    int m_grabbed = -1;
    bool m_changed = false;
    std::set<int> m_bandStart;
    double m_playhead = -1;
};

} // namespace halfstar
