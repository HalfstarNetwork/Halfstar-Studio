#include "ReferenceController.h"
#include "SpectrumAnalyser.h"
#include "audio/Loudness.h"
#include "core/App.h"
#include "ui/Theme.h"
#include "ui/widgets/Meter.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QPainter>
#include <QPointer>
#include <QSettings>
#include <QThreadPool>
#include <algorithm>
#include <cmath>

namespace halfstar {

ReferenceController::ReferenceController(QObject* parent) : QObject(parent) {
    s_instance = this;
    App::get().engine().matchReference(QSettings().value("mixer/matchReference", true).toBool());
    connect(&App::get(), &App::projectChanged, this, &ReferenceController::follow);
    follow();
}

QString ReferenceController::name() const { return QFileInfo(m_path).completeBaseName(); }
bool ReferenceController::on() const { return App::get().engine().hearsReference(); }
void ReferenceController::setOn(bool on) {
    if (on && !m_sample) return;
    App::get().engine().hearReference(on);
    emit changed();
}
bool ReferenceController::match() const { return App::get().engine().matchesReference(); }
void ReferenceController::setMatch(bool on) {
    App::get().engine().matchReference(on);
    QSettings().setValue("mixer/matchReference", on);
    emit changed();
}
QString ReferenceController::loudness() const {
    if (!m_sample || m_lufs <= -70) return {};
    return QString::number(m_lufs, 'f', 1).replace(QLatin1Char('-'), QChar(0x2212)) + QStringLiteral(" LUFS");
}

void ReferenceController::choose() {
    static const QString key = QStringLiteral("mixer/referenceFolder");
    const QString path = QFileDialog::getOpenFileName(nullptr, QStringLiteral("Song to compare with"), QSettings().value(key).toString(), QStringLiteral("Audio (*.wav *.mp3 *.flac *.ogg *.aif *.aiff)"));
    if (path.isEmpty()) return;
    QSettings().setValue(key, QFileInfo(path).absolutePath());
    setFile(path);
}

void ReferenceController::setFile(const QString& path) {
    auto& a = App::get();
    { auto g = a.project().lock(); a.project().reference = path; }
    emit a.projectChanged();
    a.commit(path.isEmpty() ? QStringLiteral("Remove the reference") : QStringLiteral("Reference song"));
}
void ReferenceController::remove() { setFile({}); }

ReferenceController::Measure ReferenceController::measure(const QString& path) {
    Measure m;
    // Not in the cache of the sounds: a whole song is large, and used here only
    m.sample = SampleCache::decodeFile(path, App::get().engine().sampleRate());
    if (!m.sample || m.sample->frames() < 1) { m.sample = nullptr; return m; }
    const Sample& s = *m.sample;
    const float rate = s.sampleRate;
    Loudness meter;
    meter.prepare(rate);
    constexpr int BLOCK = 4096;
    for (int at = 0; at < s.frames(); at += BLOCK) meter.process(s.left.data() + at, s.right.data() + at, std::min(BLOCK, s.frames() - at));
    m.lufs = meter.integrated();
    m.peak = 0;
    for (size_t i = 0; i < s.left.size(); ++i) m.peak = std::max({ m.peak, std::abs(s.left[i]), std::abs(s.right[i]) });

    // Tone: the average of what is heard, intros and silences left out
    std::vector<float> in(SpectrumAnalyser::SIZE);
    std::vector<std::vector<float>> moments;
    std::vector<double> energy;
    const int hop = std::max(int(in.size()), (s.frames() - int(in.size())) / 600);
    for (int at = 0; at + int(in.size()) <= s.frames(); at += hop) {
        double e = 0;
        for (size_t i = 0; i < in.size(); ++i) { in[i] = (s.left[size_t(at) + i] + s.right[size_t(at) + i]) * 0.5f; e += double(in[i]) * in[i]; }
        moments.push_back(SpectrumAnalyser::decibels(in, rate));
        energy.push_back(e);
    }
    if (moments.empty()) return m;
    const double floor = *std::max_element(energy.begin(), energy.end()) * 0.03;
    m.tone.assign(SpectrumAnalyser::BANDS, 0.f);
    int count = 0;
    for (size_t i = 0; i < moments.size(); ++i) {
        if (energy[i] < floor) continue;
        ++count;
        for (size_t b = 0; b < m.tone.size(); ++b) m.tone[b] += moments[i][b];
    }
    for (float& v : m.tone) v /= float(std::max(1, count));
    return m;
}

void ReferenceController::follow() {
    QString path;
    { auto g = App::get().project().lock(); path = App::get().project().reference; }
    // (another sound card may have another sample rate)
    if (path == m_path && (!m_sample || m_sample->sampleRate == App::get().engine().sampleRate())) return;
    m_path = path;
    m_sample = nullptr;
    m_tone.clear();
    App::get().engine().setReference(nullptr, 0, 1);
    emit changed();
    const int reading = ++m_reading;
    if (path.isEmpty()) return;
    // A song takes a moment to read
    QPointer<ReferenceController> self(this);
    QThreadPool::globalInstance()->start([self, path, reading] {
        Measure m = measure(path);
        QMetaObject::invokeMethod(qApp, [self, m = std::move(m), path, reading] {
            if (!self || self->m_reading != reading) return;
            if (!m.sample) { emit App::get().statusMessage(QStringLiteral("The reference song is missing: %1").arg(QFileInfo(path).fileName())); return; }
            self->m_sample = m.sample;
            self->m_lufs = m.lufs;
            self->m_tone = m.tone;
            App::get().engine().setReference(m.sample, m.lufs, m.peak);
            emit self->changed();
        }, Qt::QueuedConnection);
    });
}

std::vector<float> ReferenceController::tone() const {
    if (!m_sample || m_tone.empty()) return {};
    const float db = 20.f * std::log10(std::max(1e-4f, App::get().engine().referenceGain()));
    std::vector<float> v(m_tone.size());
    for (size_t b = 0; b < v.size(); ++b) v[b] = SpectrumAnalyser::height(m_tone[b] + db);
    return v;
}

// ---------------------------------------------------------------------------
// Waveform
// ---------------------------------------------------------------------------
ReferenceWave::ReferenceWave(QQuickItem* parent) : CrispItem(parent) {
    setAcceptedMouseButtons(Qt::LeftButton);
    if (auto* r = ReferenceController::instance()) connect(r, &ReferenceController::changed, this, [this] { update(); });
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
    connect(&UiClock::instance(), &UiClock::tick, this, [this] {
        const double at = App::get().engine().referencePlace();
        if (isVisible() && std::abs(at - m_shown) * width() > 0.5) update();
    });
}

void ReferenceWave::go(double x) { App::get().engine().setReferencePlace(std::clamp(x / std::max(1.0, width()), 0.0, 0.9999)); update(); }

void ReferenceWave::paint(QPainter* pp) {
    QPainter& p = *pp;
    const auto& t = Theme::c();
    crisp::fill(p, QRectF(0, 0, width(), height()), t.field);
    const auto* r = ReferenceController::instance();
    const SamplePtr s = r ? r->sample() : nullptr;
    if (!s || s->peaks.empty()) return;
    const double at = App::get().engine().referencePlace(), middle = height() / 2;
    m_shown = at;
    QColor later = t.textDim;
    later.setAlpha(120);
    const size_t count = s->peaks.size();
    for (int x = 0; x < int(width()); x += 2) {
        const size_t from = size_t(x / width() * double(count)), to = std::clamp<size_t>(size_t((x + 2) / width() * double(count)), from + 1, count);
        float peak = 0;
        for (size_t i = from; i < to; ++i) peak = std::max(peak, s->peaks[i]);
        const double h = std::max(1.0, std::min(1.f, peak) * (height() - 4));
        crisp::fill(p, QRectF(x, middle - h / 2, 1, h), x / width() < at ? t.accent : later);
    }
    crisp::fill(p, QRectF(at * width(), 0, 1, height()), t.text);
}

} // namespace halfstar
