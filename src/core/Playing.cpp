#include "Playing.h"
#include "App.h"

#include <QSettings>
#include <algorithm>
#include <cmath>

namespace halfstar {

Playing& Playing::instance() {
    static Playing p;
    return p;
}

Playing::Playing() {
    const QSettings s;
    m_inScale = s.value("playing/inScale", false).toBool();
    m_touch = std::clamp(s.value("playing/touch", int(Normal)).toInt(), 0, TouchCount - 1);
    auto& a = App::get();
    connect(&a, &App::projectChanged, this, &Playing::look);
    connect(&a, &App::trackSelected, this, &Playing::look);
    look();
}

void Playing::look() {
    auto& a = App::get();
    auto g = a.project().lock();
    const Project& p = a.project();
    const Track* t = a.project().track(a.selectedTrack());
    int notes = 0;
    if (p.scale != ScaleType::None && !(t && t->type == InstrumentType::DrumPads))
        for (int k = 0; k < 12; ++k) if (noteInScale(k, p.scaleRoot, p.scale)) notes |= 1 << k;
    m_notes = notes ? notes : 0xfff;
}

void Playing::setOctave(int o) {
    o = std::clamp(o, -3, 3);
    if (o == m_octave) return;
    m_octave = o;
    emit changed();
}
void Playing::setInScale(bool on) {
    m_inScale = on;
    QSettings().setValue("playing/inScale", on);
    emit changed();
}
void Playing::setTouch(int t) {
    m_touch = std::clamp(t, 0, TouchCount - 1);
    QSettings().setValue("playing/touch", m_touch.load());
    emit changed();
}

int Playing::repeat() const { return App::get().engine().noteRepeat(); }
void Playing::setRepeat(int ticks) {
    App::get().engine().setNoteRepeat(ticks);
    emit changed();
}

int Playing::key(int key) const {
    const int notes = m_notes;
    if (!m_inScale) return key;
    for (int d = 0; d < 12; ++d)
        for (const int k : { key - d, key + d }) if (k >= 0 && k <= 127 && notes >> (k % 12) & 1) return k;
    return key;
}

float Playing::velocity(float v) const {
    v = std::clamp(v, 0.f, 1.f);
    switch (m_touch) {
    case Light: return std::pow(v, 0.6f);       // soft hands are heard
    case Heavy: return std::pow(v, 1.6f);
    case Always: return v > 0 ? 0.8f : 0.f;
    default: return v;
    }
}

} // namespace halfstar
