#include "Tuning.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QStringList>
#include <algorithm>
#include <cmath>

namespace halfstar {

float Tuning::offset(int key) const {
    float all = a4 == 440 ? 0.f : float(12 * std::log2(a4 / 440));
    if (steps.empty()) return all;
    const int first = 60 + root - (root > 6 ? 12 : 0), count = int(steps.size());
    const int away = key - first, turn = away >= 0 ? away / count : -((count - 1 - away) / count), degree = away - turn * count;
    const double cents = turn * steps.back() + (degree ? steps[size_t(degree - 1)] : 0.0);
    return all + float(cents / 100 - away);
}

bool Tuning::valid() const {
    if (root < 0 || root > 11 || !(a4 >= 380 && a4 <= 500) || steps.size() > 128) return false;
    // (written so that what is not a number is refused)
    return std::all_of(steps.begin(), steps.end(), [](double c) { return c > -2400 && c < 12000; }) && (steps.empty() || steps.back() > 1);
}

QJsonObject tuningToJson(const Tuning& t) {
    QJsonArray steps;
    for (const double c : t.steps) steps.append(c);
    return { { "name", t.name }, { "steps", steps }, { "root", t.root }, { "a4", t.a4 } };
}

Tuning tuningFromJson(const QJsonObject& o) {
    Tuning t;
    t.name = o["name"].toString();
    for (const QJsonValue v : o["steps"].toArray()) t.steps.push_back(v.toDouble());
    t.root = o["root"].toInt();
    t.a4 = o["a4"].toDouble(440);
    return t.valid() ? t : Tuning {};
}

bool readScala(const QByteArray& text, Tuning* out, QString* error) {
    const auto fail = [error](const QString& why) { if (error) *error = why; return false; };
    QStringList lines;
    for (const QString& l : QString::fromUtf8(text.left(1 << 20)).split(QLatin1Char('\n'))) if (!l.startsWith(QLatin1Char('!'))) lines << l.trimmed();
    if (lines.size() < 2) return fail(QStringLiteral("This is not a Scala file."));
    static const QRegularExpression spaces(QStringLiteral("\\s+"));
    bool ok = false;
    const int count = lines[1].split(spaces).value(0).toInt(&ok);
    if (!ok || count < 1) return fail(QStringLiteral("This is not a Scala file."));
    if (count > 128) return fail(QStringLiteral("This scale has more notes than a keyboard."));
    Tuning t;
    t.name = lines[0].left(80);
    if (t.name.isEmpty()) t.name = QStringLiteral("Scala scale");
    for (int i = 0; i < count; ++i) {
        // Cents have a point, the rest are ratios; what follows is a comment
        const QString value = lines.value(2 + i).split(spaces).value(0);
        double cents = 0;
        if (value.contains(QLatin1Char('.'))) cents = value.toDouble(&ok);
        else {
            const QStringList ratio = value.split(QLatin1Char('/'));
            bool under = true;
            const double a = ratio.value(0).toDouble(&ok), b = ratio.size() > 1 ? ratio[1].toDouble(&under) : 1.0;
            ok = ok && under && ratio.size() <= 2 && a > 0 && b > 0;
            if (ok) cents = 1200 * std::log2(a / b);
        }
        if (!ok) return fail(QStringLiteral("Note %1 of this scale cannot be read.").arg(i + 1));
        t.steps.push_back(cents);
    }
    if (!t.valid()) return fail(QStringLiteral("The notes of this scale are too far from each other, or do not rise."));
    *out = t;
    return true;
}

} // namespace halfstar
