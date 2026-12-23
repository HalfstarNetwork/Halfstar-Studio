#pragma once
// Look of the Arrangement: the colours of the timeline and how a clip is drawn.
// ArrangementView decides where things are; everything about their appearance is here.
#include "core/Project.h"
#include "ui/Theme.h"

#include <QPainter>
#include <functional>

namespace halfstar {

struct ArrangementStyle {
    static ArrangementStyle current();   // for the theme in use

    // Timeline: neutral, darker than the panels in both modes, so that clips carry the colour
    QColor lane, laneShade;       // every other group of four bars is shaded
    QColor laneSelected;          // veil over the selected track
    QColor lineGroup, lineBar, lineBeat, lineLane;
    QColor ruler, rulerText, rulerDim;
    QColor loopFill, loopEdge;    // loop section, in the ruler
    QColor outside;               // veil outside the loop section
    QColor header, headerSelected, headerLine;
    bool dark = true;

    // Colours of a clip, from the colour of its track
    struct ClipColors { QColor band, bandInk, body, content, edge; };
    ClipColors clip(const QColor& track, bool muted) const;
};

class ClipPainter {
public:
    // xOf: tick of the project -> x
    ClipPainter(QPainter& p, const ArrangementStyle& style, double pxPerTick, std::function<double(double)> xOf)
        : m_p(p), m_style(style), m_px(pxPerTick), m_xOf(std::move(xOf)) {}

    static constexpr double BAND_H = 14;
    void frame(const QRectF& r, const ArrangementStyle::ClipColors& c, const QString& title, bool selected, double titleLeft);
    void notes(const QRectF& r, const ArrangementStyle::ClipColors& c, const Clip& clip, const Pattern& pattern, const QRectF& visible);
    void marks(const QRectF& r, const ArrangementStyle::ClipColors& c, const Clip& clip, const Pattern& pattern, const QRectF& visible);    // the notes themselves
    void audio(const QRectF& r, const ArrangementStyle::ClipColors& c, const Clip& clip, const std::vector<float>& peaks, double sourceTicks, const QRectF& visible);
    void warpPoints(const QRectF& r, const ArrangementStyle::ClipColors& c, const Clip& clip, bool handles);
    void fades(const QRectF& r, const ArrangementStyle::ClipColors& c, const Clip& clip, bool handles);
    // volume: the line of an audio clip, over its waveform
    void automation(const QRectF& r, const ArrangementStyle::ClipColors& c, const Clip& clip, bool handles, bool volume = false);
    // Where the points of an automation clip are, and the handles that bend the segments
    static QRectF automationArea(const QRectF& r) { return QRectF(r.left() + 2, r.top() + BAND_H + 3, r.width() - 4, r.height() - BAND_H - 5); }
    bool bendHandle(const QRectF& r, const Clip& clip, size_t segment, QPointF* place) const;   // false: none, too small or flat
    // Where the content goes, under the title
    static QRectF inner(const QRectF& r) { return QRectF(r.left() + 1, r.top() + BAND_H + 2, r.width() - 2, r.height() - BAND_H - 4); }

private:
    QPainter& m_p;
    const ArrangementStyle& m_style;
    double m_px;
    std::function<double(double)> m_xOf;
};

} // namespace halfstar
