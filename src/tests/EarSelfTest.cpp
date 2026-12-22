// The form of a finished song: songs made here are exported, then heard
#include "SongSelfTest.h"
#include "SongBuilder.h"
#include "SongEar.h"
#include "audio/Sample.h"
#include "core/App.h"

#include <QTemporaryDir>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>

namespace halfstar {

using namespace songform;

int runEarSelfTest() {
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };
    auto& a = App::get();
    Project& p = a.project();
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("A song that I like.wav"));
    const auto begins = [](const std::vector<Section>& all) { std::set<int> out; int at = 0; for (const Section& s : all) { out.insert(at); at += s.bars; } return out; };
    const auto says = [](const std::vector<Section>& all) { QString out; for (const Section& s : all) out += QStringLiteral("%1 %2 (%3)  ").arg(s.name).arg(s.bars).arg(s.parts); return out; };
    struct Case { const char* style; int form; bool shorter; };
    for (const Case& c : { Case { "halfstar.house", 2, true }, Case { "halfstar.lofi", 1, true }, Case { "halfstar.trap", 1, false } }) {
        a.newProject(QString::fromLatin1(c.style));
        Plan song;
        {
            auto g = p.lock();
            song = plan(songform::rows(p), forms()[size_t(c.form)], c.shorter);
            write(p, song, {});
        }
        a.notifyChanged(true);
        AudioEngine::ExportOptions o;
        o.wavPath = file;
        a.engine().exportSong(o, {}, nullptr);
        const auto sound = SampleCache::decodeFile(file, 44100);
        if (!sound) { check(false, "the song is exported"); continue; }
        const Form heard = listen(*sound, 120);
        const auto real = begins(song.sections), found = begins(heard.sections);
        const auto right = std::count_if(real.begin(), real.end(), [&](int at) { return found.count(at) > 0; });
        fprintf(stderr, "     %s: %d of %d\n     was   %s\n     heard %s\n", c.style, int(right), int(real.size()), qPrintable(says(song.sections)), qPrintable(says(heard.sections)));
        int bars = 0;
        for (const Section& s : heard.sections) bars += s.bars;
        // Four bars that sound like those before are not told apart: one beginning may be missing
        check(right + 1 >= int(real.size()) && found.size() <= real.size() + 4 && std::abs(bars - song.bars()) <= 1, "the parts of a song begin where they do");
        const auto loud = std::count_if(heard.sections.begin(), heard.sections.end(), [](const Section& s) { return s.parts == QLatin1String("*"); });
        check(loud >= 2 && heard.sections.front().name == QLatin1String("Intro") && heard.sections.front().parts != QLatin1String("*"), "an intro, and choruses");
    }

    // Played by hand: the tempo moves, no hit is as loud as another, and nothing is struck in the intro
    {
        constexpr int SR = 22050;
        struct Played { int bars; const char* name; bool drums, full; };
        static const Played band[] = { { 8, "Intro", false, false }, { 16, "Verse", true, false }, { 16, "Chorus", true, true }, { 16, "Verse", true, false }, { 16, "Chorus", true, true }, { 8, "Bridge", false, true }, { 16, "Chorus", true, true }, { 4, "Outro", false, false } };
        Sample s;
        s.sampleRate = SR;
        unsigned seed = 5;
        const auto draw = [&] { seed = seed * 1664525u + 1013904223u; return double(seed >> 8) / 8388608.0 - 1; };      // -1..1
        const auto add = [&](double at, double hz, double seconds, double loud, double fall, int waves, double noise) {
            const size_t from = size_t(at * SR), n = size_t(seconds * SR);
            if (s.left.size() < from + n) s.left.resize(from + n, 0.f);
            for (size_t i = 0; i < n; ++i) {
                const double t = double(i) / SR;
                double x = noise * draw();
                for (int k = 1; k <= waves; ++k) x += std::sin(6.283185307 * hz * k * t) / k;
                s.left[from + i] += float(loud * x * std::exp(-t * fall) * std::min({ 1.0, t * 200, (seconds - t) * 50 }));
            }
        };
        double at = 0.3;
        int bar = 0;
        static const int roots[] = { 57, 53, 48, 55 };
        const auto hz = [](int key) { return 440 * std::pow(2, (key - 69) / 12.0); };
        for (const Played& now : band)
            for (int b = 0; b < now.bars; ++b, ++bar) {
                const double beat = 60 / (97 + 2 * std::sin(bar / 9.0));
                const int root = roots[bar % 4];
                const bool bridge = now.full && !now.drums, chorus = now.full && now.drums;
                for (const int up : { 0, 7, 12 }) add(at + 0.006 * draw() + 0.006, hz(root + up), beat * 4, 0.05 + 0.01 * draw(), 1, bridge ? 7 : 3, 0);
                if (chorus) for (const int up : { 12, 19 }) add(at, hz(root + up), beat * 4, 0.06 + 0.01 * draw(), 0.5, 7, 0);
                for (int q = 0; now.drums && q < 4; ++q) {
                    const double hit = at + q * beat + 0.008 * (1 + draw());
                    if (q % 2 == 0) add(hit, 55, 0.25, 0.45 + 0.05 * draw(), 14, 1, 0);
                    else add(hit, 190, 0.2, 0.2 + 0.05 * draw(), 18, 1, 0.8);
                    for (int h = 0; h < (chorus ? 4 : 2); ++h) add(hit + h * beat / (chorus ? 4 : 2), 5000, 0.06, 0.09 + 0.03 * draw(), 60, 1, 1);
                    add(hit, hz(root - 24), beat, 0.18 + 0.03 * draw(), 2, 3, 0);
                }
                at += beat * 4;
            }
        s.right = s.left;
        const Form heard = listen(s, 120);
        bool same = heard.sections.size() == std::size(band);
        for (size_t i = 0; same && i < std::size(band); ++i) same &= heard.sections[i].bars == band[i].bars && heard.sections[i].name == QLatin1String(band[i].name);
        if (!same) fprintf(stderr, "     heard %s\n", qPrintable(says(heard.sections)));
        check(same, "a song played by hand: its parts, their length and their names");
        check(listen(Sample {}, 120).sections.empty(), "nothing in a sound that is empty");
    }

    // In the window, over another loop
    a.newProject(QStringLiteral("halfstar.boombap"));
    SongBuilder b;
    b.start();
    const auto count = b.forms().size();
    check(b.like(file) && b.forms().size() == count + 1 && b.form() == int(count) && b.problem().isEmpty(), "the form is one more choice, and it is chosen");
    const auto sections = b.sections().size();
    b.setForm(0);
    b.setForm(int(count));
    check(b.sections().size() == sections && sections >= 8, "it is still there after another one");
    const QString noise = dir.filePath(QStringLiteral("Noise.wav"));
    {
        std::vector<float> n(size_t(44100 * 20), 0.f);
        unsigned seed = 3;
        for (float& x : n) { seed = seed * 1664525u + 1013904223u; x = 0.2f * (float(seed >> 8) / 8388608.f - 1); }
        SampleCache::writeWav(noise, n.data(), n.data(), int(n.size()), 44100, 16, nullptr);
    }
    check(!b.like(noise) && !b.problem().isEmpty() && b.form() == int(count) && b.sections().size() == sections, "a noise has no form: the plan stays, and it is told");
    check(!b.like(dir.filePath(QStringLiteral("missing.wav"))) && !b.problem().isEmpty(), "a file that is not there");
    b.build();
    check(p.markers.size() == size_t(sections), "the song is built with it");
    { auto g = p.lock(); p.clear(); }
    a.notifyChanged(true);
    return failures;
}

} // namespace halfstar
