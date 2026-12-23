// Three people on one project, on this computer: everybody edits at random at the same time,
// the network fails, sounds travel. At the end all copies must be the same.
#include "SessionSelfTest.h"
#include "Session.h"
#include "core/App.h"
#include "core/ClipEditing.h"
#include "core/Extensions.h"
#include "core/Groups.h"
#include "core/Layers.h"
#include "core/Mixes.h"
#include "core/Modulation.h"
#include "core/NoteEffects.h"
#include "core/PluginOutputs.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <cstdio>
#include <random>

namespace halfstar {

using sessions::Session;

namespace {
struct Player {
    Project project;
    QTemporaryDir folder;
    bool busy = false;
    int loads = 0;
    QString over;
    std::unique_ptr<Session> session;
    explicit Player(const QString& version = QStringLiteral("test")) {
        sessions::ProjectAccess a;
        a.read = [this] { return project.toJson(); };
        a.load = [this](const QJsonObject& o) { ++loads; project.fromJson(o); };
        a.replace = [this](const QJsonObject&) { project.clear(); project.tracks.clear(); project.clips.clear(); project.patterns.clear(); };
        a.idRange = [this](int first, int last) { project.setIdRange(first, last); };
        a.busy = [this] { return busy; };
        session = std::make_unique<Session>(a, folder.path(), version);
        QObject::connect(session.get(), &Session::ended, [this](const QString& why) { over = why; });
    }
};

void wait(int ms) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
}
template <class F> bool until(F done, int ms = 8000) {
    QElapsedTimer t;
    t.start();
    while (!done()) { if (t.elapsed() > ms) return false; QCoreApplication::processEvents(QEventLoop::AllEvents, 5); }
    return true;
}

// The project without what belongs to one person, with sounds by content
QByteArray heard(Project& p, const QTemporaryDir& folder) {
    sessions::SessionAssets assets(folder.path());
    doc::Doc d = doc::flatten(p.toJson());
    for (auto it = d.begin(); it != d.end(); ++it)
        if (it.key().endsWith(QLatin1String("/sample")) || it.key().contains(QLatin1String("/pad")) || it.key().endsWith(QLatin1String("/audio"))) it.value() = assets.soundRef(it.value().toString());
        else if (it.key().contains(QLatin1String("/fx/")) && it.value().toObject().contains("file")) { QJsonObject o = it.value().toObject(); o["file"] = assets.soundRef(o["file"].toString()); it.value() = o; }
    return QJsonDocument(doc::toJson(d)).toJson(QJsonDocument::Indented);
}

void edit(Project& p, std::mt19937& rng) {
    auto pick = [&](int n) { return n <= 0 ? 0 : int(rng() % unsigned(n)); };
    Track* t = p.tracks.empty() ? nullptr : &p.tracks[size_t(pick(int(p.tracks.size())))];
    Clip* c = p.clips.empty() ? nullptr : &p.clips[size_t(pick(int(p.clips.size())))];
    const int other = p.tracks.empty() ? 0 : p.tracks[size_t(pick(int(p.tracks.size())))].id;
    switch (pick(28)) {
    // What refers to something else: two people can each do a half of what neither may do alone
    case 16: if (t) if (const Track* o = p.track(other); o && o->kind == TrackKind::Bus && o->id != t->id && !p.leadsTo(o->id, t->id)) t->output = o->id; break;
    case 17: if (t && t->sends.size() < 4) if (const Track* o = p.track(other); o && o->kind == TrackKind::Bus && o->id != t->id && !p.leadsTo(o->id, t->id)) t->sends.push_back({ o->id, float(pick(100)) / 100.f, pick(2) == 1 }); break;
    case 18: if (t) layers::follow(p, t->id, pick(4) ? other : 0); break;
    case 19: if (t && t->isInstrument() && p.tracks.size() < 14) outputs::add(p, t->id, 1 + pick(3), QStringLiteral("Output")); break;
    case 20: if (p.mixes.empty() || (pick(3) == 0 && p.mixes.size() < 4)) mixes::add(p); else if (pick(3)) mixes::go(p, p.mixes[size_t(pick(int(p.mixes.size())))].id); else mixes::remove(p, p.mixes[size_t(pick(int(p.mixes.size())))].id); break;
    case 21: if (p.clips.size() < 60) { Clip a; a.id = p.newId(); a.type = ClipType::Automation; a.track = pick(3) && t ? t->id : MASTER_ID; a.start = pick(16) * TICKS_PER_BAR; a.paramId = QStringLiteral("tr/%1/vol").arg(a.track); a.points = { { 0, float(pick(100)) / 100.f }, { pick(TICKS_PER_BAR), float(pick(100)) / 100.f } }; if (Track* on = p.track(a.track); !on->automation.contains(a.paramId)) on->automation << a.paramId; p.clips.push_back(a); } break;
    case 22: if (t && t->isInstrument() && !Extensions::get().noteEffects.empty() && t->noteEffects.size() < 4) t->noteEffects.push_back(notefx::make(p, Extensions::get().noteEffects[size_t(pick(int(Extensions::get().noteEffects.size())))].id)); break;
    case 23: if (t) modulation::addLfo(p, QStringLiteral("tr/%1/pan").arg(t->id)); break;
    case 24: if (t) modulation::link(p, pick(MACRO_COUNT), QStringLiteral("tr/%1/vol").arg(t->id)); break;
    case 25: if (t && t->effects.size() < 5) { EffectSlot e; e.uid = p.newId(); e.type = EffectType::Compressor; e.params = defaultValues(effectParams(e.type)); if (const int s = sidechainParam(e.type); s >= 0) e.params[size_t(s)] = float(p.trackNumber(other)); t->effects.push_back(e); } break;
    case 26: if (p.lyrics.size() < 12) p.lyrics.insert(p.lyrics.begin() + pick(int(p.lyrics.size()) + 1), { p.newId(), pick(4000), QStringLiteral("la") }); else p.lyrics.erase(p.lyrics.begin() + pick(int(p.lyrics.size()))); break;
    case 27: groups::join(p, t ? t->id : 0, other); break;
    case 0: if (p.tracks.size() < 14) p.addTrack(pick(3) ? TrackKind::Instrument : TrackKind::Bus, InstrumentType::Synth, QStringLiteral("Track")).params = defaultValues(instrumentParams(InstrumentType::Synth)); break;
    case 1: if (t && p.tracks.size() > 3) p.removeTrack(t->id); break;
    case 2: if (t) t->volume = float(pick(100)) / 100.f; break;
    case 3: if (t) t->pan = float(pick(200) - 100) / 100.f; break;
    case 4: if (t && t->effects.size() < 5) { EffectSlot e; e.uid = p.newId(); e.type = EffectType::Reverb; e.params = defaultValues(effectParams(e.type)); t->effects.push_back(e); } break;
    case 5: if (t && !t->effects.empty()) t->effects.erase(t->effects.begin() + pick(int(t->effects.size()))); break;
    case 6: if (t) p.moveTrack(t->id, p.tracks[size_t(pick(int(p.tracks.size())))].id); break;
    case 7: if (t && t->isInstrument() && p.clips.size() < 60) p.addNoteClip(t->id, pick(16) * TICKS_PER_BAR, TICKS_PER_BAR); break;
    case 8: if (c && p.clips.size() < 60) p.duplicateClip(c->id, pick(16) * TICKS_PER_BAR, pick(2)); break;
    case 9: if (c && p.clips.size() > 4) { p.removeClip(c->id); p.removeUnusedPatterns(); } break;
    case 10: if (c) c->start = pick(16) * TICKS_PER_BAR; break;
    case 11: if (t) for (const auto& o : p.tracks) if (o.kind == TrackKind::Bus && o.id != t->id && t->kind != TrackKind::Bus) t->output = o.id; break;
    case 12: p.bpm = 80 + pick(80); break;
    case 13: if (!p.patterns.empty()) { auto& n = p.patterns[size_t(pick(int(p.patterns.size())))].notes; if (!n.empty()) n.erase(n.begin() + pick(int(n.size()))); } break;
    default: if (!p.patterns.empty()) { auto& n = p.patterns[size_t(pick(int(p.patterns.size())))].notes; Note x; x.start = pick(16) * TICKS_PER_STEP; x.key = 48 + pick(24); x.velocity = float(pick(100)) / 100.f; n.push_back(x); } break;
    }
}
} // namespace

int runSessionSelfTest() {
    int failures = 0;
    auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };

    // ---- The list of values ----
    {
        Project p;
        buildFromTemplate(p, QStringLiteral("halfstar.trap"));
        Clip fade;              // the end of the song: the automation of the master is on no track
        fade.id = p.newId();
        fade.type = ClipType::Automation;
        fade.track = MASTER_ID;
        fade.paramId = QStringLiteral("tr/0/vol");
        fade.points = { { 0, 0.8f }, { TICKS_PER_BAR, 0.f } };
        p.clips.push_back(fade);
        const QJsonObject o = p.toJson();
        Project q;
        q.fromJson(doc::build(doc::flatten(o), o));
        check(doc::flatten(q.toJson()) == doc::flatten(o), "a project goes through the list of values unchanged");
        const doc::Doc a = doc::flatten(o);
        p.tracks[0].volume = 0.1f;
        p.removeTrack(p.tracks[1].id);
        doc::Doc b = a;
        const doc::Changes c = doc::diff(a, doc::flatten(p.toJson()));
        doc::apply(b, doc::changesFromJson(doc::toJson(c)));
        check(b == doc::flatten(p.toJson()), "changes travel as JSON");
    }

    // ---- Undo next to somebody else ----
    {
        auto& app = App::get();
        app.newProject(QStringLiteral("halfstar.trap"));
        int first, second;
        { auto g = app.project().lock(); first = app.project().tracks[0].id; second = app.project().tracks[1].id; app.project().tracks[0].volume = 0.11f; }
        app.commit(QStringLiteral("ours"));
        QJsonObject other;
        { Project q; { auto g = app.project().lock(); q.fromJson(app.project().toJson()); } q.track(second)->volume = 0.22f; other = q.toJson(); }
        app.loadShared(other);
        app.undo();
        check(app.project().track(first)->volume != 0.11f && app.project().track(second)->volume == 0.22f, "undo takes back our change and keeps theirs");
        app.redo();
        check(app.project().track(first)->volume == 0.11f && app.project().track(second)->volume == 0.22f, "redo too");
        app.newProject();
    }

    // ---- Opening and joining ----
    const QString code = sessions::makeCode();
    Player host, anna, ben;
    buildFromTemplate(host.project, QStringLiteral("halfstar.trap"));
    QString error;
    check(host.session->host(0, code, QStringLiteral("Host"), &error), "a session opens");
    const quint16 port = host.session->port();
    const QStringList here { QStringLiteral("127.0.0.1") };
    {
        Player wrong;
        wrong.session->join(here, port, QStringLiteral("AAAA-BBBB-CCCC"), QStringLiteral("Eve"));
        check(until([&] { return !wrong.over.isEmpty(); }) && wrong.project.clips.empty(), "a wrong code is refused");
        Player old(QStringLiteral("older"));
        old.session->join(here, port, code, QStringLiteral("Old"));
        check(until([&] { return !old.over.isEmpty(); }) && old.over.contains(QStringLiteral("version")), "another version is refused, and told why");
        QTcpSocket noise;
        noise.connectToHost(QStringLiteral("127.0.0.1"), port);
        noise.waitForConnected(1000);
        noise.write(QByteArray(200000, '\xff'));
        check(until([&] { return noise.state() == QAbstractSocket::UnconnectedState; }), "noise on the port is cut");
    }
    anna.session->join(here, port, code.toLower().remove(QLatin1Char('-')), QStringLiteral("Anna"));
    ben.session->join({ QStringLiteral("127.0.0.1") }, port, code, QStringLiteral("Ben <b>"));
    check(until([&] { return host.session->people().size() == 3 && anna.session->people().size() == 3 && ben.session->people().size() == 3; }), "two people join");
    const auto same = [&] { const QByteArray h = heard(host.project, host.folder); return h == heard(anna.project, anna.folder) && h == heard(ben.project, ben.folder); };
    const auto calm = [&] { return host.session->settled() && anna.session->settled() && ben.session->settled(); };
    check(until([&] { return calm() && same(); }), "they get the project");
    check(anna.session->people().at(ben.session->me()).name == QStringLiteral("Ben b"), "names are plain text");

    // ---- Everybody at once ----
    std::mt19937 rng(qEnvironmentVariableIsSet("HS_SEED") ? unsigned(qEnvironmentVariableIntValue("HS_SEED")) : 7u);
    Player* all[] = { &host, &anna, &ben };
    for (int round = 0; round < 6; ++round) {
        for (int i = 0; i < 120; ++i) {
            Player* p = all[rng() % 3];
            p->busy = rng() % 5 == 0;
            for (unsigned k = rng() % 3 + 1; k; --k) edit(p->project, rng);
            if (rng() % 3) p->session->projectEdited();
            if (rng() % 4 == 0) wait(int(rng() % 12));
        }
        if (round == 3) { anna.session->cutForTest(); for (int i = 0; i < 10; ++i) { edit(anna.project, rng); anna.session->projectEdited(); edit(host.project, rng); host.session->projectEdited(); } }
        for (Player* p : all) { p->busy = false; p->session->projectEdited(); }
        const bool ok = until([&] { return anna.session->state() == Session::State::Joined && calm() && same(); });
        const std::string what = round == 3 ? "the same after a network failure, with edits on both sides" : "the same project everywhere after 240 edits at once, round " + std::to_string(round + 1);
        check(ok, what.c_str());
        // And a song that holds together
        const Project& p = host.project;
        QString wrong;
        for (const Track& t : p.tracks) {
            if (p.leadsTo(t.output, t.id) || std::any_of(t.sends.begin(), t.sends.end(), [&](const Send& s) { return p.leadsTo(s.target, t.id) || !p.track(s.target); })) wrong = QStringLiteral("%1 goes round in circles").arg(t.name);
            if (t.notesFrom) if (const Track* from = p.track(t.notesFrom); !from || !from->isInstrument() || from->notesFrom) wrong = QStringLiteral("%1 plays the notes of a wrong track").arg(t.name);
            if (t.outputOf) if (const Track* from = p.track(t.outputOf); !from || !from->isInstrument()) wrong = QStringLiteral("%1 is the output of a wrong track").arg(t.name);
        }
        check(wrong.isEmpty(), qPrintable(QStringLiteral("nothing leads nowhere %1").arg(wrong)));
        if (!ok) {
            const auto a = heard(host.project, host.folder).split('\n'), b = heard(anna.project, anna.folder).split('\n'), c = heard(ben.project, ben.folder).split('\n');
            for (qsizetype i = 0, n = 0; i < a.size() && n < 6; ++i) if (a.value(i) != b.value(i) || a.value(i) != c.value(i)) { fprintf(stderr, "   %s | %s | %s\n", a.value(i).constData(), b.value(i).constData(), c.value(i).constData()); ++n; }
            break;
        }
    }
    {
        // The same name twice at the same moment, then one of the two goes away
        const auto add = [](Player& p) { Track& t = p.project.addTrack(TrackKind::Bus, InstrumentType::Sampler, QStringLiteral("Twin")); const int id = t.id; p.session->projectEdited(); return id; };
        const int first = add(host), second = add(anna);
        until([&] { return calm() && same() && ben.project.track(first) && ben.project.track(second); });
        // (the one that kept its name: the other must not take it back on some computers only)
        const int gone = host.project.track(first)->name == QStringLiteral("Twin") ? first : second;
        host.project.removeTrack(gone);
        host.session->projectEdited();
        check(until([&] { return calm() && !ben.project.track(gone) && !anna.project.track(gone) && same(); }), "two tracks given the same name at once are called the same everywhere");
    }
    {
        std::set<int> ids;
        bool unique = true;
        for (const auto& t : host.project.tracks) { unique &= ids.insert(t.id).second; for (const auto& e : t.effects) unique &= ids.insert(e.uid).second; }
        for (const auto& c : host.project.clips) unique &= ids.insert(c.id).second;
        check(unique, "nothing shares an id");
    }
    {
        const int loads = anna.loads;
        for (int i = 0; i < 5; ++i) { anna.project.bpm = 100 + i; anna.session->projectEdited(); wait(20); }
        until(calm);
        check(anna.loads == loads, "our own edits do not reload our project");
    }

    // ---- Sounds ----
    {
        QTemporaryDir mine;
        const QString wav = mine.filePath(QStringLiteral("My sound.wav"));
        { QFile f(wav); f.open(QIODevice::WriteOnly); QByteArray b("RIFF"); for (int i = 0; i < 900000; ++i) b += char(rng()); f.write(b); }
        Track& t = anna.project.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Mine"));
        t.params = defaultValues(instrumentParams(InstrumentType::Sampler));
        t.samplePath = wav;
        anna.session->projectEdited();
        const auto got = [&](Player& p) { for (const auto& x : p.project.tracks) if (x.name == QStringLiteral("Mine")) { QFile f(x.samplePath), g(wav); return x.samplePath != wav && f.open(QIODevice::ReadOnly) && g.open(QIODevice::ReadOnly) && f.readAll() == g.readAll(); } return false; };
        check(until([&] { return got(host) && got(ben); }, 15000), "a sound reaches the server, then the others");
        check(until([&] { return calm() && same(); }), "and the project stays the same everywhere");
        // The impulse response of an effect too
        const QString room = mine.filePath(QStringLiteral("My room.wav"));
        { QFile f(room); f.open(QIODevice::WriteOnly); QByteArray b("RIFF"); for (int i = 0; i < 300000; ++i) b += char(rng()); f.write(b); }
        {
            EffectSlot e;
            e.uid = anna.project.newId();
            e.type = EffectType::Reverb;
            e.params = defaultValues(effectParams(e.type));
            e.file = room;
            anna.project.tracks.back().effects.push_back(e);
        }
        anna.session->projectEdited();
        const auto gotRoom = [&](Player& p) { for (const auto& x : p.project.tracks) for (const auto& e : x.effects) if (!e.file.isEmpty()) { QFile f(e.file), g(room); return e.file != room && f.open(QIODevice::ReadOnly) && g.open(QIODevice::ReadOnly) && f.readAll() == g.readAll(); } return false; };
        check(until([&] { return gotRoom(host) && gotRoom(ben); }, 15000), "the sound of an effect reaches them too");
        // a path of somebody else's computer never comes in
        Track& bad = ben.project.addTrack(TrackKind::Instrument, InstrumentType::Vst3, QStringLiteral("Bad"));
        bad.pluginPath = QStringLiteral("//server/share/Evil.vst3");
        bad.samplePath = QStringLiteral("/etc/passwd");
        {
            EffectSlot e;
            e.uid = ben.project.newId();
            e.type = EffectType::Delay;
            e.params = defaultValues(effectParams(e.type));
            e.file = QStringLiteral("/etc/hostname");
            bad.effects.push_back(e);
        }
        ben.session->projectEdited();
        until([&] { for (const auto& x : host.project.tracks) if (x.name == QStringLiteral("Bad")) return true; return false; });
        bool clean = false;
        for (const auto& x : host.project.tracks) if (x.name == QStringLiteral("Bad")) clean = x.samplePath.isEmpty() && x.effects.size() == 1 && x.effects[0].file.isEmpty() && !x.pluginPath.contains(QLatin1Char('/')) && !x.pluginPath.contains(QLatin1Char('\\'));
        check(clean, "paths of another computer do not come in");
    }

    // ---- Messages, leaving ----
    QString heardText;
    QObject::connect(ben.session.get(), &Session::said, [&](const QString& who, const QColor&, const QString& text) { heardText = who + QLatin1Char(':') + text; });
    anna.session->say(QStringLiteral("hello"));
    check(until([&] { return heardText == QStringLiteral("Anna:hello"); }), "a message reaches the others");
    ben.session->leave();
    check(until([&] { return host.session->people().size() == 2 && anna.session->people().size() == 2; }) && !ben.project.tracks.empty(), "leaving keeps a copy of the project");
    host.session->leave();
    check(until([&] { return anna.session->state() == Session::State::Off; }) && anna.over.contains(QStringLiteral("closed")), "closing the session tells everybody");
    fprintf(stderr, failures ? "SELFTEST FAILED\n" : "SELFTEST OK\n");
    return failures;
}

} // namespace halfstar
