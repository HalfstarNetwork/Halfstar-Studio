#pragma once
// QML singleton "Section": the bars shown by the Sequencer and the Piano roll
#include <QObject>
#include <QString>

namespace halfstar {

class SectionController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString text READ text NOTIFY changed)
    Q_PROPERTY(int bars READ bars NOTIFY changed)
public:
    explicit SectionController(QObject* parent = nullptr);
    QString text() const;
    int bars() const;
    Q_INVOKABLE void step(int direction);    // previous / next bars of the song
    Q_INVOKABLE void setBars(int bars);

signals:
    void changed();
};

} // namespace halfstar
