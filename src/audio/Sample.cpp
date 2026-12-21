#include "Sample.h"

#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>

#include "miniaudio.h"
#include <signalsmith-stretch/signalsmith-stretch.h>

namespace halfstar {

void Sample::computePeaks(int buckets) {
    peaks.assign(size_t(buckets), 0.f);
    const int n = frames();
    if (n == 0) return;
    for (int b = 0; b < buckets; ++b) {
        int s0 = int(int64_t(b) * n / buckets), s1 = std::max(s0 + 1, int(int64_t(b + 1) * n / buckets));
        float m = 0;
        for (int i = s0; i < s1 && i < n; ++i) m = std::max(m, std::max(std::abs(left[size_t(i)]), std::abs(right[size_t(i)])));
        peaks[size_t(b)] = m;
    }
}

SampleCache& SampleCache::instance() {
    static SampleCache c;
    return c;
}

void SampleCache::setSampleRate(float sr) {
    std::lock_guard g(m_mutex);
    if (sr != m_sr) { m_cache.clear(); m_stretchCache.clear(); }
    m_sr = sr;
}

void SampleCache::clear() {
    std::lock_guard g(m_mutex);
    m_cache.clear();
    m_stretchCache.clear();
}

SamplePtr SampleCache::decodeFile(const QString& path, float targetSr, QString* error) {
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 2, ma_uint32(targetSr));
    ma_decoder dec;
#ifdef _WIN32
    ma_result r = ma_decoder_init_file_w(reinterpret_cast<const wchar_t*>(path.utf16()), &cfg, &dec);
#else
    ma_result r = ma_decoder_init_file(QFile::encodeName(path).constData(), &cfg, &dec);
#endif
    if (r != MA_SUCCESS) {
        if (error) *error = QStringLiteral("Could not read \"%1\" (unsupported format?)").arg(QFileInfo(path).fileName());
        return nullptr;
    }
    auto s = std::make_shared<Sample>();
    s->path = path;
    s->sampleRate = targetSr;
    std::vector<float> buf(4096 * 2);
    for (;;) {
        ma_uint64 got = 0;
        ma_decoder_read_pcm_frames(&dec, buf.data(), 4096, &got);
        if (got == 0) break;
        for (ma_uint64 i = 0; i < got; ++i) {
            s->left.push_back(buf[size_t(i * 2)]);
            s->right.push_back(buf[size_t(i * 2 + 1)]);
        }
        if (got < 4096) break;
    }
    ma_decoder_uninit(&dec);
    if (s->left.empty()) {
        if (error) *error = QStringLiteral("The file \"%1\" is empty.").arg(QFileInfo(path).fileName());
        return nullptr;
    }
    s->computePeaks();
    return s;
}

SamplePtr SampleCache::get(const QString& path, QString* error) {
    if (path.isEmpty()) return nullptr;
    {
        std::lock_guard g(m_mutex);
        auto it = m_cache.find(path);
        if (it != m_cache.end()) return it.value();
    }
    SamplePtr s = decodeFile(path, m_sr, error);
    if (s) {
        std::lock_guard g(m_mutex);
        m_cache.insert(path, s);
    }
    return s;
}

SamplePtr SampleCache::stretched(const QString& path, double ratio, float semitones) {
    SamplePtr src = get(path);
    if (!src) return nullptr;
    if (std::abs(ratio - 1.0) < 1e-4 && std::abs(semitones) < 1e-3) return src;
    const QString key = QStringLiteral("%1|%2|%3").arg(path).arg(ratio, 0, 'f', 5).arg(semitones, 0, 'f', 3);
    {
        std::lock_guard g(m_mutex);
        auto it = m_stretchCache.find(key);
        if (it != m_stretchCache.end()) return it.value();
    }
    signalsmith::stretch::SignalsmithStretch<float> st;
    st.presetDefault(2, m_sr);
    st.setTransposeSemitones(semitones);
    const int inLen = src->frames();
    const int outLen = std::max(1, int(std::round(inLen * ratio)));
    auto out = std::make_shared<Sample>();
    out->path = path;
    out->sampleRate = m_sr;
    out->left.assign(size_t(outLen), 0.f);
    out->right.assign(size_t(outLen), 0.f);

    // exact() takes the delay of the stretching away: a hit stays on its beat. It needs a minimum of
    // sound to begin with: short ones are followed by silence
    const int needed = int(st.outputSeekLength(float(1.0 / ratio))) + 1, more = std::max(0, needed - inLen);
    std::vector<float> l, r;
    const float* in[2] = { src->left.data(), src->right.data() };
    if (more > 0) {
        l = src->left;
        r = src->right;
        l.resize(size_t(inLen + more), 0.f);
        r.resize(size_t(inLen + more), 0.f);
        in[0] = l.data();
        in[1] = r.data();
    }
    const int total = std::max(outLen, int(std::round((inLen + more) * ratio)));
    out->left.resize(size_t(total), 0.f);
    out->right.resize(size_t(total), 0.f);
    float* o[2] = { out->left.data(), out->right.data() };
    st.exact(in, inLen + more, o, total);
    out->left.resize(size_t(outLen));
    out->right.resize(size_t(outLen));
    out->computePeaks();

    std::lock_guard g(m_mutex);
    m_stretchCache.insert(key, out);
    return out;
}

void SampleCache::trim(size_t bytes) {
    std::lock_guard g(m_mutex);
    const auto size = [](const SamplePtr& s) { return (s->left.size() + s->right.size()) * sizeof(float); };
    size_t all = 0;
    for (const auto& s : m_cache) all += size(s);
    for (const auto& s : m_stretchCache) all += size(s);
    for (auto* cache : { &m_stretchCache, &m_cache })
        for (auto it = cache->begin(); it != cache->end() && all > bytes;) {
            if (it.value().use_count() > 1) { ++it; continue; }
            all -= size(it.value());
            it = cache->erase(it);
        }
}

static void put16(QByteArray& b, uint16_t v) { b.append(char(v & 0xff)); b.append(char(v >> 8)); }
static void put32(QByteArray& b, uint32_t v) { for (int i = 0; i < 4; ++i) b.append(char((v >> (8 * i)) & 0xff)); }

bool SampleCache::writeWav(const QString& path, const float* L, const float* R, int frames, int sampleRate,
                           int bits, QString* error) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) *error = f.errorString();
        return false;
    }
    const bool isFloat = bits == 32;
    const int bytes = bits / 8;
    const uint32_t dataSize = uint32_t(frames) * 2u * uint32_t(bytes);
    QByteArray h;
    h.append("RIFF"); put32(h, 36 + dataSize); h.append("WAVE");
    h.append("fmt "); put32(h, 16); put16(h, isFloat ? 3 : 1); put16(h, 2); put32(h, uint32_t(sampleRate));
    put32(h, uint32_t(sampleRate) * 2u * uint32_t(bytes)); put16(h, uint16_t(2 * bytes)); put16(h, uint16_t(bits));
    h.append("data"); put32(h, dataSize);
    f.write(h);

    QByteArray chunk;
    chunk.reserve(65536);
    for (int i = 0; i < frames; ++i) {
        for (int c = 0; c < 2; ++c) {
            float v = std::clamp(c == 0 ? L[i] : R[i], -1.f, 1.f);
            if (isFloat) { uint32_t u; std::memcpy(&u, &v, 4); put32(chunk, u); }
            else if (bits == 16) put16(chunk, uint16_t(int16_t(std::lrint(v * 32767.f))));
            else {
                int32_t s = int32_t(std::lrint(v * 8388607.f));
                chunk.append(char(s & 0xff)); chunk.append(char((s >> 8) & 0xff)); chunk.append(char((s >> 16) & 0xff));
            }
        }
        if (chunk.size() > 60000) { f.write(chunk); chunk.clear(); }
    }
    f.write(chunk);
    return true;
}

double SampleCache::bpmInName(const QString& path) {
    static const QRegularExpression re(QStringLiteral("(\\d{2,3})\\s*_?(bpm|BPM|Bpm)"));
    const auto m = re.match(QFileInfo(path).fileName());
    const double b = m.hasMatch() ? m.captured(1).toDouble() : 0;
    return b >= 50 && b <= 250 ? b : 0;
}

double SampleCache::guessBpm(const QString& path, double seconds, double projectBpm) {
    if (const double named = bpmInName(path); named > 0) return named;
    // Otherwise assume a loop of a whole number of bars (1, 2, 4, 8, 16)
    if (seconds <= 0.5) return 0;
    double best = 0, bestDiff = 1e9;
    for (int bars : { 1, 2, 4, 8, 16 }) {
        double b = bars * 4.0 * 60.0 / seconds;
        while (b < 60) b *= 2;
        while (b > 200) b /= 2;
        double diff = std::abs(b - projectBpm) / projectBpm;
        if (diff < bestDiff) { bestDiff = diff; best = b; }
    }
    return best;
}

std::vector<float> SampleCache::detectTransients(const Sample& s, int maxSlices) {
    // Energy flux over 10 ms windows, peaks above an adaptive threshold
    std::vector<float> res { 0.f };
    const int n = s.frames();
    const int win = std::max(64, int(s.sampleRate * 0.01f));
    std::vector<float> e;
    for (int i = 0; i + win <= n; i += win) {
        float acc = 0;
        for (int k = i; k < i + win; ++k) acc += s.left[size_t(k)] * s.left[size_t(k)] + s.right[size_t(k)] * s.right[size_t(k)];
        e.push_back(std::sqrt(acc / win));
    }
    if (e.size() < 4) return res;
    std::vector<std::pair<float, int>> cands;
    for (size_t i = 2; i < e.size(); ++i) {
        float avg = (e[i - 1] + e[i - 2]) * 0.5f + 1e-4f;
        float ratio = e[i] / avg;
        if (ratio > 1.8f && e[i] > 0.02f) cands.push_back({ ratio * e[i], int(i) });
    }
    std::sort(cands.begin(), cands.end(), [](auto& a, auto& b) { return a.first > b.first; });
    std::vector<int> picked;
    const int minGap = int(0.06f * s.sampleRate / win) + 1; // at least 60 ms between slices
    for (auto& [score, idx] : cands) {
        if (int(picked.size()) >= maxSlices - 1) break;
        bool ok = idx > minGap;
        for (int p : picked) if (std::abs(p - idx) < minGap) { ok = false; break; }
        if (ok) picked.push_back(idx);
    }
    std::sort(picked.begin(), picked.end());
    for (int p : picked) res.push_back(float(double(p - 1) * win / n));
    return res;
}

} // namespace halfstar
