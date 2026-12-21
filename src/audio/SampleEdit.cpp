#include "SampleEdit.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>

namespace halfstar::edit {

namespace {

NewSample part(const Sample& s, int from, int to) {
    auto out = std::make_shared<Sample>();
    out->path = s.path;
    out->sampleRate = s.sampleRate;
    out->left.assign(s.left.begin() + from, s.left.begin() + to);
    out->right.assign(s.right.begin() + from, s.right.begin() + to);
    return out;
}

} // namespace

NewSample crop(const Sample& s, double from, double to) {
    const int n = s.frames();
    const int a = std::clamp(int(from * n), 0, std::max(0, n - 1)), b = std::clamp(int(to * n), std::min(n, a + 1), n);
    auto out = part(s, a, b);
    // A cut in the middle of a sound would click
    const int fade = std::min(out->frames() / 2, int(s.sampleRate * 0.001f));
    for (int i = 0; i < fade; ++i) {
        const float g = float(i) / float(fade);
        const size_t head = size_t(i), tail = size_t(out->frames() - 1 - i);
        if (a > 0) { out->left[head] *= g; out->right[head] *= g; }
        if (b < n) { out->left[tail] *= g; out->right[tail] *= g; }
    }
    out->computePeaks();
    return out;
}

NewSample reverse(const Sample& s) {
    auto out = part(s, 0, s.frames());
    std::reverse(out->left.begin(), out->left.end());
    std::reverse(out->right.begin(), out->right.end());
    out->computePeaks();
    return out;
}

float peak(const Sample& s, double from, double to) {
    const int n = s.frames();
    float m = 0;
    for (int i = std::clamp(int(from * n), 0, n); i < std::clamp(int(to * n), 0, n); ++i)
        m = std::max({ m, std::abs(s.left[size_t(i)]), std::abs(s.right[size_t(i)]) });
    return m;
}

NewSample normalize(const Sample& s) {
    auto out = part(s, 0, s.frames());
    if (const float m = peak(s); m > 1e-5f) {
        const float g = 0.98f / m;
        for (float& v : out->left) v *= g;
        for (float& v : out->right) v *= g;
    }
    out->computePeaks();
    return out;
}

std::pair<double, double> heardPart(const Sample& s, float belowDb) {
    const float limit = peak(s) * std::pow(10.f, belowDb / 20.f);
    const int n = s.frames();
    auto heard = [&](int i) { return std::abs(s.left[size_t(i)]) > limit || std::abs(s.right[size_t(i)]) > limit; };
    int a = 0, b = n;
    while (a < n && !heard(a)) ++a;
    if (a >= n) return { 0, 1 };
    while (b > a && !heard(b - 1)) --b;
    // A few milliseconds are kept around it
    const int room = int(s.sampleRate * 0.003f);
    return { double(std::max(0, a - room)) / n, double(std::min(n, b + room)) / n };
}

QString save(const Sample& edited, const QString& original, const QString& folder, QString* error) {
    static const QRegularExpression earlier(QStringLiteral(" edit( \\d+)?$"));
    const QString base = QFileInfo(original).completeBaseName().remove(earlier);
    const QDir dir(folder);
    dir.mkpath(QStringLiteral("."));
    QString path = dir.filePath(base + QStringLiteral(" edit.wav"));
    for (int i = 2; QFileInfo::exists(path); ++i) path = dir.filePath(QStringLiteral("%1 edit %2.wav").arg(base).arg(i));
    return SampleCache::writeWav(path, edited.left.data(), edited.right.data(), edited.frames(), int(std::lround(edited.sampleRate)), 24, error) ? path : QString();
}

} // namespace halfstar::edit
