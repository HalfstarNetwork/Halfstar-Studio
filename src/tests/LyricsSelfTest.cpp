// The Lyrics plugin: syllables and rhymes, lines that keep their time, files, undo and shared projects
#include "LyricsSelfTest.h"
#include "LyricsController.h"
#include "Sheet.h"
#include "core/App.h"
#include "core/Arranging.h"
#include "core/PluginManager.h"
#include "core/ProjectDoc.h"

#include <QFileInfo>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <cstdio>
#include <set>

namespace halfstar {

using namespace lyrics;

int runLyricsSelfTest() {
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };
    auto& a = App::get();
    a.engine().prepareOffline();
    auto& speech = Speech::get();
    const auto* plugin = PluginManager::instance().find(QStringLiteral("HalfstarLyrics"));
    check(plugin && speech.load(plugin->contentDir(QStringLiteral("Words"))), "the dictionary of English words");

    // How words sound
    {
        const auto count = [&](const char* line, Language l, int wanted) {
            const int n = speech.syllables(QString::fromUtf8(line), l);
            if (n != wanted) fprintf(stderr, "     \"%s\": %d syllables, not %d\n", line, n, wanted);
            return n == wanted;
        };
        const auto rhymes = [&](const char* x, const char* y, Language l) { return speech.ending(QString::fromUtf8(x), l) == speech.ending(QString::fromUtf8(y), l); };
        const auto en = Language::English, fr = Language::French, other = Language::Other;
        check(count("I'm walking through the city lights tonight", en, 10) & count("Don't stop!", en, 2) & count("singin' in the rain", en, 5) & count("", en, 0) & count("... - 1, 2", en, 0), "syllables of English lines");
        check(rhymes("in the night", "hold me tight", en) && rhymes("Above", "my love,", en) && rhymes("the city", "so pretty", en) && !rhymes("love", "move", en) && !rhymes("though", "through", en), "English rhymes, by sound and not by letters");
        check(count("Je marche seul", fr, 3) & count("les petites filles", fr, 4) & count("L'amour est un oiseau rebelle", fr, 8) & count("Aujourd'hui maintenant", fr, 6) & count("une nation", fr, 3), "syllables of French lines");
        check(count("Ils chantent", fr, 2) & count("le vent", fr, 2) & count("elles aiment", fr, 2) & count("un moment", fr, 3), "the silent end of French verbs");
        check(rhymes("pour toujours", "mon amour", fr) && rhymes("il pleut", "un peu", fr) && rhymes("je chantais", "la forêt", fr) && rhymes("sur le chemin", "demain", fr) && rhymes("le vent", "longtemps", fr) && rhymes("le soleil", "les merveilles", fr) && !rhymes("la nuit", "le jour", fr) && !rhymes("la ville", "la fille", fr), "French rhymes");
        check(count("Bésame mucho", other, 5) & count("te quiero", other, 3) && rhymes("corazón", "canción", other), "other languages, as they are written");
        check(guessLanguage(QStringLiteral("I know that you want it all")) == en && guessLanguage(QStringLiteral("Je sais que tu m'aimes, mon amour")) == fr && guessLanguage(QStringLiteral("la vida es un carnaval, hay que vivir cantando")) == other, "the language of the words is recognized");
    }
    // Words cut to be sung
    {
        const auto pieces = [](const char* line, Language l) { QString s; for (const auto& x : cut(QString::fromUtf8(line), l)) s += x.text + (x.goesOn ? QLatin1Char('-') : QLatin1Char(' ')); return s.trimmed(); };
        check(pieces("City lights, burning quietly tonight!", Language::English) == QStringLiteral("Ci-ty lights, burn-ing qui-et-ly to-night!"), "English words are cut in syllables");
        check(pieces("Aujourd'hui, l'amour voyage", Language::French) == QString::fromUtf8("Au-jour-d'hui, l'a-mour vo-yage") && pieces("travailler ? oublier", Language::French) == QStringLiteral("tra-vail-ler ? ou-bli-er"), "French words too");
        check(pieces("rendez-vous  là-bas", Language::French) == QString::fromUtf8("ren-dez-vous là-bas") && cut(QStringLiteral("  - "), Language::English).empty(), "compound words, and signs alone");
        const QString line = QStringLiteral("Every little window holding something beautiful");
        QString whole;
        const auto all = cut(line, Language::English);
        for (const auto& x : all) whole += x.text + (x.goesOn ? QString() : QStringLiteral(" "));
        check(whole.trimmed() == line && int(all.size()) == speech.syllables(line, Language::English), "no letter is lost, and there are as many pieces as syllables");
    }
    // Finding rhymes
    {
        const auto all = [&](const char* word, Language l, int syllables = 0) { return speech.rhymes(QString::fromUtf8(word), l, syllables); };
        const auto has = [](const std::vector<Speech::Rhyme>& r, const char* word, bool close = false) { return std::any_of(r.begin(), r.end(), [&](const Speech::Rhyme& x) { return x.word == QString::fromUtf8(word) && x.close == close; }); };
        const auto night = all("Night,", Language::English), time = all("time", Language::English), jour = all("toujours", Language::French), chanter = all("chanter", Language::French);
        check(has(night, "light") && has(night, "tonight") && !has(night, "night") && !has(night, "late"), "words that rhyme in English");
        check(has(time, "mine", true) && !has(time, "mine") && !has(time, "my", true), "and those that nearly do");
        check(has(jour, "amour") && has(jour, "jour") && has(all("nuit", Language::French), "pluie") && has(all("rêve", Language::French), "trêve"), "words that rhyme in French");
        const auto rank = [](const std::vector<Speech::Rhyme>& r, const char* word) { for (size_t i = 0; i < r.size(); ++i) if (r[i].word == QString::fromUtf8(word)) return int(i); return 9999; };
        check(rank(chanter, "porter") < 80 && rank(chanter, "porter") < rank(chanter, "aimer"), "the richest French rhymes come first");
        const auto two = all("night", Language::English, 2), four = all("nation", Language::English, 4);
        check(!two.empty() && std::all_of(two.begin(), two.end(), [](const Speech::Rhyme& r) { return r.syllables == 2; }) && !four.empty() && std::all_of(four.begin(), four.end(), [](const Speech::Rhyme& r) { return r.syllables >= 4; }), "by number of syllables");
        check(all("", Language::English).empty() && all("...", Language::French).empty() && all("vida", Language::Other).empty(), "nothing to look for");
    }
    // Rhymes of a verse
    {
        std::vector<LyricLine> l;
        for (const char* t : { "[Verse]", "All through the night", "I think of you", "Hold on so tight", "Say something true", "Orange", "", "Under the light" }) l.push_back({ int(l.size()) + 1, -1, QString::fromUtf8(t) });
        const auto info = analyse(l, Language::English);
        check(info[0].heading && info[1].rhyme == 0 && info[2].rhyme == 1 && info[3].rhyme == 0 && info[4].rhyme == 1 && info[5].rhyme < 0 && info[7].rhyme < 0, "the rhymes of a verse get letters, each verse has its own");
    }
    // Lines keep their time while the text is edited
    {
        Project p;
        setText(p, QStringLiteral("one\ntwo\nthree\nfour"));
        const int second = p.lyrics[1].id;
        for (int i = 0; i < 4; ++i) p.lyrics[size_t(i)].tick = i * 100;
        const auto ticks = [&] { QString s; for (const auto& l : p.lyrics) s += QString::number(l.tick) + QLatin1Char(' '); return s.trimmed(); };
        setText(p, QStringLiteral("one\ntwo more\nthree\nfour"));
        check(ticks() == QStringLiteral("0 100 200 300") && p.lyrics[1].id == second, "a line that is corrected keeps its time");
        setText(p, QStringLiteral("one\ntwo\n\nnew\nthree\nfour"));
        check(ticks() == QStringLiteral("0 100 -1 -1 200 300"), "new lines have none");
        setText(p, QStringLiteral("zero\none\nthree\nfour!"));
        check(ticks() == QStringLiteral("-1 0 200 300"), "lines added, removed and corrected at once");
        setText(p, QString());
        check(p.lyrics.empty() && text(p).isEmpty(), "everything can be erased");
        setText(p, QStringLiteral("a\nb\n"));
        check(text(p) == QStringLiteral("a\nb\n"), "the text comes back as it was written");
        std::set<int> ids;
        for (const auto& l : p.lyrics) ids.insert(l.id);
        check(ids.size() == p.lyrics.size() && !ids.count(0), "each line has its own id");
    }
    // The song: sections, bars added and removed, saved, shared
    {
        Project p;
        const int track = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Lead")).id;
        const int bar = p.meter.barTicks();
        p.addNoteClip(track, 0, 16 * bar);
        p.markers = { { 0, QStringLiteral("Verse 1") }, { 4 * bar, QStringLiteral("Chorus") }, { 8 * bar, QStringLiteral("Verse 2") }, { 12 * bar, QStringLiteral("Chorus") } };
        setText(p, QStringLiteral("[Couplet]\na\nb\n\n[Refrain]\nc\nd\ne\nf\n[Chorus]\ng\n[Solo]\nh"));
        check(placeOnSections(p) == 7 && p.lyrics[1].tick == 0 && p.lyrics[2].tick == 2 * bar && p.lyrics[5].tick == 4 * bar && p.lyrics[8].tick == 7 * bar && p.lyrics[10].tick == 12 * bar && p.lyrics[12].tick < 0, "lines are placed on the sections of the same name");
        p.lyrics[2].tick = 3 * bar;
        check(placeOnSections(p) == 0 && p.lyrics[2].tick == 3 * bar, "parts that are timed are left alone");
        check(lineAt(p.lyrics, 3 * bar - 1) == 1 && lineAt(p.lyrics, 3 * bar) == 2 && lineAfter(p.lyrics, 2) == 5 && lineAfter(p.lyrics, 12) == -1, "the line that is sung, and the next one");
        arranging::insertTime(p, 3 * bar, bar);
        check(p.lyrics[1].tick == 0 && p.lyrics[2].tick == 4 * bar && p.lyrics[5].tick == 5 * bar, "words follow the bars that are inserted");
        arranging::removeTime(p, 3 * bar, 4 * bar);
        check(p.lyrics[2].tick == 3 * bar && p.lyrics[5].tick == 4 * bar, "and those that are removed");
        const size_t lines = p.lyrics.size();
        arranging::duplicateTime(p, 4 * bar, 8 * bar);
        check(p.lyrics.size() == lines + 6 && text(p).count(QStringLiteral("[Refrain]")) == 2 && p.lyrics[11].text == QStringLiteral("c") && p.lyrics[11].tick == 8 * bar && p.lyrics[16].tick == 16 * bar, "a chorus that is duplicated brings its words");
        arranging::removeTime(p, 8 * bar, 12 * bar);
        check(p.lyrics.size() == lines + 6 && p.lyrics[11].tick == -1 && p.lyrics[16].tick == 12 * bar, "the words of bars that are removed are kept, without a time");
        Project back;
        check(back.fromJson(p.toJson()) && back.lyrics == p.lyrics && back.nextId >= p.nextId, "lyrics are saved");
        // Two people write two different lines
        const QJsonObject before = p.toJson();
        Project me, you;
        me.fromJson(before);
        you.fromJson(before);
        me.lyrics[1].text = QStringLiteral("mine");
        you.lyrics[5].text = QStringLiteral("yours");
        you.lyrics.erase(you.lyrics.begin() + 7);
        doc::Doc d = doc::flatten(before);
        const doc::Changes c1 = doc::diff(d, doc::flatten(me.toJson())), c2 = doc::diff(d, doc::flatten(you.toJson()));
        doc::apply(d, c1);
        doc::apply(d, c2);
        Project both;
        check(c1.size() == 1 && both.fromJson(doc::build(d, before)) && both.lyrics.size() == p.lyrics.size() - 1 && both.lyrics[1].text == QStringLiteral("mine") && both.lyrics[5].text == QStringLiteral("yours"), "two people write at the same time");
    }
    // Files
    {
        Project p;
        p.bpm = 120;        // a bar lasts two seconds
        setText(p, QStringLiteral("[Verse]\nHello\nworld\n\nlast"));
        p.lyrics[1].tick = 0;
        p.lyrics[2].tick = TICKS_PER_BAR + PPQ;
        p.lyrics[4].tick = 31 * TICKS_PER_BAR;
        const QString lrc = toLrc(p), srt = toSrt(p);
        check(lrc.contains(QStringLiteral("[00:00.00]Hello\n[00:02.50]world\n[01:02.00]last\n")) && !lrc.contains(QStringLiteral("Verse")), "LRC");
        check(srt.startsWith(QStringLiteral("1\n00:00:00,000 --> 00:00:02,500\nHello\n\n2\n00:00:02,500 --> 00:00:10,500\nworld\n\n3\n00:01:02,000 -->")), "subtitles");
        Project q;
        q.bpm = 120;
        check(fromLrc(q, lrc) && q.lyrics.size() == 3 && q.lyrics[1].text == QStringLiteral("world") && q.lyrics[1].tick == p.lyrics[2].tick && q.lyrics[2].tick == p.lyrics[4].tick, "LRC files are read back");
        check(fromLrc(q, QStringLiteral("[ar:Me]\n[00:10.00][00:04.0]Again\r\n[00:06]<00:06.10>word <00:06.50>by word\n")) && q.lyrics.size() == 3 && q.lyrics[0].text == QStringLiteral("Again") && q.lyrics[0].tick == 2 * TICKS_PER_BAR && q.lyrics[1].text == QStringLiteral("word by word"), "lines that come back, words that are timed one by one");
        check(!fromLrc(q, QStringLiteral("[Chorus]\nNo time here")) && q.lyrics.size() == 3, "a text without times is not an LRC file");
        p.tempos = { { 2 * TICKS_PER_BAR, 60, false } };
        p.lyrics[4].tick = 3 * TICKS_PER_BAR;
        check(toLrc(p).contains(QStringLiteral("[00:08.00]last")), "times follow the changes of tempo");
        Project none;
        setText(none, QStringLiteral("words"));
        check(toLrc(none).isEmpty() && toSrt(none).isEmpty(), "nothing to write without times");
    }
    // The sheet: chords over the words
    {
        check(chordIn(QStringLiteral("C#m7/G#"), -2, true) == QStringLiteral("Bm7/Gb") && chordIn(QStringLiteral("Bb"), 2, false) == QStringLiteral("C") && chordIn(QStringLiteral("C6/9"), 2, false) == QStringLiteral("D6/9"), "chords in another key");
        Project p;
        p.title = QStringLiteral("Sheet");
        p.bpm = 92;
        p.scale = ScaleType::Major;
        const int bar = p.meter.barTicks(), keys = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Keys")).id, lead = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Lead")).id;
        const auto play = [&](int track, int at, int length, std::initializer_list<int> notes) {
            Pattern* pat = p.pattern(p.noteClipAt(track, 0) ? p.noteClipAt(track, 0)->patternId : p.addNoteClip(track, 0, 6 * bar, 6 * bar).patternId);
            for (const int k : notes) { Note n; n.start = at; n.length = length; n.key = k; pat->notes.push_back(n); }
        };
        const std::initializer_list<int> c { 60, 64, 67 }, g { 55, 59, 62 }, am { 57, 60, 64 }, f { 53, 57, 60 };
        int at = 0;
        for (const auto& chord : { c, g, am, f, c, f }) play(keys, at++ * bar, bar, chord);
        for (int i = 0; i < 24; ++i) play(lead, i * PPQ, PPQ / 2, { 72 + i % 5 });         // a melody does not change their names
        p.markers = { { 0, QStringLiteral("Intro") }, { 2 * bar, QStringLiteral("Verse") }, { 4 * bar, QStringLiteral("Outro") } };
        setText(p, QStringLiteral("[Intro]\n\n[Verse]\nCity lights are burning\nNo time yet"));
        p.lyrics[3].tick = 2 * bar;
        SheetOptions o;
        o.artist = QStringLiteral("Me");
        const Sheet s = makeSheet(p, o);
        check(s.key == QStringLiteral("C") && s.lines.size() == 5 && s.lines[0].bars == QStringLiteral("| C | G |") && s.lines[2].bars.isEmpty(), "a part without words has its chords, bar by bar");
        check(s.lines[3].chords.size() == 2 && s.lines[3].chords[0].at == 0 && s.lines[3].chords[0].name == QStringLiteral("Am") && s.lines[3].chords[1].at == 12 && s.lines[3].chords[1].name == QStringLiteral("F") && s.lines[4].chords.empty(), "chords are over the syllable where they change, and stop with the part");
        const QString pro = toChordPro(s);
        check(pro.contains(QStringLiteral("{title: Sheet}\n{artist: Me}\n{key: C}\n{tempo: 92}\n")) && pro.contains(QStringLiteral("{comment: Intro  | C | G |}")) && pro.contains(QStringLiteral("{start_of_verse: Verse}\n[Am]City lights [F]are burning\nNo time yet\n{end_of_verse}")), "ChordPro");
        check(fromChordPro(pro) == QStringLiteral("[Intro]\n\n[Verse]\nCity lights are burning\nNo time yet"), "and back to words");
        check(fromChordPro(QStringLiteral("# note\n{soc}\n[C]Hey [G]you\n{eoc}\n{sot}\ne|--0--|\n{eot}\n")) == QStringLiteral("[Chorus]\nHey you"), "short directives, comments and tablatures");
        o.capo = 3;
        const Sheet low = makeSheet(p, o);
        check(low.capo == 3 && low.key == QStringLiteral("C") && low.lines[3].chords[0].name == QStringLiteral("F#m") && low.lines[0].bars == QStringLiteral("| A | E |"), "with a capo, the chords are those of the hand");
        SheetPages pages;
        pages.lay(s);
        check(pages.count() == 1, "one page");
        QStringList many;
        for (int i = 0; i < 90; ++i) many << (i % 9 ? QStringLiteral("some words to sing") : QStringLiteral("[Verse]"));
        setText(p, many.join(QLatin1Char('\n')));
        pages.lay(makeSheet(p, o));
        check(pages.columns() == 2 && pages.count() == 1 + (90 * 18 > 2 * 700), "short lines go in two columns before another page");
        setText(p, QString(400, QLatin1Char('x')) + QStringLiteral(" and some very long line that nobody would ever sing in one breath but that has to be written anyway without going out of the paper on its right side"));
        pages.lay(makeSheet(p, o));
        QTemporaryDir folder;
        const QString pdf = folder.filePath(QStringLiteral("sheet.pdf"));
        check(pages.count() == 1 && pages.writePdf(pdf, QStringLiteral("Sheet")) && QFileInfo(pdf).size() > 1000, "long lines are cut, and the PDF is written");
        pages.lay(Sheet {});
        check(pages.count() == 1, "nothing to write is an empty page");
    }
    // The tab: typing, undo, timing by hand while the song plays
    {
        a.newProject(QStringLiteral("halfstar.basic"));
        a.engine().prepareOffline();
        LyricsController c;
        int replaced = 0;
        QObject::connect(&c, &LyricsController::textReplaced, [&] { ++replaced; });
        const int steps = int(a.history().size());
        c.edit(QStringLiteral("o"));
        const int first = int(a.history().size());
        for (const char* t : { "on", "one", "one ", "one" }) c.edit(QString::fromLatin1(t));
        check(a.isModified() && first == steps + 1 && int(a.history().size()) == first && replaced == 0, "typing does not fill the history");
        c.edit(QStringLiteral("one\ntwo"));
        c.edit(QStringLiteral("one\ntwo\nthree"));
        check(int(a.history().size()) == first + 2 && c.rowCount() == 3, "each line is one step of it");
        c.finish();
        check(int(a.history().size()) == first + 2, "and nothing more");
        c.edit(QStringLiteral("one\ntwo\nthree\nfour"));
        c.edit(QStringLiteral("one\ntwo\nthree\nfour!"));
        a.undo();
        check(c.text().endsWith(QStringLiteral("four")), "undo of a line that is still being typed");
        a.undo();
        check(c.text() == QStringLiteral("one\ntwo\nthree") && replaced == 2 && c.rowCount() == 3, "undo takes back what was just typed, and nothing else");
        a.redo();
        check(c.text().endsWith(QStringLiteral("four")) && c.rowCount() == 4, "redo");

        std::vector<float> buf(2 * 480);
        const auto play = [&](int blocks) { for (int i = 0; i < blocks; ++i) a.engine().audioCallback(buf.data(), 480); };
        { auto g = a.project().lock(); a.project().looping = true; }
        c.startTiming(-1);
        check(c.timing() && c.next() == 0 && a.engine().isPlaying() && !a.project().looping, "timing begins with the first line, on the whole song");
        play(100); c.tap();
        play(100); c.tap();
        const int second = a.project().lyrics[1].tick;
        play(50); c.tap();
        c.back();
        check(c.next() == 2 && a.project().lyrics[2].tick < 0 && a.project().lyrics[1].tick == second && second > a.project().lyrics[0].tick && a.project().lyrics[0].tick > 0, "one step back");
        play(200); c.tap();
        play(50); c.tap();
        check(!c.timing() && c.timed() == 4 && a.project().looping, "it ends with the last line, and looping comes back");
        a.engine().stop();
        a.undo();
        check(c.timed() == 0 && c.rowCount() == 4, "timing is one step of the history");
        a.redo();
        c.goTo(1);
        check(std::abs(a.engine().positionTicks() - second) < 1 && c.current() == 1, "a click on a line goes there");
        c.nudge(1, 1);
        check(a.project().lyrics[1].tick == second + TICKS_PER_STEP, "the wheel moves a line");
        c.clearTime(1, true);
        check(c.timed() == 1, "times are forgotten from a line");
        c.edit(QStringLiteral("[Verse]\nWe walk all night\nand hold the li"));
        check(c.wordToRhyme(int(c.text().size())) == QStringLiteral("night") && c.wordToRhyme(12) == QStringLiteral("walk") && c.wordToRhyme(2).isEmpty() && c.wordToRhyme(int(c.text().indexOf(QStringLiteral("night"))) + 5) == QStringLiteral("night"), "the word to rhyme with: the line before while writing, the one of the cursor elsewhere");
        c.edit(QStringLiteral("not kept"));
        a.newProject(QStringLiteral("halfstar.basic"));
        c.finish();
        check(c.empty() && c.text().isEmpty() && !a.isModified(), "another project has its own words");
    }
    fprintf(stderr, failures ? "%d failure(s)\n" : "Lyrics: everything is fine\n", failures);
    App::destroy();
    return failures;
}

} // namespace halfstar
