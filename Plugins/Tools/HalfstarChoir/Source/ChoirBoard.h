#pragma once
// The window of the plugin: which voices, for the picked clip or for all those of its track
#include "Choir.h"

#include <QObject>
#include <QVariantList>

namespace halfstar {

class ChoirBoard : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList parts READ parts NOTIFY changed)       // { name, hint, chosen }
    Q_PROPERTY(bool any READ any NOTIFY changed)
    Q_PROPERTY(int clips READ clips NOTIFY changed)                 // on the track
    Q_PROPERTY(bool whole MEMBER m_whole NOTIFY changed)            // all of them
    Q_PROPERTY(QString sound READ sound NOTIFY changed)
public:
    explicit ChoirBoard(QObject* parent = nullptr) : QObject(parent) {}
    QVariantList parts() const;
    bool any() const { return !m_parts.empty(); }
    int clips() const { return m_count; }
    QString sound() const { return m_sound; }

    void start();                           // on the picked clip
    Q_INVOKABLE void choose(int part, bool on);
    Q_INVOKABLE bool write();

signals:
    void changed();
    void openRequested();

private:
    std::set<int> m_parts { 0, 2 };
    int m_clip = 0, m_count = 0;
    bool m_whole = false;
    QString m_sound;
};

} // namespace halfstar
