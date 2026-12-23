// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#include "SheetView.h"
#include "core/SaveFile.h"
#include "core/App.h"

#include <QFileDialog>
#include <QMessageBox>
#include <QPainter>
#include <QSettings>
#include <cmath>

namespace halfstar::lyrics {

SheetView::SheetView(QQuickItem* parent) : CanvasItem(parent) {
    QSettings s;
    m_chords = s.value(QStringLiteral("lyrics/chords"), true).toBool();
    connect(&App::get(), &App::projectChanged, this, &SheetView::rebuild);
    connect(&App::get(), &App::notesChanged, this, &SheetView::rebuild);
    connect(&Theme::instance(), &Theme::changed, this, &SheetView::rebuild);
}

void SheetView::rebuild() {
    m_stale = !isVisible();             // not in sight: once, when it is shown
    if (m_stale) return;
    SheetOptions o;
    o.artist = QSettings().value(QStringLiteral("export/artist")).toString().trimmed();
    o.capo = m_capo;
    {
        auto g = App::get().project().lock();
        m_sheet = makeSheet(App::get().project(), o);
    }
    m_hasChords = std::any_of(m_sheet.lines.begin(), m_sheet.lines.end(), [](const SheetLine& l) { return !l.chords.empty() || !l.bars.isEmpty(); });
    if (!m_chords) {
        m_sheet.capo = 0;
        for (SheetLine& l : m_sheet.lines) { l.chords.clear(); l.bars.clear(); }
    }
    m_pages.lay(m_sheet);
    contentChanged();
    emit sheetChanged();
}

void SheetView::itemChange(ItemChange change, const ItemChangeData& data) {
    CanvasItem::itemChange(change, data);
    if (change == ItemVisibleHasChanged && data.boolValue) rebuild();       // the name of the artist may have changed too
}

void SheetView::setChords(bool on) {
    if (on == m_chords) return;
    m_chords = on;
    QSettings().setValue(QStringLiteral("lyrics/chords"), on);
    emit optionsChanged();
    rebuild();
}

void SheetView::setCapo(int frets) {
    frets = std::clamp(frets, 0, 11);
    if (frets == m_capo) return;
    m_capo = frets;
    emit optionsChanged();
    rebuild();
}

QSize SheetView::contentSize() const {
    return { int(SheetPages::W * m_scale) + 2 * GAP, int(m_pages.count() * (SheetPages::H * m_scale + GAP)) + GAP };
}

void SheetView::zoomToFit() {
    const double was = m_scale;
    m_scale = std::clamp((width() - 2 * GAP) / SheetPages::W, 0.5, 2.0);
    if (was == m_scale) return;
    contentChanged();
    emit zoomChanged();
}

// The whole width of the page is seen, as long as nobody chose another size
void SheetView::geometryChange(const QRectF& n, const QRectF& o) {
    CanvasItem::geometryChange(n, o);
    if (n.width() < 200 || n.width() == o.width() || m_scale != m_ownScale) return;
    m_scale = m_ownScale = std::clamp((n.width() - 2 * GAP) / SheetPages::W, 0.5, USUAL);
    contentChanged();
    emit zoomChanged();
}

void SheetView::paintCanvas(QPainter& p, const QRect& vis) {
    p.fillRect(vis, Theme::c().dark ? Theme::c().window : Theme::c().panelAlt.darker(108));
    const double w = SheetPages::W * m_scale, h = SheetPages::H * m_scale, x = std::max<double>(GAP, (cw() - w) / 2);
    for (int i = 0; i < m_pages.count(); ++i) {
        const QRectF page(x, GAP + i * (h + GAP), w, h);
        if (!page.intersects(vis)) continue;
        p.fillRect(page, QColor(255, 255, 255));
        p.save();
        p.translate(page.topLeft());
        p.scale(m_scale, m_scale);
        p.setRenderHint(QPainter::Antialiasing);
        m_pages.paint(p, i, {});
        p.restore();
    }
}

void SheetView::save(const QString& format) {
    const bool pdf = format == QLatin1String("pdf");
    const QString title = pdf ? QStringLiteral("Save the sheet as PDF") : QStringLiteral("Save as ChordPro");
    QString path = QFileDialog::getSaveFileName(nullptr, title, App::userDir() + QLatin1Char('/') + m_sheet.title + QLatin1Char('.') + format, pdf ? QStringLiteral("PDF (*.pdf)") : QStringLiteral("ChordPro (*.cho *.pro *.chordpro)"));
    if (path.isEmpty()) return;
    if (QFileInfo(path).suffix().isEmpty()) path += QLatin1Char('.') + format;
    bool ok;
    if (pdf) ok = m_pages.writePdf(path, m_sheet.title);
    else ok = saveFile(path, toChordPro(m_sheet).toUtf8());
    if (ok) emit App::get().statusMessage(QStringLiteral("Sheet saved"));
    else QMessageBox::warning(nullptr, title, QStringLiteral("The file could not be written."));
}

} // namespace halfstar::lyrics
