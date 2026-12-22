#pragma once
// Effect chains: all the effects of a track, with their settings, saved under a name.
// Ours come with the content plugins (Content/Chains/*.hschain); the user's are in
// <Music>/Halfstar Studio/Effect chains.
#include "Project.h"

#include <QJsonObject>
#include <QList>

namespace halfstar::chains {

struct Chain {
    QString name, type;     // type: "Vocals", "Drums", "Bass", "Master"..., "My chains" for the user's
    QString path;
    bool factory = false;
};

QList<Chain> list();
QJsonObject toJson(const std::vector<EffectSlot>& effects, const QString& name = {});
// The effects of a chain, without ids. Those that are not installed or turned off are named in `missing`
std::vector<EffectSlot> fromJson(const QJsonObject& o, QStringList* missing = nullptr);
std::vector<EffectSlot> load(const Chain& c, QStringList* missing = nullptr);
bool save(const QString& name, const std::vector<EffectSlot>& effects, QString* error);
bool exists(const QString& name);       // among the user's
bool remove(const Chain& c);            // to the recycle bin

// Puts effects on a track: instead of its own, or after them. Those with a key take the one of the
// project. Returns how many were added (a track has room for 32)
int apply(Project& p, int track, std::vector<EffectSlot> effects, bool replace);

// Any effect with a "Key" and a "Scale" (Pitch Correct, Resonator, one of somebody else) in those
// of the project
void tuneToProject(EffectSlot& e, const Project& p);

} // namespace halfstar::chains
