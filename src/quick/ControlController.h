#pragma once
// QML singleton "Control": macros, LFOs and MIDI controllers of the project
#include <QObject>
#include <QString>
#include <QVariantList>
#include <functional>

namespace halfstar {

class Project;

class ControlController : public QObject {
    Q_OBJECT
    // [{ id, name, targets: [{ param, label, from, to, range }] }]: from and to in percent
    Q_PROPERTY(QVariantList macros READ macros NOTIFY changed)
    Q_PROPERTY(QVariantList lfos READ lfos NOTIFY changed)      // [{ id, param, label, on, prefix }]
    Q_PROPERTY(QVariantList links READ links NOTIFY changed)    // [{ param, label, controller }]
    Q_PROPERTY(QString learning READ learning NOTIFY changed)   // the setting that waits for a controller, or ""
    Q_PROPERTY(QString show READ show WRITE setShow NOTIFY showChanged)     // what has just been made there: "lfo:<setting>" or "macro:<setting>"
public:
    explicit ControlController(QObject* parent = nullptr);
    QVariantList macros() const { return m_macros; }
    QVariantList lfos() const { return m_lfos; }
    QVariantList links() const { return m_links; }
    QString learning() const { return m_learning; }
    QString show() const { return m_show; }
    void setShow(const QString& what) { if (what != m_show) { m_show = what; emit showChanged(); } }

    Q_INVOKABLE void renameMacro(int macro, const QString& name);
    Q_INVOKABLE void unlinkMacro(int macro, const QString& param);
    Q_INVOKABLE void setRange(int macro, const QString& param, double from, double to, bool commit);
    Q_INVOKABLE void setLfoOn(int id, bool on);
    Q_INVOKABLE void removeLfo(int id);
    Q_INVOKABLE void learnMacro(int macro);
    Q_INVOKABLE void cancelLearning();
    Q_INVOKABLE void forget(const QString& param);

signals:
    void changed();
    void showChanged();

private:
    void rebuild();
    void edit(const QString& label, const std::function<void(Project&)>& fn);
    QVariantList m_macros, m_lfos, m_links;
    QString m_learning, m_show;
};

} // namespace halfstar
