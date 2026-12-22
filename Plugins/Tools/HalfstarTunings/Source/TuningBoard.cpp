#include "TuningBoard.h"
#include "Scales.h"
#include "core/App.h"

#include <QFile>
#include <QFileDialog>
#include <cmath>

namespace halfstar {

TuningBoard::TuningBoard(QObject* parent) : QObject(parent) {
    auto& a = App::get();
    connect(&a, &App::projectChanged, this, &TuningBoard::read);
    connect(&a, &App::trackSelected, this, &TuningBoard::changed);
}

void TuningBoard::read() {
    Tuning now;
    { auto g = App::get().project().lock(); now = App::get().project().tuning; }
    if (now == m_tuning) return;
    m_tuning = now;
    emit changed();
}

// The last one of the list is that of a file, when there is one
int TuningBoard::current() const {
    const auto& all = scales::known();
    for (size_t i = 0; i < all.size(); ++i) if (all[i].tuning.steps == m_tuning.steps) return int(i);
    return int(all.size());
}

QStringList TuningBoard::names() const {
    QStringList out;
    for (const auto& k : scales::known()) out << (k.tuning.steps.empty() ? QStringLiteral("Twelve equal steps") : QStringLiteral("%1 — %2").arg(k.family, k.tuning.name));
    if (current() == out.size()) out << m_tuning.name;
    return out;
}

QString TuningBoard::hint() const {
    const auto& all = scales::known();
    const int i = current();
    return i < int(all.size()) ? all[size_t(i)].hint + QLatin1Char('.') : QStringLiteral("%1 notes until it starts again, one for each key.").arg(m_tuning.steps.size());
}

QVariantList TuningBoard::notes() const {
    QVariantList out;
    const int count = m_tuning.steps.empty() ? 12 : int(m_tuning.steps.size());
    const int first = 60 + m_tuning.root - (m_tuning.root > 6 ? 12 : 0);
    for (int i = 0; i <= count && first + i < 128; ++i) {
        const int key = first + i, name = key % 12;
        out << QVariantMap { { "key", key }, { "name", noteName(key) }, { "cents", int(std::lround(m_tuning.offset(key) * 100)) }, { "black", name == 1 || name == 3 || name == 6 || name == 8 || name == 10 } };
    }
    return out;
}

QString TuningBoard::track() const {
    auto g = App::get().project().lock();
    const Track* t = App::get().project().track(App::get().selectedTrack());
    return t && t->isInstrument() ? t->name : QString();
}

void TuningBoard::set(const Tuning& t, bool done) {
    if (!t.valid()) return;
    auto& a = App::get();
    { auto g = a.project().lock(); a.project().tuning = t; }
    m_tuning = t;
    emit changed();
    if (!done) return;
    a.notifyChanged(false);
    a.commit(QStringLiteral("Tuning"), true);
}

void TuningBoard::choose(int i) {
    const auto& all = scales::known();
    if (i < 0 || i >= int(all.size())) return;
    Tuning t = all[size_t(i)].tuning;
    t.a4 = m_tuning.a4;
    set(t, true);
}

void TuningBoard::setRoot(int root) {
    Tuning t = m_tuning;
    t.root = root;
    set(t, true);
}

void TuningBoard::setA4(double hz, bool done) {
    Tuning t = m_tuning;
    t.a4 = std::round(hz * 10) / 10;
    set(t, done);
}

bool TuningBoard::load(const QString& path) {
    QFile f(path);
    QString error;
    Tuning t;
    if (!f.open(QIODevice::ReadOnly)) error = f.errorString();
    else readScala(f.read(1 << 20), &t, &error);
    if (!error.isEmpty()) { emit App::get().statusMessage(error); return false; }
    t.root = m_tuning.root;
    t.a4 = m_tuning.a4;
    set(t, true);
    return true;
}

void TuningBoard::openFile() {
    const QString f = QFileDialog::getOpenFileName(nullptr, QStringLiteral("Open a Scala file"), QString(), QStringLiteral("Scala scales (*.scl)"));
    if (!f.isEmpty()) load(f);
}

void TuningBoard::play(int key, bool on) { App::get().engine().liveNote(App::get().selectedTrack(), key, on ? 0.8f : 0.f, on, true); }

} // namespace halfstar
