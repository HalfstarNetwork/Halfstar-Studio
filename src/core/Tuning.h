#pragma once
// How high the keys sound: twelve equal steps in an octave, as on a piano, or anything else. The maqams
// and their quarter tones, old temperaments, octaves of 19 notes, an A of 432 Hz...
#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <vector>

namespace halfstar {

struct Tuning {
    QString name;                   // empty: twelve equal steps
    // Cents from the first note to each of the next ones, as in a Scala file: the last one is where it all
    // starts again, usually the octave (1200). Empty: twelve equal steps
    std::vector<double> steps;
    int root = 0;                   // the key of the first note, 0 = C. It sounds as on a piano
    double a4 = 440;                // Hz: moves everything

    bool usual() const { return steps.empty() && a4 == 440; }
    float offset(int key) const;    // semitones to add to a key
    bool valid() const;
    bool operator==(const Tuning&) const = default;
};
QJsonObject tuningToJson(const Tuning& t);
Tuning tuningFromJson(const QJsonObject& o);        // what is damaged gives the usual one

// A Scala file (.scl): its description and its steps
bool readScala(const QByteArray& text, Tuning* out, QString* error);

} // namespace halfstar
