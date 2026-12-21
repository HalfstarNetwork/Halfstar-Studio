#pragma once
// Preset library for instruments and effects: factory presets plus user presets
// saved as JSON in <Music>/Halfstar Studio/Presets/<Kind>/<Name>.hspreset.
#include "Params.h"
#include <QList>
#include <QString>
#include <optional>
#include <vector>

namespace halfstar::presets {

struct Preset {
    QString kind;     // "Synth", "808", "Sampler", or an effect name ("Reverb"...)
    QString name;
    bool factory = false;
    bool favorite = false;
    QString path;
    QString type;         // instruments: "Bass", "Keys", "Lead", "Pad", "Pluck", "Bell", "Strings"
    QString library;      // name of the plugin it comes from ("Drill Pack"), empty for the user's own
    QStringList genres;   // styles that plugin is made for
    std::vector<std::pair<int, float>> values; // parameter index -> value
};

QString kindFor(InstrumentType t);
QString kindFor(EffectType t);
QString folder(const QString& kind);

QList<Preset> list(const QString& kind);           // favorites first, then factory, then user
QList<Preset> instrumentPresets();                 // of every native instrument (Browser)
bool save(const QString& kind, const QString& name, const std::vector<float>& params, QString* error);
bool remove(const Preset& p);
void setFavorite(const Preset& p, bool on);
void apply(const Preset& p, std::vector<float>& params);
std::optional<Preset> find(const QString& kind, const QString& name);
// Applies a preset by name if it exists (templates use this); false if not found
bool applyNamed(const QString& kind, const QString& name, std::vector<float>& params);

} // namespace halfstar::presets
