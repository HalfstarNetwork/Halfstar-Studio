#pragma once
// The window that builds a song: the plan as QML shows it, and what the user changes in it
#include "SongForm.h"

#include <QObject>
#include <QVariantList>

namespace halfstar {

class SongBuilder : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList forms READ forms NOTIFY changed)                // [{ name, hint }], that of a song that was heard at the end
    Q_PROPERTY(int form READ form WRITE setForm NOTIFY changed)
    Q_PROPERTY(bool shorter READ shorter WRITE setShorter NOTIFY changed)
    Q_PROPERTY(int breath READ breath WRITE setBreath NOTIFY changed)       // 0 none, 1 a beat, 2 a bar, 3 a fill
    Q_PROPERTY(bool after READ after WRITE setAfter NOTIFY changed)
    Q_PROPERTY(bool more READ more NOTIFY changed)                          // the Arrangement holds more than the loop
    Q_PROPERTY(QVariantList rows READ rows NOTIFY changed)                  // [{ name, part, color }]
    Q_PROPERTY(QVariantList sections READ sections NOTIFY changed)          // [{ name, bars, color, cells: [0 out, 1 in, 2 halfway] }]
    Q_PROPERTY(QString length READ length NOTIFY changed)                   // "2:41  ·  88 bars"
    Q_PROPERTY(QStringList names READ names CONSTANT)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)                 // why a finished song gave no form
public:
    explicit SongBuilder(QObject* parent = nullptr) : QObject(parent) {}

    QVariantList forms() const;
    int form() const { return m_form; }
    void setForm(int i);
    bool shorter() const { return m_shorter; }
    void setShorter(bool on);
    int breath() const { return int(m_options.breath); }
    void setBreath(int b);
    bool after() const { return m_options.after; }
    void setAfter(bool on);
    bool more() const { return m_more; }
    QVariantList rows() const;
    QVariantList sections() const;
    QString length() const;
    QStringList names() const;
    QString problem() const { return m_problem; }

    // Reads the loop section; the window opens when something plays there
    void start();
    // The form of a finished song: its file is asked for, or given
    Q_INVOKABLE void chooseSong();
    Q_INVOKABLE bool like(const QString& file);
    Q_INVOKABLE void toggle(int section, int row);          // in, halfway, out
    Q_INVOKABLE void setBars(int section, int bars);
    Q_INVOKABLE void rename(int section, const QString& name);
    Q_INVOKABLE void duplicateSection(int section);
    Q_INVOKABLE void moveSection(int section, int by);
    Q_INVOKABLE void removeSection(int section);
    Q_INVOKABLE void build();

signals:
    void changed();
    void openRequested();

private:
    bool has(int section) const { return section >= 0 && section < int(m_plan.sections.size()); }
    void replan();

    songform::Plan m_plan;
    const songform::Form& formNow() const;

    songform::Options m_options;
    songform::Form m_heard;         // without sections: no song was heard
    QString m_problem;
    int m_form = 0;
    bool m_shorter = false, m_more = false;
    double m_secondsPerBar = 2;
};

} // namespace halfstar
