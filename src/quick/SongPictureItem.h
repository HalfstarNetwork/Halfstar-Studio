#pragma once
// Draws a SongPicture: a project of the disk ("/path/Song.hstudio") or a template ("template:<id>")
#include "CrispItem.h"
#include "core/SongPicture.h"

namespace halfstar {

class SongPictureItem : public CrispItem {
    Q_OBJECT
    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(bool empty READ empty NOTIFY pictureChanged)     // nothing to draw (yet)
public:
    explicit SongPictureItem(QQuickItem* parent = nullptr);
    void paint(QPainter* p) override;
    QString source() const { return m_source; }
    void setSource(const QString& s);
    bool empty() const { return !m_picture || !m_picture->length; }
    // Read once for each version of a file
    static std::shared_ptr<const SongPicture> pictureOf(const QString& source);

signals:
    void sourceChanged();
    void pictureChanged();

private:
    void load();
    QString m_source;
    std::shared_ptr<const SongPicture> m_picture;
};

} // namespace halfstar
