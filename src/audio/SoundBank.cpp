#include "SoundBankFiles.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <thread>

#include "miniaudio.h"

namespace halfstar::soundbank {

namespace {

bool isSfz(const QString& path) { return path.endsWith(QLatin1String(".sfz"), Qt::CaseInsensitive); }

// Everything the decoder gives, at the rate of the file
std::shared_ptr<Wave> readAll(ma_decoder& decoder) {
    auto w = std::make_shared<Wave>();
    const int channels = std::max(1, int(decoder.outputChannels));
    w->rate = float(decoder.outputSampleRate);
    std::vector<float> buffer(size_t(4096 * channels));
    for (;;) {
        ma_uint64 got = 0;
        ma_decoder_read_pcm_frames(&decoder, buffer.data(), 4096, &got);
        if (got == 0) break;
        for (size_t i = 0; i < size_t(got); ++i) {
            w->left.push_back(buffer[i * size_t(channels)]);
            if (channels > 1) w->right.push_back(buffer[i * size_t(channels) + 1]);
        }
        if (qint64(w->left.size()) * 4 > MAX_BYTES) break;
    }
    ma_decoder_uninit(&decoder);
    return w->left.empty() || w->rate <= 0 ? nullptr : w;
}

ma_decoder_config native() { return ma_decoder_config_init(ma_format_f32, 0, 0); }

// The loop and the key that samplers write in WAV files ("smpl")
void readSamplerChunk(const QString& path, Wave& w) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return;
    const QByteArray head = f.read(12);
    if (head.size() < 12 || !head.startsWith("RIFF") || head.mid(8, 4) != "WAVE") return;
    const auto u32 = [](const char* p) { quint32 v; std::memcpy(&v, p, 4); return v; };     // both are little endian
    for (;;) {
        const QByteArray chunk = f.read(8);
        if (chunk.size() < 8) return;
        const qint64 size = u32(chunk.constData() + 4), next = f.pos() + size + (size & 1);
        if (chunk.startsWith("smpl")) {
            const QByteArray d = f.read(std::min<qint64>(size, 60));
            if (d.size() < 36) return;
            if (const quint32 key = u32(d.constData() + 12); key < 128) w.root = int(key);
            if (u32(d.constData() + 28) < 1 || d.size() < 60) return;
            const quint32 from = u32(d.constData() + 44), to = u32(d.constData() + 48);     // `to` is the last frame played
            if (from < to && to < quint32(w.frames())) { w.loopStart = int(from); w.loopEnd = int(to) + 1; }
            return;
        }
        if (!f.seek(next) || next >= f.size()) return;
    }
}

} // namespace

std::shared_ptr<Wave> decodeFile(const QString& path) {
    const ma_decoder_config config = native();
    ma_decoder decoder;
#ifdef _WIN32
    const ma_result r = ma_decoder_init_file_w(reinterpret_cast<const wchar_t*>(path.utf16()), &config, &decoder);
#else
    const ma_result r = ma_decoder_init_file(QFile::encodeName(path).constData(), &config, &decoder);
#endif
    if (r != MA_SUCCESS) return nullptr;
    auto w = readAll(decoder);
    if (w) readSamplerChunk(path, *w);
    return w;
}

std::shared_ptr<Wave> decodeMemory(const char* data, qsizetype size) {
    const ma_decoder_config config = native();
    ma_decoder decoder;
    return ma_decoder_init_memory(data, size_t(size), &config, &decoder) == MA_SUCCESS ? readAll(decoder) : nullptr;
}

void decodeAll(std::vector<WaveJob>& jobs) {
    std::atomic<size_t> next { 0 };
    const auto work = [&] {
        for (size_t i = next++; i < jobs.size(); i = next++) jobs[i].wave = decodeFile(jobs[i].path);
    };
    std::vector<std::thread> others;
    const size_t count = std::min<size_t>({ jobs.size(), std::max(1u, std::thread::hardware_concurrency()), 8 });
    for (size_t i = 1; i < count; ++i) others.emplace_back(work);
    work();
    for (std::thread& t : others) t.join();
}

bool isBank(const QString& path) {
    return isSfz(path) || path.endsWith(QLatin1String(".sf2"), Qt::CaseInsensitive) || path.endsWith(QLatin1String(".sf3"), Qt::CaseInsensitive);
}

QStringList presets(const QString& path, QString* error) {
    struct Known { QDateTime when; QStringList names; };
    static QHash<QString, Known> known;
    const QFileInfo file(path);
    if (!file.exists()) {
        if (error) *error = QStringLiteral("The file \"%1\" is missing.").arg(file.fileName());
        return {};
    }
    if (const auto it = known.constFind(path); it != known.constEnd() && it->when == file.lastModified()) return it->names;
    const QStringList names = isSfz(path) ? sfz::presets(path, error) : sf2::presets(path, error);
    if (!names.isEmpty()) known.insert(path, { file.lastModified(), names });
    return names;
}

PresetPtr load(const QString& path, int preset, QString* error) {
    static QHash<QString, std::weak_ptr<const Preset>> loaded;
    const QString key = QStringLiteral("%1|%2|%3").arg(path).arg(preset).arg(QFileInfo(path).lastModified().toMSecsSinceEpoch());
    if (const PresetPtr p = loaded.value(key).lock()) return p;
    const PresetPtr p = isSfz(path) ? sfz::load(path, preset, error) : sf2::load(path, preset, error);
    for (auto it = loaded.begin(); it != loaded.end();) it = it->expired() ? loaded.erase(it) : std::next(it);
    if (p) loaded.insert(key, p);
    return p;
}

QStringList filesOf(const QString& path) { return isSfz(path) ? sfz::files(path) : QStringList(); }

} // namespace halfstar::soundbank
