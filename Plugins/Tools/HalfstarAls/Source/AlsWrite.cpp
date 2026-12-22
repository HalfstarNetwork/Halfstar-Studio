#include "Als.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QXmlStreamWriter>
#include <algorithm>
#include <cmath>

#include <miniz.h>

namespace halfstar::als {

namespace {

// ---------------------------------------------------------------------------
// A set has hundreds of settings that a program expects to find, nearly all at rest. They are written
// here in short:  Tag=value  Tag{ children }  Tag[attribute=value]  Tag@3 (its Id)  Tag# (an Id of its
// own in the set).  '...' for values with spaces
// ---------------------------------------------------------------------------
class Writer {
public:
    QByteArray out;
    QXmlStreamWriter xml { &out };
    int next = 1000;            // Ids that things of the set point to

    void put(const QString& s) { qsizetype at = 0; list(s, at); }
    void open(const QString& tag) { xml.writeStartElement(tag); }
    void close() { xml.writeEndElement(); }
    void value(const QString& tag, const QString& v) { xml.writeEmptyElement(tag); xml.writeAttribute(QStringLiteral("Value"), v); }
    void value(const QString& tag, double v) { value(tag, QString::number(v, 'g', 15)); }

private:
    static bool letter(QChar c) { return c.isLetterOrNumber() || c == QLatin1Char('.') || c == QLatin1Char('_'); }
    static QString word(const QString& s, qsizetype& at) { const qsizetype from = at; while (at < s.size() && letter(s[at])) ++at; return s.mid(from, at - from); }
    static QString text(const QString& s, qsizetype& at) {
        const qsizetype from = ++at;
        if (s[from - 1] == QLatin1Char('\'')) { while (at < s.size() && s[at] != QLatin1Char('\'')) ++at; return s.mid(from, at++ - from); }
        --at;
        while (at < s.size() && !s[at].isSpace() && s[at] != QLatin1Char('{') && s[at] != QLatin1Char('}') && s[at] != QLatin1Char(']')) ++at;
        return s.mid(from - 1, at - from + 1);
    }
    void list(const QString& s, qsizetype& at) {
        while (at < s.size()) {
            if (s[at].isSpace()) { ++at; continue; }
            if (s[at] == QLatin1Char('}')) { ++at; return; }
            const QString tag = word(s, at);
            if (tag.isEmpty()) { ++at; continue; }      // never in what is written below
            xml.writeStartElement(tag);
            bool more = true;
            while (more && at < s.size()) {
                switch (s[at].unicode()) {
                case '#': ++at; xml.writeAttribute(QStringLiteral("Id"), QString::number(next++)); break;
                case '@': ++at; xml.writeAttribute(QStringLiteral("Id"), word(s, at)); break;
                case '=': ++at; xml.writeAttribute(QStringLiteral("Value"), text(s, at)); break;
                case '[': { ++at; const QString name = word(s, at); ++at; xml.writeAttribute(name, text(s, at)); ++at; break; }
                case '{': ++at; list(s, at); more = false; break;
                default: more = false;
                }
            }
            xml.writeEndElement();
        }
    }
};

// ---------------------------------------------------------------------------
// What repeats
// ---------------------------------------------------------------------------
QString knob(const QString& tag, double v, double min, double max) {
    return QStringLiteral("%1{LomId=0 Manual=%2 MidiControllerRange{Min=%3 Max=%4} AutomationTarget#{LockEnvelope=0} ModulationTarget#{LockEnvelope=0}} ")
        .arg(tag, QString::number(v, 'g', 10), QString::number(min, 'g', 10), QString::number(max, 'g', 10));
}
QString button(const QString& tag, bool on) {
    return QStringLiteral("%1{LomId=0 Manual=%2 AutomationTarget#{LockEnvelope=0} MidiCCOnOffThresholds{Min=64 Max=127}} ").arg(tag, on ? QStringLiteral("true") : QStringLiteral("false"));
}
QString routing(const QString& tag, const QString& target, const QString& upper, const QString& lower) {
    return QStringLiteral("%1{Target='%2' UpperDisplayString='%3' LowerDisplayString='%4' MpeSettings{ZoneType=0 FirstNoteChannel=1 LastNoteChannel=15} MpePitchBendUsesTuning=true} ").arg(tag, target, upper, lower);
}
QString device(bool on = true) {        // every device begins like this, a sequencer and a mixer too
    return QStringLiteral("LomId=0 LomIdView=0 IsExpanded=true BreakoutIsExpanded=false ") + button(QStringLiteral("On"), on)
        + QStringLiteral("ModulationSourceCount=0 ParametersListWrapper[LomId=0] Pointee# LastSelectedTimeableIndex=0 LastSelectedClipEnvelopeIndex=0 LastPresetRef{Value} LockedScripts IsFolded=false "
                         "ShouldShowPresetName=false UserName='' Annotation='' SourceContext{Value} MpePitchBendUsesTuning=true ViewData='{}' ");
}
const QString NO_EVENTS = QStringLiteral("AutomationTransformViewState{IsTransformPending=false TimeAndValueTransforms} ");
QString grid(const QString& tag, bool snap) {
    return QStringLiteral("%1{FixedNumerator=1 FixedDenominator=16 GridIntervalPixel=20 Ntoles=2 SnapToGrid=%2 Fixed=false} ").arg(tag, snap ? QStringLiteral("true") : QStringLiteral("false"));
}
QString emptySlots() { return QStringLiteral("ClipSlotList{ClipSlot@0{LomId=0 ClipSlot{Value} HasStop=true}} "); }       // one scene, empty

// The end of what plays sounds
QString soundTargets() {
    QString s;
    for (const char* t : { "Volume", "Transposition", "TransientEnvelope", "GrainSize", "Flux", "SampleOffset", "ComplexProFormants", "ComplexProEnvelope" })
        s += QStringLiteral("%1ModulationTarget#{LockEnvelope=0} ").arg(QLatin1String(t));
    return s + QStringLiteral("PitchViewScrollPosition=-1073741824 SampleOffsetModulationScrollPosition=-1073741824 Recorder{IsArmed=false TakeCounter=1} ");
}
QString frozen() {
    return device() + emptySlots() + QStringLiteral("MonitoringEnum=1 KeepRecordMonitoringLatency=true Sample{ArrangerAutomation{Events ") + NO_EVENTS + QStringLiteral("}} ") + soundTargets();
}
QString mixer(bool on, const QString& more = {}, double level = 1) {
    return QStringLiteral("Mixer{") + device() + QStringLiteral("Sends ") + button(QStringLiteral("Speaker"), on) + QStringLiteral("SoloSink=false PanMode=0 ")
        + knob(QStringLiteral("Pan"), 0, -1, 1) + knob(QStringLiteral("SplitStereoPanL"), -1, -1, 1) + knob(QStringLiteral("SplitStereoPanR"), 1, -1, 1) + knob(QStringLiteral("Volume"), std::clamp(level, 0.0003162277571, 1.99526238), 0.0003162277571, 1.99526238)
        + QStringLiteral("ViewStateSessionTrackWidth=93 CrossFadeState{LomId=0 Manual=1 AutomationTarget#{LockEnvelope=0} MidiControllerRange{Min=0 Max=2}} SendsListWrapper[LomId=0] ") + more + QStringLiteral("} ");
}
QString routings(const QString& out, const QString& upper, const QString& lower) {
    return QStringLiteral("AutomationLanes{AutomationLanes{AutomationLane@0{SelectedDevice=0 SelectedEnvelope=0 IsContentSelectedInDocument=false LaneHeight=68}} AreAdditionalAutomationLanesFolded=false} "
                          "ClipEnvelopeChooserViewState{SelectedDevice=0 SelectedEnvelope=0 PreferModulationVisible=false} ")
        + routing(QStringLiteral("AudioInputRouting"), QStringLiteral("AudioIn/External/S0"), QStringLiteral("Ext. In"), QStringLiteral("1/2"))
        + routing(QStringLiteral("MidiInputRouting"), QStringLiteral("MidiIn/External.All/-1"), QStringLiteral("Ext: All Ins"), {})
        + routing(QStringLiteral("AudioOutputRouting"), out, upper, lower) + routing(QStringLiteral("MidiOutputRouting"), QStringLiteral("MidiOut/None"), QStringLiteral("None"), {});
}
const QString NO_DEVICES = QStringLiteral("DeviceChain{Devices SignalModulations} ");

// Colours are numbers there, whose look is only known to Live: the tracks take them in turn
int colorOf(int line) { return (line * 5 + 2) % 70; }

void panel(Writer& w) {
    w.xml.writeAttribute(QStringLiteral("SelectedToolPanel"), QStringLiteral("7"));
    for (const char* what : { "SelectedTransformationName", "SelectedGeneratorName" }) w.xml.writeAttribute(QLatin1String(what), QString());
}

void trackHead(Writer& w, const QString& name, int color) {
    w.put(QStringLiteral("LomId=0 LomIdView=0 IsContentSelectedInDocument=false PreferredContentViewMode=0 TrackDelay{Value=0 IsValueSampleBased=false}"));
    w.open(QStringLiteral("Name"));
    w.value(QStringLiteral("EffectiveName"), name);
    w.value(QStringLiteral("UserName"), name);
    w.put(QStringLiteral("Annotation='' MemorizedFirstClipName=''"));
    w.close();
    w.put(QStringLiteral("Color=%1").arg(color));
}
void trackMiddle(Writer& w, bool unfolded) {
    w.put(QStringLiteral("TrackGroupId=-1 TrackUnfolded=%1 DevicesListWrapper[LomId=0] ClipSlotsListWrapper[LomId=0] ArrangementClipsListWrapper[LomId=0] TakeLanesListWrapper[LomId=0] ViewData='{}' "
                         "TakeLanes{TakeLanes AreTakeLanesFolded=true} LinkedTrackGroupId=-1").arg(unfolded ? QStringLiteral("true") : QStringLiteral("false")));
}

// ---------------------------------------------------------------------------
// Clips
// ---------------------------------------------------------------------------
double beats(double ticks) { return ticks / PPQ; }

// from, to: what is heard of the content, in beats
void clipHead(Writer& w, const QString& tag, int id, const exchange::Part& part, const QString& name, int color, double from, const TimeSignature& meter) {
    const double start = beats(part.start), length = beats(part.length);
    w.xml.writeStartElement(tag);
    w.xml.writeAttribute(QStringLiteral("Id"), QString::number(id));
    w.xml.writeAttribute(QStringLiteral("Time"), QString::number(start, 'g', 15));
    w.put(QStringLiteral("LomId=0 LomIdView=0"));
    w.value(QStringLiteral("CurrentStart"), start);
    w.value(QStringLiteral("CurrentEnd"), start + length);
    w.open(QStringLiteral("Loop"));
    w.value(QStringLiteral("LoopStart"), from);
    w.value(QStringLiteral("LoopEnd"), from + length);
    w.put(QStringLiteral("StartRelative=0 LoopOn=false"));
    w.value(QStringLiteral("OutMarker"), from + length);
    w.value(QStringLiteral("HiddenLoopStart"), from);
    w.value(QStringLiteral("HiddenLoopEnd"), from + length);
    w.close();
    w.value(QStringLiteral("Name"), name);
    w.put(QStringLiteral("Annotation='' Color=%1 LaunchMode=0 LaunchQuantisation=0 TimeSignature{TimeSignatures{RemoteableTimeSignature@0{Numerator=%2 Denominator=%3 Time=0}}} Envelopes{Envelopes} "
                         "ScrollerTimePreserver{LeftTime=0 RightTime=0} TimeSelection{AnchorTime=0 OtherTime=0} Legato=false Ram=false GrooveSettings{GrooveId=-1} Disabled=false VelocityAmount=0 "
                         "FollowAction{FollowTime=4 IsLinked=true LoopIterations=1 FollowActionA=4 FollowActionB=0 FollowChanceA=100 FollowChanceB=0 JumpIndexA=1 JumpIndexB=1 FollowActionEnabled=false} ")
              .arg(color).arg(meter.beats).arg(meter.unit) + grid(QStringLiteral("Grid"), true)
          + QStringLiteral("FreezeStart=0 FreezeEnd=0 IsWarped=true TakeId=1 IsInKey=false ScaleInformation{Root=0 Name=0} AutomationEnvelopesListWrapper[LomId=0]"));
}

void noteClip(Writer& w, int id, const exchange::Part& part, const QString& name, int color, const TimeSignature& meter) {
    clipHead(w, QStringLiteral("MidiClip"), id, part, name, color, 0, meter);
    w.open(QStringLiteral("Notes"));
    w.open(QStringLiteral("KeyTracks"));
    int note = 1, line = 0;
    for (int key = 0; key < 128; ++key) {
        std::vector<Note> row;
        for (const Note& n : part.notes) if (n.key == key) row.push_back(n);
        if (row.empty()) continue;
        std::sort(row.begin(), row.end(), [](const Note& a, const Note& b) { return a.start < b.start; });
        w.xml.writeStartElement(QStringLiteral("KeyTrack"));
        w.xml.writeAttribute(QStringLiteral("Id"), QString::number(line++));
        w.open(QStringLiteral("Notes"));
        for (size_t i = 0; i < row.size(); ++i) {
            // Two notes of a key never overlap there
            int length = row[i].length;
            if (i + 1 < row.size()) length = std::min(length, row[i + 1].start - row[i].start);
            if (length <= 0) continue;
            w.xml.writeEmptyElement(QStringLiteral("MidiNoteEvent"));
            w.xml.writeAttribute(QStringLiteral("Time"), QString::number(beats(row[i].start), 'g', 15));
            w.xml.writeAttribute(QStringLiteral("Duration"), QString::number(beats(length), 'g', 15));
            w.xml.writeAttribute(QStringLiteral("Velocity"), QString::number(std::clamp(int(std::lround(row[i].velocity * 127)), 1, 127)));
            w.xml.writeAttribute(QStringLiteral("OffVelocity"), QStringLiteral("64"));
            w.xml.writeAttribute(QStringLiteral("NoteId"), QString::number(note++));
        }
        w.close();
        w.value(QStringLiteral("MidiKey"), key);
        w.close();
    }
    w.close();
    w.put(QStringLiteral("PerNoteEventStore{EventLists} NoteProbabilityGroups ProbabilityGroupIdGenerator{NextId=1} NoteIdGenerator{NextId=%1}").arg(note));
    w.close();
    w.put(QStringLiteral("BankSelectCoarse=-1 BankSelectFine=-1 ProgramChange=-1 NoteEditorFoldInZoom=-1 NoteEditorFoldInScroll=0 NoteEditorFoldOutZoom=-1 NoteEditorFoldOutScroll=0 NoteEditorFoldScaleZoom=-1 "
                         "NoteEditorFoldScaleScroll=0 NoteSpellingPreference=0 AccidentalSpellingPreference=3 PreferFlatRootNote=false ") + grid(QStringLiteral("ExpressionGrid"), false));
    w.close();
}

// The recording of a track, held at its place in the song
void soundClip(Writer& w, int id, const exchange::Part& part, const exchange::Line& line, const QString& name, int color, const exchange::Song& song, const TempoMap& map) {
    clipHead(w, QStringLiteral("AudioClip"), id, part, name, color, beats(part.start), song.meter);
    const QFileInfo file(line.recording);
    w.open(QStringLiteral("SampleRef"));
    w.open(QStringLiteral("FileRef"));
    w.put(QStringLiteral("RelativePathType=1"));        // from the folder of the set
    w.value(QStringLiteral("RelativePath"), file.dir().dirName() + QLatin1Char('/') + file.fileName());
    w.value(QStringLiteral("Path"), file.absoluteFilePath());
    w.put(QStringLiteral("Type=1 LivePackName='' LivePackId=''"));
    w.value(QStringLiteral("OriginalFileSize"), QString::number(file.size()));
    w.put(QStringLiteral("OriginalCrc=0 SourceHint=''"));
    w.close();
    w.value(QStringLiteral("LastModDate"), QString::number(file.lastModified().toSecsSinceEpoch()));
    w.put(QStringLiteral("SourceContext SampleUsageHint=0"));
    w.value(QStringLiteral("DefaultDuration"), QString::number(std::llround(line.seconds * song.rate)));
    w.value(QStringLiteral("DefaultSampleRate"), QString::number(song.rate));
    w.put(QStringLiteral("SamplesToAutoWarp=0"));
    w.close();
    w.put(QStringLiteral("Onsets{UserOnsets HasUserOnsets=false} WarpMode=4 GranularityTones=30 GranularityTexture=65 FluctuationTexture=25 TransientResolution=6 TransientLoopMode=2 TransientEnvelope=100 "
                         "ComplexProFormants=100 ComplexProEnvelope=128 Sync=true HiQ=true Fade=true Fades{FadeInLength=0 FadeOutLength=0 ClipFadesAreInitialized=true CrossfadeInState=0 FadeInCurveSkew=0 "
                         "FadeInCurveSlope=0 FadeOutCurveSkew=0 FadeOutCurveSlope=0 IsDefaultFadeIn=true IsDefaultFadeOut=true} PitchCoarse=0 PitchFine=0 SampleVolume=1"));
    // The recording follows the tempo of the song, wherever it changes
    std::vector<double> places { 0 };
    for (size_t i = 0; i < song.tempos.size(); ++i) {
        const TempoPoint& t = song.tempos[i];
        const double end = t.glide && i + 1 < song.tempos.size() ? song.tempos[i + 1].tick : t.tick;
        for (double at = t.tick; at <= end; at += PPQ / 4) if (at > places.back()) places.push_back(at);
    }
    places.push_back(std::max(places.back() + PPQ, std::ceil(map.tickAt(line.seconds))));
    places.push_back(places.back() + PPQ / 32.0);
    w.open(QStringLiteral("WarpMarkers"));
    for (size_t i = 0; i < places.size(); ++i) {
        w.xml.writeEmptyElement(QStringLiteral("WarpMarker"));
        w.xml.writeAttribute(QStringLiteral("Id"), QString::number(i));
        w.xml.writeAttribute(QStringLiteral("SecTime"), QString::number(map.secondsAt(places[i]), 'g', 15));
        w.xml.writeAttribute(QStringLiteral("BeatTime"), QString::number(beats(places[i]), 'g', 15));
    }
    w.close();
    w.put(QStringLiteral("SavedWarpMarkersForStretched MarkersGenerated=true IsSongTempoLeader=false"));
    w.close();
}

// ---------------------------------------------------------------------------
// Tracks
// ---------------------------------------------------------------------------
void track(Writer& w, int id, bool notes, const exchange::Line& line, const QString& name, bool on, int color, const exchange::Song& song, const TempoMap& map) {
    w.xml.writeStartElement(notes ? QStringLiteral("MidiTrack") : QStringLiteral("AudioTrack"));
    w.xml.writeAttribute(QStringLiteral("Id"), QString::number(id));
    panel(w);
    trackHead(w, name, color);
    w.put(QStringLiteral("AutomationEnvelopes{Envelopes}"));
    trackMiddle(w, true);
    w.put(QStringLiteral("SavedPlayingSlot=-1 SavedPlayingOffset=0 Freeze=false PostProcessFreezeClips=0"));
    w.open(QStringLiteral("DeviceChain"));
    w.put(routings(QStringLiteral("AudioOut/Main"), QStringLiteral("Master"), {}) + mixer(on));
    w.open(QStringLiteral("MainSequencer"));
    w.put(device() + emptySlots() + QStringLiteral("MonitoringEnum=%1 KeepRecordMonitoringLatency=true").arg(notes ? 1 : 2));
    w.open(notes ? QStringLiteral("ClipTimeable") : QStringLiteral("Sample"));
    w.open(QStringLiteral("ArrangerAutomation"));
    w.open(QStringLiteral("Events"));
    int clip = 0;
    if (notes) {
        for (const auto& part : line.parts) if (!part.notes.empty()) noteClip(w, clip++, part, part.name.isEmpty() ? line.name : part.name, color, song.meter);
    } else {
        // In one piece: a cut softens what it falls on, and clips begin where the sound does
        soundClip(w, clip++, { 0, int(std::ceil(map.tickAt(line.seconds))), {}, {} }, line, line.name, color, song, map);
    }
    w.close();
    w.put(NO_EVENTS);
    w.close();
    w.close();
    if (notes) {
        w.put(QStringLiteral("Recorder{IsArmed=false TakeCounter=1}"));
        QString controllers = QStringLiteral("MidiControllers{");
        for (int i = 0; i < 131; ++i) controllers += QStringLiteral("ControllerTargets.%1#{LockEnvelope=0} ").arg(i);
        w.put(controllers + QLatin1Char('}'));
    } else w.put(soundTargets());
    w.close();
    w.put(QStringLiteral("FreezeSequencer{") + frozen() + QStringLiteral("} ") + NO_DEVICES);
    w.close();
    if (notes)
        w.put(QStringLiteral("ReWireDeviceMidiTargetId=0 PitchbendRange=96 IsTuned=true ControllerLayoutRemoteable=0 ControllerLayoutCustomization{PitchClassSource=0 OctaveSource=2 KeyNoteTarget=60 StepSize=1 OctaveEvery=12 AllowedKeys=0 FillerKeysMapTo=0}"));
    else w.put(QStringLiteral("IsTuned=true"));
    w.close();
}

QString envelope(int id, int target, const QString& events) {
    return QStringLiteral("AutomationEnvelope@%1{EnvelopeTarget{PointeeId=%2} Automation{Events{").arg(id).arg(target) + events + QStringLiteral("} ") + NO_EVENTS + QStringLiteral("}} ");
}

void mainTrack(Writer& w, const exchange::Song& song) {
    const int tempoId = w.next++, meterId = w.next++, signature = signatureNumber(song.meter);
    QString tempo;
    int n = 0;
    const auto event = [&](double time, double bpm) { tempo += QStringLiteral("FloatEvent@%1[Time=%2][Value=%3] ").arg(n++).arg(QString::number(time, 'g', 15), QString::number(bpm, 'g', 15)); };
    constexpr double ALWAYS = -63072000;        // before everything: the value at rest
    event(ALWAYS, song.bpm);
    double now = song.bpm;
    bool gliding = false;
    for (const TempoPoint& t : song.tempos) {
        if (!gliding) event(beats(t.tick), now);        // it stays until there, and jumps
        event(beats(t.tick), t.bpm);
        now = t.bpm;
        gliding = t.glide;
    }
    w.xml.writeStartElement(QStringLiteral("MainTrack"));
    panel(w);
    trackHead(w, QStringLiteral("Main"), 4);
    w.put(QStringLiteral("AutomationEnvelopes{Envelopes{") + envelope(0, meterId, QStringLiteral("EnumEvent@0[Time=-63072000][Value=%1]").arg(signature)) + envelope(1, tempoId, tempo) + QStringLiteral("}}"));
    trackMiddle(w, false);
    const auto target = [](int id) { return QStringLiteral("AutomationTarget@%1{LockEnvelope=0} ").arg(id); };
    const QString more = QStringLiteral("Tempo{LomId=0 Manual=%1 MidiControllerRange{Min=60 Max=200} ").arg(QString::number(song.bpm, 'g', 15)) + target(tempoId) + QStringLiteral("ModulationTarget#{LockEnvelope=0}} TimeSignature{LomId=0 Manual=%1 ").arg(signature) + target(meterId)
        + QStringLiteral("MidiControllerRange{Min=0 Max=494}} ") + knob(QStringLiteral("GlobalGrooveAmount"), 100, 0, 131.25) + knob(QStringLiteral("CrossFade"), 0, -1, 1)
        + QStringLiteral("TempoAutomationViewBottom=60 TempoAutomationViewTop=200 UserTempoAutomation{Value} ");
    w.put(QStringLiteral("DeviceChain{") + routings(QStringLiteral("AudioOut/External/S0"), QStringLiteral("Ext. Out"), QStringLiteral("1/2")) + mixer(true, more, song.level)
          + QStringLiteral("FreezeSequencer{AudioSequencer@0{") + frozen() + QStringLiteral("}} ") + NO_DEVICES + QStringLiteral("}"));
    w.xml.writeEndElement();
}

void preHearTrack(Writer& w) {
    w.open(QStringLiteral("PreHearTrack"));
    panel(w);
    trackHead(w, QStringLiteral("Preview"), -1);
    w.put(QStringLiteral("AutomationEnvelopes{Envelopes}"));
    trackMiddle(w, false);
    w.put(QStringLiteral("DeviceChain{") + routings(QStringLiteral("AudioOut/External/S0"), QStringLiteral("Ext. Out"), QStringLiteral("1/2")) + mixer(true) + NO_DEVICES + QStringLiteral("}"));
    w.close();
}

// How the windows look, and the note tools: at rest
const char* const VIEW_BEFORE =
    "SessionScrollPos[X=0][Y=0] SelectedBreakpointValue=0 SignalModulations GlobalQuantisation=4 AutoQuantisation=0 ";
const char* const VIEW_MIDDLE =
    "InKey=false SmpteFormat=0 TimeSelection{AnchorTime=0 OtherTime=0} SequencerNavigator{BeatTimeHelper{CurrentZoom=0.25} ScrollerPos[X=0][Y=0] ClientSize[X=745][Y=490]} IsContentSplitterOpen=true "
    "IsExpressionSplitterOpen=true ExpressionLanes{MidiEditorLaneModel@0{Type=0 Size=41 IsMinimized=false} MidiEditorLaneModel@1{Type=1 Size=41 IsMinimized=false} MidiEditorLaneModel@2{Type=2 Size=41 IsMinimized=true} "
    "MidiEditorLaneModel@3{Type=3 Size=41 IsMinimized=true}} ContentLanes{MidiEditorLaneModel@0{Type=4 Size=41 IsMinimized=false} MidiEditorLaneModel@1{Type=5 Size=25 IsMinimized=true}} ViewStateFxSlotCount=4 "
    "ViewStateSessionMixerVolumeSectionHeight=120 ViewStateArrangerMixerVolumeSectionHeight=120 ShouldSceneTempoAndTimeSignatureBeVisible=false WaveformVerticalZoomFactor=1 IsWaveformVerticalZoomActive=true ";
const char* const VIEW_AFTER =
    "DetailClipKeyMidis TracksListWrapper[LomId=0] VisibleTracksListWrapper[LomId=0] ReturnTracksListWrapper[LomId=0] ScenesListWrapper[LomId=0] CuePointsListWrapper[LomId=0] SelectedDocumentViewInMainWindow=0 "
    "Annotation='' SoloOrPflSavedValue=true SoloInPlace=true CrossfadeCurve=2 LatencyCompensation=2 HighlightedTrackIndex=0 GroovePool{LomId=0 Grooves DefaultGrooveId=-1 GroovesListWrapper[LomId=0]} AutomationMode=false "
    "SnapAutomationToGrid=true ArrangementOverdub=false ColorSequenceIndex=0 AutoColorPickerForPlayerAndGroupTracks{NextColorIndex=0} AutoColorPickerForReturnAndMainTracks{NextColorIndex=0} ViewData='{}' "
    "ResetNonautomatedMidiControllersOnClipStarts=true MidiFoldIn=false MidiFoldMode=0 MultiClipFocusMode=false MultiClipLoopBarHeight=0 MidiPrelisten=false LinkedTrackGroups NoteSpellingPreference=0 "
    "AccidentalSpellingPreference=3 PreferFlatRootNote=false UseWarperLegacyHiQMode=false VideoWindowRect[Top=-2147483648][Left=-2147483648][Bottom=-2147483648][Right=-2147483648] ShowVideoWindow=true TuningSystems "
    "TrackHeaderWidth=93 ViewStateMainWindowClipDetailOpen=false ViewStateMainWindowHiddenOtherDocViewTypeClipDetailOpen=false ViewStateMainWindowHiddenOtherDocViewTypeDeviceDetailOpen=true "
    "ViewStateMainWindowDeviceDetailOpen=false ViewStateSecondWindowClipDetailOpen=false ViewStateSecondWindowDeviceDetailOpen=true ViewStates{MixerInArrangement=0 ArrangerMixerIO=1 ArrangerMixerSends=1 "
    "ArrangerMixerReturns=1 ArrangerMixerVolume=1 ArrangerMixerTrackOptions=0 ArrangerMixerCrossFade=0 ArrangerMixerTrackPerformanceImpactMeter=0 MixerInSession=1 SessionIO=1 SessionSends=1 SessionReturns=1 "
    "SessionVolume=1 SessionTrackOptions=0 SessionCrossFade=0 SessionTrackPerformanceImpactMeter=0 SessionShowOverView=0 ArrangerIO=1 ArrangerReturns=1 ArrangerVolume=1 ArrangerTrackOptions=0 ArrangerShowOverView=1} ";

const char* const NOTE_TOOLS =
    "NoteAlgorithms{ArpeggiateAlgorithm@0{NamedKeyMidiRemoteables{NamedRemoteableKeyMidi@20[Name=Rate] NamedRemoteableKeyMidi@21[Name=Steps] NamedRemoteableKeyMidi@22[Name=Distance] "
    "NamedRemoteableKeyMidi@23[Name=Gate] NamedRemoteableKeyMidi@24[Name=Style]} Rate=10 Steps=2 Distance=12 Gate=1 Style=0} "
    "SpanAlgorithm@1{NamedKeyMidiRemoteables{NamedRemoteableKeyMidi@12[Name=Mode] NamedRemoteableKeyMidi@13[Name=LengthVariation] NamedRemoteableKeyMidi@14[Name=LengthOffset]} Mode=1 "
    "ChordThreshold=10 LengthVariation=0 LengthOffset=0} ConnectAlgorithm@2{NamedKeyMidiRemoteables{NamedRemoteableKeyMidi@16[Name=Tie] NamedRemoteableKeyMidi@17[Name=Density] "
    "NamedRemoteableKeyMidi@18[Name=Spread] NamedRemoteableKeyMidi@19[Name=Rate]} Tie=0 Density=1 Spread=0 Rate=0} "
    "OrnamentAlgorithm@3{NamedKeyMidiRemoteables{NamedRemoteableKeyMidi@36[Name=FlamEnabled] NamedRemoteableKeyMidi@37[Name=FlamPosition] NamedRemoteableKeyMidi@38[Name=FlamVelocity] "
    "NamedRemoteableKeyMidi@39[Name=GraceNotesEnabled] NamedRemoteableKeyMidi@40[Name=GraceNotesChance] NamedRemoteableKeyMidi@41[Name=GraceNotesVelocity] "
    "NamedRemoteableKeyMidi@42[Name=GraceNotesPosition] NamedRemoteableKeyMidi@43[Name=GraceNotesAmount] NamedRemoteableKeyMidi@44[Name=GraceNotesPitch]} FlamEnabled=true "
    "FlamPosition=-0.200000003 FlamVelocity=0.5 GraceNotesEnabled=false GraceNotesChance=1 GraceNotesVelocity=0.5 GraceNotesPosition=-0.200000003 GraceNotesAmount=3 GraceNotesPitch=1} "
    "RecombineAlgorithm@4{NamedKeyMidiRemoteables{NamedRemoteableKeyMidi@20[Name=Dimension] NamedRemoteableKeyMidi@21[Name=Shuffle] NamedRemoteableKeyMidi@22[Name=Mirror] "
    "NamedRemoteableKeyMidi@23[Name=RotateAmount] NamedRemoteableKeyMidi@24[Name=RotateOnGrid]} PermutedDimension=0 Shuffle=false Mirror=false RotateAmount=0 RotateOnGrid=false} "
    "QuantizeAlgorithm@5{NamedKeyMidiRemoteables{NamedRemoteableKeyMidi@20[Name=TripletReference] NamedRemoteableKeyMidi@21[Name=QuantizeReference] NamedRemoteableKeyMidi@22[Name=Amount] "
    "NamedRemoteableKeyMidi@23[Name=QuantizeNoteStarts] NamedRemoteableKeyMidi@24[Name=QuantizeNoteEnds]} Reference=0 TripletReference=false QuantizeNoteStarts=true QuantizeNoteEnds=false "
    "Amount=100} StrumAlgorithm@6{NamedKeyMidiRemoteables{NamedRemoteableKeyMidi@16[Name=Threshold] NamedRemoteableKeyMidi@17[Name=Low] NamedRemoteableKeyMidi@18[Name=High] "
    "NamedRemoteableKeyMidi@19[Name=Tension]} ChordThreshold=0 StrumLow=0 StrumHigh=0 TensionAmount=0} TimeWarpAlgorithm@7{NamedKeyMidiRemoteables{NamedRemoteableKeyMidi@84[Name=StretchNoteEnd] "
    "NamedRemoteableKeyMidi@85[Name=PreserveTimeRange] NamedRemoteableKeyMidi@86[Name=Quantize] NamedRemoteableKeyMidi@87[Name=Value1] NamedRemoteableKeyMidi@88[Name=Time1] "
    "NamedRemoteableKeyMidi@89[Name=IsActive1] NamedRemoteableKeyMidi@90[Name=Value2] NamedRemoteableKeyMidi@91[Name=Time2] NamedRemoteableKeyMidi@92[Name=IsActive2] "
    "NamedRemoteableKeyMidi@93[Name=Value3] NamedRemoteableKeyMidi@94[Name=Time3] NamedRemoteableKeyMidi@95[Name=IsActive3]} Breakpoints{Breakpoint@0{Value=0.5 Time=0 Control1X=0.5 Control1Y=0.5 "
    "Control2X=0.5 Control2Y=0.5 IsActive=true} Breakpoint@1{Value=0.5 Time=0.5 Control1X=0.5 Control1Y=0.5 Control2X=0.5 Control2Y=0.5 IsActive=false} Breakpoint@2{Value=0.5 Time=1 Control1X=0.5 "
    "Control1Y=0.5 Control2X=0.5 Control2Y=0.5 IsActive=true}} StretchNoteEnd=true PreserveTimeRange=true Quantize=false} "
    "RhythmAlgorithm@8{NamedKeyMidiRemoteables{NamedRemoteableKeyMidi@56[Name=Density] NamedRemoteableKeyMidi@57[Name=Repetitions] NamedRemoteableKeyMidi@58[Name=Pattern] "
    "NamedRemoteableKeyMidi@59[Name=Steps] NamedRemoteableKeyMidi@60[Name=Pitch] NamedRemoteableKeyMidi@61[Name=Velocity] NamedRemoteableKeyMidi@62[Name=Accent] "
    "NamedRemoteableKeyMidi@63[Name=Period] NamedRemoteableKeyMidi@64[Name=Offset] NamedRemoteableKeyMidi@65[Name=Shift] NamedRemoteableKeyMidi@66[Name=StepDuration] "
    "NamedRemoteableKeyMidi@67[Name=Split] NamedRemoteableKeyMidi@68[Name=VelocityOffsetIncrement] NamedRemoteableKeyMidi@69[Name=VelocityOffsetDecrement]} Density=4 Repetitions=1 Pattern=14 "
    "PatternLength=8 Pitch=36 Velocity=100 Accent=127 Period=4 Offset=0 Shift=0 StepDuration=7 Split=0} StacksAlgorithm@9{NamedKeyMidiRemoteables{NamedRemoteableKeyMidi@48[Name=AppendChord] "
    "NamedRemoteableKeyMidi@49[Name=DeleteSelectedChord] NamedRemoteableKeyMidi@50[Name=RootPitch1] NamedRemoteableKeyMidi@51[Name=Inversion1] NamedRemoteableKeyMidi@52[Name=Rule1] "
    "NamedRemoteableKeyMidi@53[Name=Duration1] NamedRemoteableKeyMidi@54[Name=Offset1]} Sequence{Chord@8{RootDegree=0 Octave=3 RootPitch=60 Inversion=0 RuleNumber=0 Duration=1 Offset=0}}} "
    "ShapeAlgorithm@10{NamedKeyMidiRemoteables{NamedRemoteableKeyMidi@28[Name=ShapePresets] NamedRemoteableKeyMidi@29[Name=Rate] NamedRemoteableKeyMidi@30[Name=Tie] "
    "NamedRemoteableKeyMidi@31[Name=Density] NamedRemoteableKeyMidi@32[Name=MinPitch] NamedRemoteableKeyMidi@33[Name=MaxPitch] NamedRemoteableKeyMidi@34[Name=PitchVariation]} "
    "ShapeLevels{RemoteableFloat@0=0 RemoteableFloat@1=0.05000000075 RemoteableFloat@2=0.1000000015 RemoteableFloat@3=0.150000006 RemoteableFloat@4=0.200000003 RemoteableFloat@5=0.25 "
    "RemoteableFloat@6=0.3000000119 RemoteableFloat@7=0.349999994 RemoteableFloat@8=0.400000006 RemoteableFloat@9=0.4499999881 RemoteableFloat@10=0.5 RemoteableFloat@11=0.5500000119 "
    "RemoteableFloat@12=0.6000000238 RemoteableFloat@13=0.6499999762 RemoteableFloat@14=0.6999999881 RemoteableFloat@15=0.75 RemoteableFloat@16=0.8000000119 RemoteableFloat@17=0.8500000238 "
    "RemoteableFloat@18=0.8999999762 RemoteableFloat@19=0.9499999881 RemoteableFloat@20=1} ShapePresets=2 Rate=0 Tie=0 Density=1 MinPitch=60 MaxPitch=84 PitchVariation=0} "
    "SeedAlgorithm@11{NamedKeyMidiRemoteables{NamedRemoteableKeyMidi@32[Name=Density] NamedRemoteableKeyMidi@33[Name=MinPitch] NamedRemoteableKeyMidi@34[Name=MaxPitch] "
    "NamedRemoteableKeyMidi@35[Name=MinDuration] NamedRemoteableKeyMidi@36[Name=MaxDuration] NamedRemoteableKeyMidi@37[Name=MinVelocity] NamedRemoteableKeyMidi@38[Name=MaxVelocity] "
    "NamedRemoteableKeyMidi@39[Name=VerticalLimit]} NotesDensity=0.5 MinPitch=60 MaxPitch=84 MinDuration=-6 MaxDuration=-3 MinVelocity=30 MaxVelocity=100 VerticalLimit=4} "
    "PitchFilterAlgorithm@12{NamedKeyMidiRemoteables PitchClasses{RemoteableBool@168=false RemoteableBool@169=false RemoteableBool@170=false RemoteableBool@171=false RemoteableBool@172=false "
    "RemoteableBool@173=false RemoteableBool@174=false RemoteableBool@175=false RemoteableBool@176=false RemoteableBool@177=false RemoteableBool@178=false RemoteableBool@179=false} DrumPad=128 "
    "Invert=false} TimeFilterAlgorithm@13{NamedKeyMidiRemoteables Start=0 Length=0.25 Repeat=0 Invert=false}} ";

QByteArray pack(const QByteArray& xml) {
    mz_stream z {};
    if (mz_deflateInit2(&z, MZ_DEFAULT_LEVEL, MZ_DEFLATED, -MZ_DEFAULT_WINDOW_BITS, 9, MZ_DEFAULT_STRATEGY) != MZ_OK) return {};
    QByteArray body(qsizetype(mz_deflateBound(&z, mz_ulong(xml.size()))), Qt::Uninitialized);
    z.next_in = reinterpret_cast<const unsigned char*>(xml.constData());
    z.avail_in = unsigned(xml.size());
    z.next_out = reinterpret_cast<unsigned char*>(body.data());
    z.avail_out = unsigned(body.size());
    const bool ok = mz_deflate(&z, MZ_FINISH) == MZ_STREAM_END;
    body.truncate(qsizetype(z.total_out));
    mz_deflateEnd(&z);
    if (!ok) return {};
    static const char head[10] = { '\x1f', '\x8b', 8, 0, 0, 0, 0, 0, 0, '\xff' };
    QByteArray out(head, 10);
    out += body;
    const auto crc = uint32_t(mz_crc32(MZ_CRC32_INIT, reinterpret_cast<const unsigned char*>(xml.constData()), size_t(xml.size())));
    for (const uint32_t v : { crc, uint32_t(xml.size()) }) for (int i = 0; i < 4; ++i) out.append(char(v >> (8 * i) & 0xff));
    return out;
}

} // namespace

bool write(const QString& path, const exchange::Song& song, QStringList* notes, QString* error) {
    // The Ids that are used are known at the end only, and written at the beginning
    Writer tracks;
    const TempoMap map(song.bpm, song.tempos);
    tracks.open(QStringLiteral("Tracks"));
    int id = 0, line = 0;
    for (const auto& l : song.lines) {
        const int color = colorOf(line++);
        if (l.instrument) track(tracks, id++, true, l, l.name, false, color, song, map);        // the recording is heard, or both would be
        if (!l.recording.isEmpty()) track(tracks, id++, false, l, l.instrument ? l.name + QStringLiteral(" (recording)") : l.name, !l.muted, color, song, map);
    }
    if (!id) { if (error) *error = QStringLiteral("There is nothing to export yet."); return false; }
    tracks.close();
    mainTrack(tracks, song);
    preHearTrack(tracks);

    Writer w;
    w.xml.writeStartDocument();
    w.xml.writeStartElement(QStringLiteral("Ableton"));       // the name of the format, and the version it follows
    for (const auto& [k, v] : { std::pair { "MajorVersion", "5" }, { "MinorVersion", "12.0_12402" }, { "SchemaChangeCount", "5" }, { "Creator", "Halfstar Studio" }, { "Revision", "" } })
        w.xml.writeAttribute(QLatin1String(k), QLatin1String(v));
    w.open(QStringLiteral("LiveSet"));
    w.put(QStringLiteral("NextPointeeId=%1 OverwriteProtectionNumber=3076 LomId=0 LomIdView=0").arg(tracks.next));
    const QString place = QStringLiteral("TracksGoHere");
    w.xml.writeEmptyElement(place);
    w.put(QStringLiteral("SendsPre Scenes{Scene@0{FollowAction{FollowTime=4 IsLinked=true LoopIterations=1 FollowActionA=4 FollowActionB=0 FollowChanceA=100 FollowChanceB=0 JumpIndexA=0 JumpIndexB=0 "
                         "FollowActionEnabled=false} Name='' Annotation='' Color=-1 Tempo=%1 IsTempoEnabled=false TimeSignatureId=%2 IsTimeSignatureEnabled=false LomId=0 ClipSlotsListWrapper[LomId=0]}} "
                         "Transport{PhaseNudgeTempo=10 LoopOn=false LoopStart=0 LoopLength=%3 LoopIsSongStart=false CurrentTime=0 PunchIn=false PunchOut=false MetronomeTickDuration=0 DrawMode=false} ")
              .arg(QString::number(song.bpm, 'g', 15)).arg(signatureNumber(song.meter)).arg(beats(song.meter.barTicks()) * 4)
          + QLatin1String(VIEW_BEFORE) + grid(QStringLiteral("Grid"), true) + QStringLiteral("ScaleInformation{Root=0 Name=0} ") + QLatin1String(VIEW_MIDDLE));
    w.open(QStringLiteral("Locators"));
    w.open(QStringLiteral("Locators"));
    int number = 0;
    for (const Marker& m : song.markers) {
        w.xml.writeStartElement(QStringLiteral("Locator"));
        w.xml.writeAttribute(QStringLiteral("Id"), QString::number(number++));
        w.put(QStringLiteral("LomId=0"));
        w.value(QStringLiteral("Time"), beats(m.tick));
        w.value(QStringLiteral("Name"), m.name);
        w.put(QStringLiteral("Annotation='' IsSongStart=false"));
        w.close();
    }
    w.close();
    w.close();
    w.put(QLatin1String(VIEW_AFTER) + QLatin1String(NOTE_TOOLS));
    w.close();
    w.close();
    w.xml.writeEndDocument();

    QByteArray whole = w.out;
    whole.replace('<' + place.toLatin1() + "/>", tracks.out);
    const QByteArray bytes = pack(whole);
    QSaveFile f(path);
    if (bytes.isEmpty() || !f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit()) { if (error) *error = f.errorString(); return false; }
    if (notes) {
        *notes << QStringLiteral("Tracks with an instrument are there twice: a recording, which is what you hear, and their notes on a track that is turned off. To go on with an instrument of Live, turn that track on and put the instrument on it.");
        *notes << QStringLiteral("The recordings have the effects and the fader of each track in them, not those of buses and of the master.");
        *notes << QStringLiteral("It follows the format of Live 12: earlier versions cannot open it.");
    }
    return true;
}

} // namespace halfstar::als
