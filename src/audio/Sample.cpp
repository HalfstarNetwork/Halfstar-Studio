#include "Sample.h"
#include "Voice.h"

#include <QSet>
#include <QDateTime>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <atomic>
#include <functional>
#include <thread>
#include <algorithm>
#include <cmath>

#include "miniaudio.h"
#include <signalsmith-stretch/signalsmith-stretch.h>

namespace halfstar {

void Sample::computePeaks() {
    // Fine enough to stay sharp when zoomed in, also on a long recording
    const int buckets = std::clamp(frames() / 256, 2048, 1 << 18);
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

void SampleCache::forget(const QString& path) {
    std::lock_guard g(m_mutex);
    m_cache.remove(path);
    const QString before = path + QLatin1Char('|');
    for (auto it = m_stretchCache.begin(); it != m_stretchCache.end();) it = it.key().startsWith(before) ? m_stretchCache.erase(it) : std::next(it);
}

void SampleCache::copied(const QString& from, const QString& to) {
    std::lock_guard g(m_mutex);
    if (const SamplePtr s = m_cache.value(from)) m_cache.insert(to, s);
    const QString before = from + QLatin1Char('|');
    QHash<QString, SamplePtr> more;
    for (auto it = m_stretchCache.cbegin(); it != m_stretchCache.cend(); ++it) if (it.key().startsWith(before)) more.insert(to + QLatin1Char('|') + it.key().mid(before.size()), it.value());
    m_stretchCache.insert(more);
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
    ma_uint64 length = 0;
    if (ma_decoder_get_length_in_pcm_frames(&dec, &length) == MA_SUCCESS && length < (ma_uint64(1) << 28)) {
        s->left.reserve(size_t(length) + 4096);
        s->right.reserve(size_t(length) + 4096);
    }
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

SamplePtr SampleCache::shown(const QString& path) {
    if (path.isEmpty()) return nullptr;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    {
        std::lock_guard g(m_mutex);
        if (const auto it = m_cache.constFind(path); it != m_cache.constEnd()) return it.value();
        if (const auto it = m_unreadable.constFind(path); it != m_unreadable.constEnd() && now - it.value() < 3000) return nullptr;
    }
    const SamplePtr s = get(path);
    std::lock_guard g(m_mutex);
    if (s) m_unreadable.remove(path); else m_unreadable.insert(path, now);
    return s;
}

static QString stretchKey(const QString& name, double ratio, float semitones) {
    return QStringLiteral("%1|%2|%3").arg(name).arg(ratio, 0, 'f', 5).arg(semitones, 0, 'f', 3);
}
static QString warpKey(const QString& name, const std::vector<SampleCache::Place>& by, float semitones) {
    const QByteArray bytes(reinterpret_cast<const char*>(by.data()), qsizetype(by.size() * sizeof(SampleCache::Place)));
    return QStringLiteral("%1|w%2|%3").arg(name, QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha1).toHex())).arg(semitones, 0, 'f', 3);
}

// Runs the jobs on the cores, this thread included. The computer stays usable: one core is left
static void together(const std::vector<std::function<void()>>& jobs) {
    std::atomic<size_t> next { 0 };
    const auto work = [&] { for (size_t i; (i = next++) < jobs.size();) jobs[i](); };
    std::vector<std::thread> others;
    const size_t cores = std::clamp<size_t>(std::thread::hardware_concurrency(), 2, 9) - 1;
    for (size_t i = 1; i < std::min(jobs.size(), std::max<size_t>(cores, 2)); ++i) others.emplace_back(work);
    work();
    for (auto& t : others) t.join();
}

void SampleCache::prepare(const std::vector<Request>& wanted) {
    // The files first, then what is made from them. Each one once, whatever the number of clips that play it
    std::vector<std::function<void()>> jobs;
    QSet<QString> seen;
    {
        std::lock_guard g(m_mutex);
        for (const Request& r : wanted) {
            if (r.path.isEmpty() || m_cache.contains(r.path) || seen.contains(r.path)) continue;
            seen.insert(r.path);
            jobs.push_back([this, path = r.path] { get(path); });
        }
    }
    if (jobs.size() > 1) together(jobs);
    jobs.clear();
    seen.clear();
    for (const Request& r : wanted) {
        const bool warp = r.by && !r.by->empty();
        if (!warp && std::abs(r.ratio - 1.0) < 1e-4 && std::abs(r.semitones) < 1e-3) continue;
        QString name;
        if (!source(r.path, r.voice, name)) continue;
        const QString key = warp ? warpKey(name, *r.by, r.semitones) : stretchKey(name, r.ratio, r.semitones);
        if (seen.contains(key)) continue;
        {
            std::lock_guard g(m_mutex);
            if (m_stretchCache.contains(key)) continue;
        }
        seen.insert(key);
        jobs.push_back([this, r, warp] { if (warp) warped(r.path, *r.by, r.semitones, r.voice); else stretched(r.path, r.ratio, r.semitones, r.voice); });
    }
    if (jobs.size() > 1) together(jobs);
}

SamplePtr SampleCache::source(const QString& path, const VoiceNotes* notes, QString& key) {
    key = path;
    if (!notes || std::none_of(notes->begin(), notes->end(), [](const VoiceNote& n) { return n.moved(); })) return get(path);
    QCryptographicHash hash(QCryptographicHash::Sha1);
    for (const VoiceNote& n : *notes) if (n.moved()) hash.addData(QByteArray::number(n.from) + ' ' + QByteArray::number(n.to) + ' ' + QByteArray::number(n.pitch) + ' ' + QByteArray::number(n.target) + ' ' + QByteArray::number(n.steady) + '\n');
    key = path + QStringLiteral("|v") + QString::fromLatin1(hash.result().toHex());
    {
        std::lock_guard g(m_mutex);
        if (const auto it = m_stretchCache.find(key); it != m_stretchCache.end()) return it.value();
    }
    const SamplePtr s = get(path);
    const auto heard = voice::contourOf(path);
    if (!s || !heard) return s;
    const SamplePtr out = voice::retuned(*s, *heard, *notes);
    std::lock_guard g(m_mutex);
    m_stretchCache.insert(key, out);
    return out;
}

SamplePtr SampleCache::stretched(const QString& path, double ratio, float semitones, const VoiceNotes* voice) {
    QString name;
    SamplePtr src = source(path, voice, name);
    if (!src) return nullptr;
    if (std::abs(ratio - 1.0) < 1e-4 && std::abs(semitones) < 1e-3) return src;
    const QString key = stretchKey(name, ratio, semitones);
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

SamplePtr SampleCache::warped(const QString& path, const std::vector<Place>& by, float semitones, const VoiceNotes* voice) {
    QString name;
    SamplePtr src = source(path, voice, name);
    if (!src || by.size() < 2) return src;
    const QString key = warpKey(name, by, semitones);
    {
        std::lock_guard g(m_mutex);
        const auto it = m_stretchCache.find(key);
        if (it != m_stretchCache.end()) return it.value();
    }
    // Straight lines between the places, and as before after the last one
    const auto cross = [&](double x, bool toIn) {
        size_t i = 1;
        while (i + 1 < by.size() && (toIn ? by[i].out : by[i].in) < x) ++i;
        const Place &a = by[i - 1], &b = by[i];
        return toIn ? a.in + (x - a.out) * (b.in - a.in) / (b.out - a.out) : a.out + (x - a.in) * (b.out - a.out) / (b.in - a.in);
    };
    const double sr = m_sr;
    const int inLen = src->frames(), outLen = std::max(1, int(std::lround(cross(inLen / sr, false) * sr)));
    signalsmith::stretch::SignalsmithStretch<float> st;
    st.presetDefault(2, m_sr);
    st.setTransposeSemitones(semitones);
    auto out = std::make_shared<Sample>();
    out->path = path;
    out->sampleRate = m_sr;
    out->left.assign(size_t(outLen), 0.f);
    out->right.assign(size_t(outLen), 0.f);
    // What is given is ahead of what comes out by the delay of the stretching
    const int ahead = st.inputLatency(), late = st.outputLatency();
    const auto given = [&](int at) { return ahead + int(std::lround(cross((at + late) / sr, true) * sr)); };
    std::vector<float> l = src->left, r = src->right;
    const int most = std::max({ inLen, given(0) + 1, given(outLen) + 1 });
    l.resize(size_t(most), 0.f);
    r.resize(size_t(most), 0.f);
    const float* start[2] = { l.data(), r.data() };
    int from = given(0);
    st.outputSeek(start, from);
    constexpr int CHUNK = 1024;
    for (int at = 0; at < outLen; at += CHUNK) {
        const int n = std::min(CHUNK, outLen - at), to = std::max(from, given(at + n));
        const float* in[2] = { l.data() + from, r.data() + from };
        float* o[2] = { out->left.data() + at, out->right.data() + at };
        st.process(in, to - from, o, n);
        from = to;
    }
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
    bool whole = f.write(h) == h.size();

    QByteArray chunk;
    chunk.reserve(65536);
    // 16 bits: a little noise (triangular dither) keeps quiet fades from turning into distortion.
    // Silence stays silent.
    uint32_t seed = 0x9e3779b9u;
    const auto noise = [&seed] { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return float(seed) * (1.f / 4294967296.f); };
    for (int i = 0; i < frames; ++i) {
        for (int c = 0; c < 2; ++c) {
            float v = c == 0 ? L[i] : R[i];
            if (!isFloat) v = std::clamp(v, -1.f, 1.f);     // floating point has room above 0 dB: nothing is cut
            if (isFloat) { uint32_t u; std::memcpy(&u, &v, 4); put32(chunk, u); }
            else if (bits == 16) put16(chunk, uint16_t(int16_t(std::clamp(std::lrint(v * 32767.f + (v != 0.f ? noise() - noise() : 0.f)), -32768l, 32767l))));
            else {
                int32_t s = int32_t(std::lrint(v * 8388607.f));
                chunk.append(char(s & 0xff)); chunk.append(char((s >> 8) & 0xff)); chunk.append(char((s >> 16) & 0xff));
            }
        }
        if (chunk.size() > 60000) { whole &= f.write(chunk) == chunk.size(); chunk.clear(); }
    }
    whole &= f.write(chunk) == chunk.size();
    if (f.flush() && whole && f.error() == QFileDevice::NoError) return true;
    if (error) *error = f.errorString();        // the disk is full, or was unplugged
    f.close();
    f.remove();
    return false;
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
