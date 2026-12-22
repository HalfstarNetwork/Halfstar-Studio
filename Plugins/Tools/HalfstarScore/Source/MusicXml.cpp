// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#include "MusicXml.h"
#include "net/Archive.h"

#include <QDir>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QFile>
#include <QSaveFile>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <algorithm>
#include <cmath>
#include <map>

namespace halfstar::score {

static QString typeName(int base) {
    static const std::map<int, const char*> names = { { 1, "whole" }, { 2, "half" }, { 4, "quarter" }, { 8, "eighth" }, { 16, "16th" }, { 32, "32nd" } };
    return QString::fromLatin1(names.at(base));
}

static void writeEvent(QXmlStreamWriter& x, const Event& e, const Score& s, const Staff& staff, int voice, int staffNumber, bool percussion,
                       const Word* word = nullptr, bool begins = true) {
    const auto number = [&](const char* name, int v) { x.writeTextElement(QString::fromLatin1(name), QString::number(v)); };
    const auto common = [&](const Head* h) {
        number("duration", e.end() - e.tick);
        if (h && h->tieIn) { x.writeEmptyElement("tie"); x.writeAttribute("type", "stop"); }
        if (h && h->tieOut) { x.writeEmptyElement("tie"); x.writeAttribute("type", "start"); }
        number("voice", voice);
        if (!e.fullBar) x.writeTextElement("type", typeName(e.value.base));
        if (e.value.dots) x.writeEmptyElement("dot");
        if (e.value.triplet) {
            x.writeStartElement("time-modification");
            number("actual-notes", 3);
            number("normal-notes", 2);
            x.writeEndElement();
        }
        if (h && h->cross) x.writeTextElement("notehead", "x");
        number("staff", staffNumber);
        const int marks = h && !h->tieIn ? h->marks : 0;
        if (h && (h->tieIn || h->tieOut || marks)) {
            x.writeStartElement("notations");
            if (h->tieIn) { x.writeEmptyElement("tied"); x.writeAttribute("type", "stop"); }
            if (h->tieOut) { x.writeEmptyElement("tied"); x.writeAttribute("type", "start"); }
            if (marks) {
                x.writeStartElement("articulations");
                if (marks & Note::Accent) x.writeEmptyElement("accent");
                if (marks & Note::Staccato) x.writeEmptyElement("staccato");
                if (marks & Note::Tenuto) x.writeEmptyElement("tenuto");
                x.writeEndElement();
            }
            x.writeEndElement();
        }
    };
    if (e.rest()) {
        x.writeStartElement("note");
        x.writeEmptyElement("rest");
        if (e.fullBar) x.writeAttribute("measure", "yes");
        common(nullptr);
        x.writeEndElement();
        return;
    }
    for (size_t i = 0; i < e.heads.size(); ++i) {
        const Head& h = e.heads[i];
        x.writeStartElement("note");
        x.writeAttribute("dynamics", QString::number(std::round(h.velocity * 127 / 0.9 * 10) / 10));     // 100 is a velocity of 90
        if (i) x.writeEmptyElement("chord");
        static const char* letters = "CDEFGAB";
        if (percussion) {
            const int d = h.line + 37;
            x.writeStartElement("unpitched");
            x.writeTextElement("display-step", QString(QLatin1Char(letters[d % 7])));
            number("display-octave", d / 7 - 1);
            x.writeEndElement();
        } else {
            const Spelling n = spell(h.key, s.fifths);
            x.writeStartElement("pitch");
            x.writeTextElement("step", QString(QLatin1Char(letters[((n.diatonic % 7) + 7) % 7])));
            if (n.alter) number("alter", n.alter);
            number("octave", int(std::floor(n.diatonic / 7.0)) - 1);
            x.writeEndElement();
        }
        common(&h);
        if (word && i == 0) {       // what is sung
            x.writeStartElement("lyric");
            x.writeTextElement("syllabic", begins ? (word->goesOn ? "begin" : "single") : word->goesOn ? "middle" : "end");
            x.writeTextElement("text", word->text);
            if (word->until > word->tick) x.writeEmptyElement("extend");
            x.writeEndElement();
        }
        x.writeEndElement();
    }
    (void)staff;
}

// "B♭m7/F"
static void writeHarmony(QXmlStreamWriter& x, const Label& l, int begin) {
    const auto note = [&](const QString& of, const char* step, const char* alter) {
        x.writeTextElement(QLatin1String(step), of.left(1));
        const int by = int(of.count(QChar(0x266F))) - int(of.count(QChar(0x266D)));
        if (by) x.writeTextElement(QLatin1String(alter), QString::number(by));
        return qsizetype(1 + std::abs(by));
    };
    QString name = l.text, bass;
    if (const qsizetype slash = name.lastIndexOf(QLatin1Char('/')); slash > 0 && slash + 1 < name.size() && name[slash + 1].isLetter()) { bass = name.mid(slash + 1); name.truncate(slash); }
    x.writeStartElement("harmony");
    x.writeStartElement("root");
    const QString kind = name.mid(note(name, "root-step", "root-alter"));
    x.writeEndElement();
    static const std::map<QString, const char*> kinds = {
        { "", "major" }, { "m", "minor" }, { "dim", "diminished" }, { "aug", "augmented" }, { "7", "dominant" }, { "maj7", "major-seventh" }, { "m7", "minor-seventh" }, { "dim7", "diminished-seventh" },
        { "m7b5", "half-diminished" }, { "m(maj7)", "major-minor" }, { "6", "major-sixth" }, { "m6", "minor-sixth" }, { "9", "dominant-ninth" }, { "maj9", "major-ninth" }, { "m9", "minor-ninth" },
        { "sus2", "suspended-second" }, { "sus4", "suspended-fourth" }, { "m11", "minor-11th" }, { "13", "dominant-13th" } };
    const auto it = kinds.find(kind);
    x.writeStartElement("kind");
    x.writeAttribute("text", kind);
    x.writeCharacters(it != kinds.end() ? QLatin1String(it->second) : QLatin1String("other"));
    x.writeEndElement();
    if (!bass.isEmpty()) { x.writeStartElement("bass"); note(bass, "bass-step", "bass-alter"); x.writeEndElement(); }
    if (l.tick > begin) x.writeTextElement("offset", QString::number(l.tick - begin));
    x.writeEndElement();
}

bool writeXml(const QString& path, const Score& s, const QString& title, const QString& composer, QString* error) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) { if (error) *error = file.errorString(); return false; }
    QXmlStreamWriter x(&file);
    x.setAutoFormatting(true);
    x.setAutoFormattingIndent(1);
    x.writeStartDocument("1.0", false);
    x.writeDTD("<!DOCTYPE score-partwise PUBLIC \"-//Recordare//DTD MusicXML 4.0 Partwise//EN\" \"http://www.musicxml.org/dtds/partwise.dtd\">");
    x.writeStartElement("score-partwise");
    x.writeAttribute("version", "4.0");
    x.writeStartElement("work");
    x.writeTextElement("work-title", title);
    x.writeEndElement();
    x.writeStartElement("identification");
    if (!composer.isEmpty()) { x.writeStartElement("creator"); x.writeAttribute("type", "composer"); x.writeCharacters(composer); x.writeEndElement(); }
    x.writeStartElement("encoding");
    x.writeTextElement("software", "Halfstar Studio");
    x.writeEndElement();
    x.writeEndElement();
    x.writeStartElement("part-list");
    for (size_t i = 0; i < s.parts.size(); ++i) {
        x.writeStartElement("score-part");
        x.writeAttribute("id", QStringLiteral("P%1").arg(i + 1));
        x.writeTextElement("part-name", s.parts[i].name);
        x.writeEndElement();
    }
    x.writeEndElement();
    const auto number = [&](const char* name, int v) { x.writeTextElement(QString::fromLatin1(name), QString::number(v)); };
    for (size_t i = 0; i < s.parts.size(); ++i) {
        const Part& part = s.parts[i];
        size_t word = 0;        // the next one to write
        x.writeStartElement("part");
        x.writeAttribute("id", QStringLiteral("P%1").arg(i + 1));
        for (int b = 0; b < s.bars; ++b) {
            x.writeStartElement("measure");
            x.writeAttribute("number", QString::number(b + 1));
            if (b == 0) {
                x.writeStartElement("attributes");
                number("divisions", PPQ);
                x.writeStartElement("key");
                number("fifths", s.fifths);
                x.writeEndElement();
                x.writeStartElement("time");
                number("beats", s.meter.beats);
                number("beat-type", s.meter.unit);
                x.writeEndElement();
                number("staves", int(part.staves.size()));
                for (size_t k = 0; k < part.staves.size(); ++k) {
                    const Clef c = part.staves[k].clef;
                    x.writeStartElement("clef");
                    x.writeAttribute("number", QString::number(k + 1));
                    const bool low = c == Clef::Bass || c == Clef::BassDown;
                    x.writeTextElement("sign", c == Clef::Percussion ? "percussion" : low ? "F" : "G");
                    if (c != Clef::Percussion) number("line", low ? 4 : 2);
                    if (c == Clef::BassDown || c == Clef::TrebleUp) number("clef-octave-change", c == Clef::BassDown ? -1 : 1);
                    x.writeEndElement();
                }
                x.writeEndElement();
                if (i == 0) {
                    x.writeStartElement("direction");
                    x.writeAttribute("placement", "above");
                    x.writeStartElement("direction-type");
                    x.writeStartElement("metronome");
                    x.writeTextElement("beat-unit", "quarter");
                    x.writeTextElement("per-minute", QString::number(s.bpm));
                    x.writeEndElement();
                    x.writeEndElement();
                    x.writeEmptyElement("sound");
                    x.writeAttribute("tempo", QString::number(s.bpm));
                    x.writeEndElement();
                }
            }
            const int begin = b * s.barTicks();
            int at = begin;
            const auto here = [&](const Label& l) { return i == 0 && l.tick >= begin && l.tick < begin + s.barTicks(); };
            for (const Label& l : s.sections) if (here(l)) {
                x.writeStartElement("direction");
                x.writeAttribute("placement", "above");
                x.writeStartElement("direction-type");
                x.writeTextElement("rehearsal", l.text);
                x.writeEndElement();
                if (l.tick > begin) number("offset", l.tick - begin);
                x.writeEndElement();
            }
            for (const Label& l : s.chords) if (here(l)) writeHarmony(x, l, begin);
            const auto go = [&](int to) {
                if (to == at) return;
                x.writeStartElement(to < at ? "backup" : "forward");
                number("duration", std::abs(to - at));
                x.writeEndElement();
                at = to;
            };
            for (size_t k = 0; k < part.staves.size(); ++k)
                for (int v = 0; v < 2; ++v)
                    for (const Event& e : part.staves[k].bars[size_t(b)].voices[size_t(v)].events) {
                        go(e.tick);
                        const bool sings = int(i) == s.singer && k == 0 && word < s.words.size() && s.words[word].tick == e.tick && !e.rest();
                        writeEvent(x, e, s, part.staves[k], int(k) * 4 + v + 1, int(k) + 1, part.staves[k].clef == Clef::Percussion,
                                   sings ? &s.words[word] : nullptr, word == 0 || !s.words[word - 1].goesOn);
                        if (sings) ++word;
                        at = e.end();
                    }
            go(begin + s.barTicks());
            x.writeEndElement();
        }
        x.writeEndElement();
    }
    x.writeEndElement();
    x.writeEndDocument();
    if (!file.commit()) { if (error) *error = file.errorString(); return false; }
    return true;
}

bool readXml(const QString& path, std::vector<NoteTrack>& tracks, double* bpm, QString* error, TimeSignature* meter) {
    const auto fail = [&](const QString& what) { if (error) *error = what; return false; };
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return fail(file.errorString());
    if (file.peek(2) == "PK") {        // .mxl: the score in a ZIP file, with a page that says which one it is
        QTemporaryDir folder;
        if (!folder.isValid() || !archive::extract(path, folder.path(), 256ll << 20, error)) return false;
        QString score;
        if (QFile list(folder.filePath(QStringLiteral("META-INF/container.xml"))); list.open(QIODevice::ReadOnly)) {
            QXmlStreamReader c(&list);
            while (!c.atEnd() && score.isEmpty()) if (c.readNext() == QXmlStreamReader::StartElement && c.name() == QLatin1String("rootfile")) score = c.attributes().value("full-path").toString();
        }
        const QString inside = QDir::cleanPath(folder.filePath(score));
        if (score.isEmpty() || !inside.startsWith(QDir::cleanPath(folder.path()) + QLatin1Char('/')) || !QFileInfo(inside).isFile()) return fail(QStringLiteral("There is no score in this file."));
        if (QFile again(inside); again.open(QIODevice::ReadOnly) && again.peek(2) == "PK") return fail(QStringLiteral("There is no score in this file."));
        return readXml(inside, tracks, bpm, error, meter);
    }
    QXmlStreamReader x(&file);
    std::map<QString, QString> names;
    bool any = false;
    const auto percussion = [](const QChar step, int octave) {      // a line of the staff, as a General MIDI drum
        const int line = int(QStringLiteral("CDEFGAB").indexOf(step)) + 7 * (octave + 1) - 37;
        return line <= 2 ? 36 : line <= 5 ? 38 : line >= 10 ? 49 : 42;
    };
    double divisions = 1;
    // The next text of the file is a length: in ticks, never negative
    const auto length = [&] {
        const double t = x.readElementText().toDouble() * PPQ / divisions;
        return t > 0 ? std::min(t, double(MAX_TICKS)) : 0.0;
    };
    const auto tempo = [&](const QXmlStreamAttributes& a) {
        const double t = a.value("tempo").toDouble();
        if (bpm && *bpm <= 0 && t > 0 && std::isfinite(t)) *bpm = t;
    };
    while (!x.atEnd()) {
        if (x.readNext() != QXmlStreamReader::StartElement) continue;
        if (x.name() == QLatin1String("score-timewise")) return fail(QStringLiteral("This kind of MusicXML (timewise) is not supported."));
        if (x.name() == QLatin1String("score-partwise")) { any = true; continue; }
        if (x.name() == QLatin1String("score-part")) {
            const QString id = x.attributes().value("id").toString();
            while (x.readNextStartElement()) {
                if (x.name() == QLatin1String("part-name")) names[id] = x.readElementText();
                else x.skipCurrentElement();
            }
            continue;
        }
        if (x.name() != QLatin1String("part")) continue;
        NoteTrack track;
        track.name = names[x.attributes().value("id").toString()];
        double bar = 0;
        divisions = 1;
        std::map<std::pair<int, int>, size_t> held;       // key and voice of the notes a tie goes on from
        while (x.readNextStartElement()) {
            if (x.name() != QLatin1String("measure")) { x.skipCurrentElement(); continue; }
            double at = bar, longest = bar, chordStart = bar;
            while (x.readNextStartElement()) {
                if (x.name() == QLatin1String("attributes")) {
                    while (x.readNextStartElement()) {
                        if (x.name() == QLatin1String("divisions")) divisions = std::max(1e-6, x.readElementText().toDouble());
                        else if (x.name() == QLatin1String("time")) {
                            TimeSignature found { 0, 0 };
                            while (x.readNextStartElement()) {
                                if (x.name() == QLatin1String("beats")) found.beats = x.readElementText().toInt();
                                else if (x.name() == QLatin1String("beat-type")) found.unit = x.readElementText().toInt();
                                else x.skipCurrentElement();
                            }
                            if (meter && !meter->valid() && found.valid()) *meter = found;     // the first one
                        }
                        else x.skipCurrentElement();
                    }
                } else if (x.name() == QLatin1String("backup") || x.name() == QLatin1String("forward")) {
                    const double sign = x.name() == QLatin1String("backup") ? -1 : 1;
                    while (x.readNextStartElement()) {
                        if (x.name() == QLatin1String("duration")) at += sign * length();
                        else x.skipCurrentElement();
                    }
                    at = std::max(at, bar);
                    longest = std::max(longest, at);
                } else if (x.name() == QLatin1String("sound")) {
                    tempo(x.attributes());
                    x.skipCurrentElement();
                } else if (x.name() == QLatin1String("direction")) {
                    while (x.readNextStartElement()) {
                        if (x.name() == QLatin1String("sound")) tempo(x.attributes());
                        x.skipCurrentElement();
                    }
                } else if (x.name() == QLatin1String("note")) {
                    double duration = 0;
                    const double loud = x.attributes().hasAttribute("dynamics") ? x.attributes().value("dynamics").toDouble() * 0.9 / 127 : 0.8;
                    int marks = 0;
                    bool chord = false, rest = false, grace = false, tieStop = false, unpitched = false;
                    int octave = 4, voice = 1;
                    double alter = 0;
                    QChar step = 'C';
                    while (x.readNextStartElement()) {
                        const auto n = x.name();
                        if (n == QLatin1String("pitch") || n == QLatin1String("unpitched")) {
                            unpitched = n == QLatin1String("unpitched");
                            while (x.readNextStartElement()) {
                                if (x.name().endsWith(QLatin1String("step"))) { const QString t = x.readElementText().trimmed(); if (!t.isEmpty()) step = t[0]; }
                                else if (x.name().endsWith(QLatin1String("octave"))) octave = std::clamp(x.readElementText().toInt(), 0, 9);
                                else if (x.name() == QLatin1String("alter")) { const double a = x.readElementText().toDouble(); alter = std::abs(a) <= 12 ? a : 0; }
                                else x.skipCurrentElement();
                            }
                        } else if (n == QLatin1String("duration")) duration = length();
                        else if (n == QLatin1String("notations")) {
                            while (x.readNextStartElement()) {
                                if (x.name() != QLatin1String("articulations")) { x.skipCurrentElement(); continue; }
                                while (x.readNextStartElement()) {
                                    marks |= x.name() == QLatin1String("staccato") || x.name() == QLatin1String("staccatissimo") ? Note::Staccato : x.name().endsWith(QLatin1String("accent")) ? Note::Accent : x.name() == QLatin1String("tenuto") ? Note::Tenuto : 0;
                                    x.skipCurrentElement();
                                }
                            }
                        }
                        else if (n == QLatin1String("voice")) voice = x.readElementText().toInt();
                        else {
                            chord |= n == QLatin1String("chord");
                            rest |= n == QLatin1String("rest");
                            grace |= n == QLatin1String("grace");
                            tieStop |= n == QLatin1String("tie") && x.attributes().value("type") == QLatin1String("stop");
                            x.skipCurrentElement();
                        }
                    }
                    if (grace) continue;
                    if (!chord) chordStart = at;
                    if (!rest) {
                        const int letter = int(QStringLiteral("CDEFGAB").indexOf(step.toUpper()));
                        const int key = unpitched ? percussion(step, octave) : std::clamp(soundOf((octave + 1) * 7 + std::max(0, letter), int(std::lround(alter))), 0, 127);
                        const auto endsHere = [&](const auto& h) { return h.first.first == key && std::abs(track.notes[h.second].start + track.notes[h.second].length - chordStart) < 3; };
                        auto it = held.find({ key, voice });
                        // From one bar to the next, a note may go to another voice
                        if (tieStop && (it == held.end() || !endsHere(*it))) it = std::find_if(held.begin(), held.end(), endsHere);
                        if (tieStop && it != held.end()) {
                            int& l = track.notes[it->second].length;
                            l = std::min(MAX_TICKS, l + toTicks(duration));
                        } else if (duration > 0) {
                            Note note;
                            note.start = toTicks(chordStart);
                            note.length = std::max(1, toTicks(duration));
                            note.key = key;
                            note.velocity = loud > 0.05 ? std::min(float(loud), 1.f) : 0.05f;
                            note.marks = marks;
                            track.notes.push_back(note);
                            held[{ key, voice }] = track.notes.size() - 1;
                        }
                    }
                    if (!chord) at += duration;
                    longest = std::max(longest, at);
                } else {
                    x.skipCurrentElement();
                }
            }
            bar = longest;
        }
        tracks.push_back(std::move(track));
    }
    if (x.hasError()) return fail(QStringLiteral("The file is damaged: %1").arg(x.errorString()));
    if (!any) return fail(QStringLiteral("This file is not a MusicXML score."));
    return true;
}

Score fromNotes(const std::vector<NoteTrack>& tracks, double bpm, const TimeSignature& meter) {
    Project p;
    p.clear();
    p.bpm = bpm;
    p.meter = meter;
    std::vector<int> ids;
    int end = p.meter.barTicks();
    for (const NoteTrack& t : tracks) for (const Note& n : t.notes) end = std::max(end, n.start + n.length);
    const int bars = p.meter.roundUp(end) / p.meter.barTicks();
    for (const NoteTrack& t : tracks) {
        const int id = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, t.name).id;
        p.pattern(p.addNoteClip(id, 0, bars * p.meter.barTicks(), bars * p.meter.barTicks()).patternId)->notes = t.notes;
        ids.push_back(id);
    }
    return read(p, ids, 0, bars, {});
}

} // namespace halfstar::score
