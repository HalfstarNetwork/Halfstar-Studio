#pragma once
// Graph of an effect, above its knobs: the curve of an equalizer over the live spectrum with a
// point to drag for each band, or the curve of a compressor and how much it holds back
#include "CrispItem.h"
#include "SpectrumAnalyser.h"
#include "audio/EffectProbe.h"
#include "core/EffectGraph.h"

#include <array>

namespace halfstar {

class EffectGraphItem : public CrispItem {
    Q_OBJECT
    Q_PROPERTY(int effectType READ effectType WRITE setEffectType NOTIFY effectChanged)
    Q_PROPERTY(QString prefix READ prefix WRITE setPrefix NOTIFY effectChanged)     // "fx/<track>/<uid>/"
    Q_PROPERTY(QString kind READ kind NOTIFY effectChanged)                         // "", "eq", "dynamics", "reduction", "filter", "bands", "decay", "tuner" or "measured"
    Q_PROPERTY(int band READ band WRITE setBand NOTIFY bandChanged)                 // the selected one, -1: none
    // Parameters shown under the graph: the group of the selected band, when each band has its own
    Q_PROPERTY(QStringList hiddenGroups READ hiddenGroups NOTIFY bandChanged)
    Q_PROPERTY(bool canAdd READ canAdd NOTIFY bandsChanged)
public:
    explicit EffectGraphItem(QQuickItem* parent = nullptr);
    int effectType() const { return m_type; }
    void setEffectType(int type);
    QString prefix() const { return m_prefix; }
    void setPrefix(const QString& prefix);
    QString kind() const { return kindOf(m_type); }
    static QString kindOf(int effectType);
    int band() const { return m_band; }
    void setBand(int band);
    QStringList hiddenGroups() const;
    bool canAdd() const { return freeBand() >= 0; }
    Q_INVOKABLE void addBand() { addBandAt(1000, 0); }

    bool drawn() const { return !m_probe.picture().left.empty(); }    // measured: there is a picture
    void paint(QPainter* p) override;
    // Where a point is (item coordinates); none: a null point
    QPointF pointOf(int band) const;
    void refresh();         // reads the project again

signals:
    void effectChanged();
    void bandChanged();
    void bandsChanged();    // one was added or removed

protected:
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void mouseDoubleClickEvent(QMouseEvent* e) override;
    void wheelEvent(QWheelEvent* e) override;
    void hoverMoveEvent(QHoverEvent* e) override;
    void hoverLeaveEvent(QHoverEvent* e) override;

private:
    // Handles of a compressor, numbered like the bands of an equalizer
    enum { Threshold = 0, Ratio = 1 };
    void load();
    void tick();
    bool overSpectrum() const;
    int pointCount() const;
    std::array<int, 2> paramsOf(int band) const;    // moved by going sideways, and up or down (-1: nothing)
    void paintSpectrum(QPainter& p);
    void paintFilter(QPainter& p);
    void paintBands(QPainter& p);
    void paintEq(QPainter& p);
    void paintCurve(QPainter& p, const QRectF& r);
    void paintDecay(QPainter& p);
    void paintTuner(QPainter& p);
    void paintMeasured(QPainter& p);
    void measure();
    void paintReduction(QPainter& p, const QRectF& r);
    void paintPoint(QPainter& p, int band, const QColor& c);
    QRectF curveArea() const;
    double xOf(double hz) const;
    double hzAt(double x) const;
    double yOf(double db) const;
    double dbAt(double y) const;
    int pointAt(const QPointF& pos) const;
    int freeBand() const;
    void addBandAt(double hz, double db);
    void removeBand(int band);
    void drag(const QPointF& pos, Qt::KeyboardModifiers mods);
    void set(int param, float value);       // without a step in the history
    void showMenu(int band);
    QString describe(int band) const;
    std::array<int, 2> ids() const;         // track, effect

    int m_type = -1;
    QString m_prefix;
    const EffectGraph* m_graph = nullptr;
    const std::vector<ParamInfo>* m_infos = nullptr;
    std::vector<float> m_values;
    QString m_file;                         // the sound it was given
    float m_key = 0;                        // tuner: the note that is heard, 0 when there is none
    bool m_on = true;
    int m_band = -1, m_hover = -1, m_drag = -1;
    QPointF m_grab;                         // from the mouse to the point
    bool m_moved = false;
    double m_range = 18;                    // dB up and down
    SpectrumAnalyser m_spectrum;
    int m_frame = 0;
    static constexpr int HISTORY = 180;
    std::array<float, HISTORY> m_reduction {};
    int m_at = 0;
    bool m_still = true;
    EffectProbe m_probe;
    bool m_stale = true;                    // the picture is not the one of these settings
    float m_less = 0;                       // dB, shape: how much is cut now
    double m_bpm = 0, m_beat = -1;          // of the song; where it is in the picture, -1: stopped
};

} // namespace halfstar
