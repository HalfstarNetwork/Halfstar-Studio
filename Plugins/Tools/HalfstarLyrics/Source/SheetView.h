// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// The chord sheet of the song, on the screen as it will be on paper
#include "Sheet.h"
#include "quick/CanvasItem.h"

namespace halfstar::lyrics {

class SheetView : public CanvasItem {
    Q_OBJECT
    Q_PROPERTY(bool chords READ chords WRITE setChords NOTIFY optionsChanged)
    Q_PROPERTY(int capo READ capo WRITE setCapo NOTIFY optionsChanged)
    Q_PROPERTY(bool hasChords READ hasChords NOTIFY sheetChanged)       // some were found in the song
public:
    explicit SheetView(QQuickItem* parent = nullptr);
    QSize contentSize() const override;
    bool chords() const { return m_chords; }
    void setChords(bool on);
    int capo() const { return m_capo; }
    void setCapo(int frets);
    bool hasChords() const { return m_hasChords; }
    const Sheet& sheet() const { return m_sheet; }

    Q_INVOKABLE void save(const QString& format);       // "pdf" or "cho"
    Q_INVOKABLE void zoomToFit() override;

signals:
    void optionsChanged();
    void sheetChanged();

protected:
    static constexpr int GAP = 18;
    static constexpr double USUAL = 1.3;
    void geometryChange(const QRectF& n, const QRectF& o) override;
    void paintCanvas(QPainter& p, const QRect& vis) override;
    double* zoomValue(Qt::Orientation o) override { return o == Qt::Horizontal ? &m_scale : nullptr; }
    std::pair<double, double> zoomRange(Qt::Orientation) const override { return { 0.5, 3.0 }; }
    double zoomDefault(Qt::Orientation) const override { return USUAL; }
    void itemChange(ItemChange change, const ItemChangeData& data) override;

private:
    void rebuild();
    Sheet m_sheet;
    SheetPages m_pages;
    double m_scale = USUAL, m_ownScale = USUAL;     // the size now, and the one chosen here
    bool m_chords = true, m_hasChords = false, m_stale = true;
    int m_capo = 0;
};

} // namespace halfstar::lyrics
