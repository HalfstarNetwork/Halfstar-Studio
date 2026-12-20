#pragma once
#include <QWidget>
#include <functional>

namespace halfstar {

// Horloge commune de rafraîchissement de l'interface (~30 i/s)
class UiClock : public QObject {
    Q_OBJECT
public:
    static UiClock& instance();
signals:
    void tick();
private:
    UiClock();
};

// Vu-mètre stéréo (crêtes, en dB), vertical ou horizontal
class Meter : public QWidget {
    Q_OBJECT
public:
    explicit Meter(QWidget* parent = nullptr, Qt::Orientation o = Qt::Vertical);
    // Source des niveaux : renvoie la crête linéaire du canal 0/1
    void setSource(std::function<float(int)> src) { m_src = std::move(src); }
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent*) override;

private:
    std::function<float(int)> m_src;
    Qt::Orientation m_orient;
    float m_level[2] = { 0, 0 };
    float m_hold[2] = { 0, 0 };
    int m_holdAge[2] = { 0, 0 };
};

} // namespace halfstar
