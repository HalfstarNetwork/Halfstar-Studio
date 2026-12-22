#include "Scales.h"

#include <cmath>

namespace halfstar::scales {

namespace {

// So many equal steps in an octave, or in another interval
std::vector<double> equal(int count, double period = 1200) {
    std::vector<double> out;
    for (int i = 1; i <= count; ++i) out.push_back(period * i / count);
    return out;
}
std::vector<double> ratios(std::initializer_list<std::pair<int, int>> list) {
    std::vector<double> out;
    for (const auto& [a, b] : list) out.push_back(1200 * std::log2(double(a) / b));
    return out;
}
// The keys of a piano, but some that are elsewhere: { semitones above the first note, cents above it }
std::vector<double> moved(std::initializer_list<std::pair<int, int>> list) {
    std::vector<double> out = equal(12);
    for (const auto& [key, cents] : list) out[size_t(key - 1)] = cents;
    return out;
}

} // namespace

const std::vector<Known>& known() {
    static const std::vector<Known> all = {
        { "Usual", "Twelve equal steps in an octave, as on a piano", {} },
        // Quarter tones are written as they are taught, in halves of a semitone; players bend them by taste
        { "Maqams", "On C, with E and B a quarter tone lower. Sikah and Huzam use the same notes, from E", { "Rast", moved({ { 4, 350 }, { 11, 1050 } }), 0 } },
        { "Maqams", "On D, with E a quarter tone lower. Saba uses the same notes", { "Bayati", moved({ { 2, 150 } }), 2 } },
        { "Maqams", "On D, with E and B a quarter tone lower", { "Husayni", moved({ { 2, 150 }, { 9, 850 } }), 2 } },
        { "Maqams", "On C, as it is played in Turkey: smaller differences, of a 53rd of an octave", { "Rast, in commas", { 90.57, 203.77, 294.34, 384.91, 498.11, 588.68, 701.89, 792.45, 905.66, 996.23, 1086.79, 1200 }, 0 } },
        { "Pure intervals", "Thirds and fifths without any beating, in one key", { "Just intonation", ratios({ { 16, 15 }, { 9, 8 }, { 6, 5 }, { 5, 4 }, { 4, 3 }, { 45, 32 }, { 3, 2 }, { 8, 5 }, { 5, 3 }, { 9, 5 }, { 15, 8 }, { 2, 1 } }), 0 } },
        { "Pure intervals", "Made of pure fifths: the Middle Ages, and melodies alone", { "Pythagorean", ratios({ { 256, 243 }, { 9, 8 }, { 32, 27 }, { 81, 64 }, { 4, 3 }, { 729, 512 }, { 3, 2 }, { 128, 81 }, { 27, 16 }, { 16, 9 }, { 243, 128 }, { 2, 1 } }), 0 } },
        { "Old temperaments", "Pure thirds in the usual keys, harsh in the others: Renaissance and early Baroque", { "Meantone", { 76.05, 193.16, 310.26, 386.31, 503.42, 579.47, 696.58, 772.63, 889.74, 1006.84, 1082.89, 1200 }, 0 } },
        { "Old temperaments", "Every key can be played, and each has its colour: the time of Bach", { "Werckmeister III", { 90.225, 192.18, 294.135, 390.225, 498.045, 588.27, 696.09, 792.18, 888.27, 996.09, 1092.18, 1200 }, 0 } },
        { "Old temperaments", "Softer than Werckmeister: the 18th century", { "Vallotti", { 94.135, 196.09, 298.045, 392.18, 501.955, 592.18, 698.045, 796.09, 894.135, 1000, 1090.225, 1200 }, 0 } },
        { "Equal steps", "Five notes in an octave, one for each key: close to the slendro of Java", { "5 equal notes", equal(5), 0 } },
        { "Equal steps", "Seven notes in an octave, one for each key: close to the music of Thailand", { "7 equal notes", equal(7), 0 } },
        { "Equal steps", "Better thirds than a piano, and twelve notes that become nineteen", { "19 equal notes", equal(19), 0 } },
        { "Equal steps", "All the quarter tones, one for each key", { "24 equal notes", equal(24), 0 } },
        { "Equal steps", "Thirds that are nearly pure, in every key", { "31 equal notes", equal(31), 0 } },
        { "Equal steps", "Thirteen steps in an octave and a fifth: nothing sounds like it", { "Bohlen-Pierce", equal(13, 1901.955), 0 } },
    };
    return all;
}

} // namespace halfstar::scales
