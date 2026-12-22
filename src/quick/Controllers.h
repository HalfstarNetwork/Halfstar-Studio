#pragma once
// QML controllers: parameters and presets ("Params"), the mixer's effects and
// routing of the selected track ("Mixer").
#include <QObject>
#include <QVariantList>
#include "core/Project.h"

namespace halfstar {

// Parameters of instruments and effects, and their presets
class ParamBridge : public QObject {
    Q_OBJECT
    // Changes when the values may have changed by themselves (undo, preset, waveform...): a binding
    // that reads value() names it too, to be evaluated again
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)
public:
    explicit ParamBridge(QObject* parent = nullptr);
    int revision() const { return m_revision; }
    // [{ id, name, kind ("knob" | "toggle" | "choice" | "track"), choices, group, help }]
    Q_INVOKABLE QString help(const QString& name, const QString& group = {}) const;   // what a knob does
    Q_INVOKABLE QVariantList effectParams(int effectType, const QString& prefix) const;
    Q_INVOKABLE QVariantList instrumentParams(int instrumentType, const QString& prefix) const;
    static QVariantList knobsOf(const QString& prefix);     // of a VST3 plugin: "tr/3/v/", "fx/1/7/v/"
    Q_INVOKABLE QVariantList noteEffectParams(const QString& type, const QString& prefix) const;
    Q_INVOKABLE QVariantList lfoParams(const QString& prefix) const;
    // [{ number, name }]: the tracks that can drive an effect
    Q_INVOKABLE QVariantList sidechainTracks(const QString& prefix) const;
    // [{ name, position }]: the waves that an instrument can draw ("Graph" of its descriptor)
    Q_INVOKABLE QVariantList waves(int instrumentType) const;
    // Instruments made of a sound: { position, spread }, numbers of the parameters
    Q_INVOKABLE QVariantMap soundMap(int instrumentType) const;
    Q_INVOKABLE double value(const QString& id) const;
    Q_INVOKABLE void setValue(const QString& id, double v, bool commit = true);
    // Presets: kind is "Reverb", "Synth"... prefix is where the parameters live ("fx/2/7/")
    Q_INVOKABLE QString currentPreset(const QString& prefix, const QString& kind) const;   // the one the settings match, or ""
    Q_INVOKABLE QVariantList presets(const QString& kind) const;   // [{ name, factory, favorite }]
    Q_INVOKABLE void applyPreset(const QString& prefix, const QString& kind, const QString& name);
    Q_INVOKABLE void savePreset(const QString& prefix, const QString& kind);
    Q_INVOKABLE void removePreset(const QString& kind, const QString& name);
    Q_INVOKABLE void setFavorite(const QString& kind, const QString& name, bool on);
signals:
    void presetsChanged();
    void paramEdited(const QString& id);
    void revisionChanged();
private:
    int m_revision = 0;
};

// Effects and routing of the selected track
class MixerController : public QObject {
    Q_OBJECT
    Q_PROPERTY(int trackId READ trackId NOTIFY changed)
    Q_PROPERTY(QString trackName READ trackName NOTIFY changed)
    Q_PROPERTY(bool isMaster READ isMaster NOTIFY changed)
    Q_PROPERTY(bool frozen READ frozen NOTIFY changed)
    Q_PROPERTY(bool bare READ bare WRITE setBare NOTIFY changed)        // the track is heard without its effects
    Q_PROPERTY(QVariantList effects READ effects NOTIFY changed)        // [{ uid, name, enabled, type, vst, graph, compared, onB, part, amount }]
    Q_PROPERTY(int currentEffect READ currentEffect WRITE setCurrentEffect NOTIFY currentChanged)
    Q_PROPERTY(QVariantList outputs READ outputs NOTIFY changed)        // [{ id, name }]
    Q_PROPERTY(int outputIndex READ outputIndex NOTIFY changed)
    Q_PROPERTY(QVariantList sends READ sends NOTIFY changed)            // [{ target, name, param, pre }]
    Q_PROPERTY(double delay READ delay NOTIFY changed)                  // of the track, in milliseconds
    Q_PROPERTY(QVariantList otherTracks READ otherTracks NOTIFY changed) // [{ id, name }], the first one is nobody
    Q_PROPERTY(QVariantList sendTargets READ sendTargets NOTIFY changed) // buses without a send yet
public:
    explicit MixerController(QObject* parent = nullptr);
    int trackId() const;
    QString trackName() const;
    bool isMaster() const;
    bool frozen() const;
    Q_INVOKABLE void unfreeze();
    QVariantList effects() const { return m_effects; }
    int currentEffect() const { return m_current; }
    void setCurrentEffect(int uid);
    QVariantList outputs() const { return m_outputs; }
    int outputIndex() const { return m_outputIndex; }
    QVariantList sends() const { return m_sends; }
    QVariantList sendTargets() const { return m_sendTargets; }
    double delay() const { return m_delay; }

    Q_PROPERTY(int maxEffects READ maxEffects CONSTANT)
    int maxEffects() const { return MAX_EFFECTS_PER_TRACK; }
    // Loudness of the master since the song was started: { now, song, peak } in plain text, "–" for silence
    Q_INVOKABLE QVariantMap loudness() const;
    Q_INVOKABLE void showAddEffectMenu();
    Q_INVOKABLE void showChainMenu();       // saved chains, copy and paste
    Q_INVOKABLE void addEffectItem(const QString& item);   // from the Browser
    Q_INVOKABLE void moveEffect(int uid, int delta);
    Q_INVOKABLE void placeEffect(int uid, int before);      // before the effect at this place, or at the end
    Q_INVOKABLE void showEffectMenu(int uid);
    void copyEffect(int uid);
    void pasteEffect(int after = 0);                        // after this effect, 0: at the end
    void resetEffect(int uid);
    // Two settings of the same effect: goes to the other one. The first time, both are the same
    Q_INVOKABLE void compareEffect(int uid);
    // The effect as loud as the sound without it, from what was just heard; again: as it comes
    Q_INVOKABLE void sameLoudness(int uid);
    // The track without any of its effects, as loud as with them, until it is turned off or another one is selected
    Q_INVOKABLE void setBare(bool on);
    bool bare() const { return m_bareOn; }
    QVariantList otherTracks() const;
    Q_INVOKABLE void removeEffect(int uid);
    Q_INVOKABLE void setEffectEnabled(int uid, bool on);
    Q_INVOKABLE void setEffectPart(int uid, int part);      // EffectPart: what it works on
    Q_INVOKABLE void openPluginEditor(int uid);
    Q_INVOKABLE void chooseEffectSound(int uid);            // for effects that take a file
    Q_INVOKABLE void setEffectSound(int uid, const QString& file);      // a path or an address, "": none
    Q_INVOKABLE void setOutput(int index);
    Q_INVOKABLE void addSend(int busId);
    Q_INVOKABLE void removeSend(int busId);
    Q_INVOKABLE void setSendBeforeFader(int busId, bool on);
    Q_INVOKABLE void setDelay(double ms, bool done);        // below 0: the track is early

signals:
    void changed();
    void currentChanged();

private:
    void rebuild();
    void addEffect(int type);
    // linksOf: prefix of the settings whose LFOs and macros it keeps
    void insertEffect(EffectSlot e, int after, const QString& label, const QString& linksOf = {});
    EffectSlot m_copied;        // uid 0: nothing
    QVariantList m_effects, m_outputs, m_sends, m_sendTargets;
    int m_outputIndex = 0;
    double m_delay = 0;
    int m_current = -1;
    bool m_bareOn = false;
};

} // namespace halfstar
