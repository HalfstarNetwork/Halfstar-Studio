#include "EffectGraph.h"
#include "PluginManager.h"

#include <QJsonArray>
#include <map>

namespace halfstar {

using dsp::EqBand;

static EffectGraph read(EffectType type) {
    EffectGraph g;
    const auto* plugin = PluginManager::instance().provider(nativeProvides(type));
    if (!plugin || plugin->graph.isEmpty()) return g;
    const auto& infos = effectParams(type);
    const auto param = [&](const QJsonObject& o, const char* key) {
        const QString name = o.value(QLatin1String(key)).toString();
        if (!name.isEmpty()) for (size_t i = 0; i < infos.size(); ++i) if (infos[i].name == name) return int(i);
        return -1;
    };
    const QString kind = plugin->graph.value("Kind").toString();
    if (kind == QStringLiteral("eq")) {
        for (const QJsonValue v : plugin->graph.value("Bands").toArray()) {
            const QJsonObject o = v.toObject();
            EffectGraph::Band b;
            b.freq = param(o, "Freq");
            if (b.freq < 0) continue;
            b.gain = param(o, "Gain");
            b.q = param(o, "Q");
            b.shape = param(o, "Shape");
            // a list of the plugin, or the name of a shape
            if (b.shape >= 0 && infos[size_t(b.shape)].kind == ParamKind::Choice) b.group = infos[size_t(b.shape)].group;
            else { b.shape = -1; b.fixedShape = EqBand::shapeOf(o.value("Shape").toString().toStdString(), &b.fixedSlope); }
            g.bands.push_back(b);
        }
        g.moves = plugin->graph.value("Moves").toBool();
        if (!g.bands.empty()) g.kind = EffectGraph::Kind::Eq;
    } else if (kind == QStringLiteral("dynamics")) {
        g.threshold = param(plugin->graph, "Threshold");
        g.ratio = param(plugin->graph, "Ratio");
        g.makeup = param(plugin->graph, "Makeup");
        g.knee = float(plugin->graph.value("Knee").toDouble());
        if (g.threshold >= 0 && g.ratio >= 0) g.kind = EffectGraph::Kind::Dynamics;
    } else if (kind == QStringLiteral("filter")) {
        g.type = param(plugin->graph, "Type");
        g.frequency = param(plugin->graph, "Freq");
        g.resonance = param(plugin->graph, "Resonance");
        g.mix = param(plugin->graph, "Mix");
        if (g.type >= 0 && g.frequency >= 0 && g.resonance >= 0) g.kind = EffectGraph::Kind::Filter;
    } else if (kind == QStringLiteral("bands")) {
        const auto read = [&](const char* key, std::vector<int>& list) {
            for (const QJsonValue v : plugin->graph.value(QLatin1String(key)).toArray())
                if (const int i = param(QJsonObject { { "Name", v } }, "Name"); i >= 0) list.push_back(i);
        };
        read("Splits", g.splits);
        read("Gains", g.gains);
        if (!g.splits.empty() && g.gains.size() == g.splits.size() + 1) g.kind = EffectGraph::Kind::Bands;
    } else if (kind == QStringLiteral("decay")) {
        g.delay = param(plugin->graph, "Delay");
        g.kind = EffectGraph::Kind::Decay;
    } else if (kind == QStringLiteral("tuner")) {
        g.reference = param(plugin->graph, "Reference");
        g.kind = EffectGraph::Kind::Tuner;
    } else if (kind == QStringLiteral("shape")) {
        g.kind = EffectGraph::Kind::Shape;
    } else if (kind == QStringLiteral("echoes")) {
        g.kind = EffectGraph::Kind::Echoes;
    } else if (kind == QStringLiteral("hit")) {
        g.kind = EffectGraph::Kind::Hit;
    } else if (kind == QStringLiteral("level")) {
        g.beats = std::clamp(plugin->graph.value("Beats").toDouble(4), 0.25, 16.0);
        g.follows = plugin->graph.value("Follows").toBool();
        g.kind = EffectGraph::Kind::Level;
    } else if (kind == QStringLiteral("reduction")) {
        g.kind = EffectGraph::Kind::Reduction;
    }
    return g;
}

const EffectGraph& EffectGraph::of(EffectType type) {
    static std::map<EffectType, EffectGraph> known;
    const auto it = known.find(type);
    return it != known.end() ? it->second : known.emplace(type, read(type)).first->second;
}

EqBand::Shape EffectGraph::shapeOf(const Band& b, const std::vector<ParamInfo>& infos, const std::vector<float>& values, int* slope) const {
    if (b.shape >= 0) return EqBand::shapeOf(infos[size_t(b.shape)].choices.value(int(values[size_t(b.shape)])).toStdString(), slope);
    if (slope) *slope = b.fixedSlope;
    // A cut without a switch is off at the end of its knob
    const ParamInfo& f = infos[size_t(b.freq)];
    const float hz = values[size_t(b.freq)];
    if ((b.fixedShape == EqBand::LowCut && hz <= f.min * 1.05f) || (b.fixedShape == EqBand::HighCut && hz >= f.max * 0.995f)) return EqBand::Off;
    return b.fixedShape;
}

EqBand EffectGraph::filterOf(const Band& b, const std::vector<ParamInfo>& infos, const std::vector<float>& values, float sampleRate) const {
    EqBand eq;
    int slope = 12;
    const auto shape = shapeOf(b, infos, values, &slope);
    eq.set(shape, sampleRate, values[size_t(b.freq)], b.gain >= 0 ? values[size_t(b.gain)] : 0.f, b.q >= 0 ? values[size_t(b.q)] : 0.707f, slope);
    return eq;
}

double EffectGraph::outputLevel(double in, const std::vector<float>& values) const {
    const double over = in - double(values[size_t(threshold)]), slope = 1.0 - 1.0 / std::max(1.0, double(values[size_t(ratio)]));
    double less = 0;
    if (over > knee / 2) less = over * slope;
    else if (knee > 0 && over > -knee / 2) less = slope * (over + knee / 2) * (over + knee / 2) / (2 * knee);
    return in - less + (makeup >= 0 ? double(values[size_t(makeup)]) : 0.0);
}

} // namespace halfstar
