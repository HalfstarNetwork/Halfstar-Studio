// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#include "MusicFont.h"

#include <QTransform>

namespace halfstar::score {

static constexpr double kSize = 200;    // read large, then scaled: the font counts four spaces to its size

MusicFont& MusicFont::get() { static MusicFont font; return font; }

bool MusicFont::load(const QString& file) {
    m_paths.clear();
    m_font = QRawFont(file, kSize, QFont::PreferNoHinting);
    return m_font.isValid();
}

const QPainterPath& MusicFont::path(char32_t sign) {
    const auto it = m_paths.find(sign);
    if (it != m_paths.end()) return it->second;
    QPainterPath p;
    if (m_font.isValid()) {
        const auto indexes = m_font.glyphIndexesForString(QString::fromUcs4(&sign, 1));
        if (!indexes.isEmpty() && indexes.first()) p = QTransform::fromScale(4 / kSize, 4 / kSize).map(m_font.pathForGlyph(indexes.first()));
    }
    p.setFillRule(Qt::WindingFill);
    return m_paths.emplace(sign, p).first->second;
}

} // namespace halfstar::score
