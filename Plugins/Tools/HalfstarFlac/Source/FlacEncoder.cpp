#include "FlacEncoder.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>

namespace halfstar::flac {

namespace {

constexpr int BLOCK = 4096;
constexpr int MAX_ORDER = 10;           // of the linear prediction
constexpr int PRECISION = 14;           // bits of its coefficients

// ---------------------------------------------------------------------------
// Bits, the most significant first
// ---------------------------------------------------------------------------
class Bits {
public:
    std::vector<uint8_t> bytes;
    void put(uint64_t value, int count) {
        while (count > 0) {
            const int take = std::min(count, 8 - m_used);
            m_byte = uint8_t(m_byte << take | (value >> (count - take) & ((1u << take) - 1)));
            m_used += take;
            count -= take;
            if (m_used == 8) { bytes.push_back(m_byte); m_byte = 0; m_used = 0; }
        }
    }
    void number(int64_t value, int count) { put(uint64_t(value) & ((uint64_t(1) << count) - 1), count); }     // two's complement
    void zeros(uint32_t count) {
        for (; count >= 32; count -= 32) put(0, 32);
        put(0, int(count));
    }
    void align() { if (m_used) put(0, 8 - m_used); }
private:
    uint8_t m_byte = 0;
    int m_used = 0;
};

uint8_t crc8(const uint8_t* p, size_t n) {
    uint8_t c = 0;
    for (size_t i = 0; i < n; ++i) { c ^= p[i]; for (int k = 0; k < 8; ++k) c = uint8_t(c & 0x80 ? c << 1 ^ 0x07 : c << 1); }
    return c;
}
uint16_t crc16(const uint8_t* p, size_t n) {
    static const auto table = [] {
        std::array<uint16_t, 256> t {};
        for (int i = 0; i < 256; ++i) { uint16_t c = uint16_t(i << 8); for (int k = 0; k < 8; ++k) c = uint16_t(c & 0x8000 ? c << 1 ^ 0x8005 : c << 1); t[size_t(i)] = c; }
        return t;
    }();
    uint16_t c = 0;
    for (size_t i = 0; i < n; ++i) c = uint16_t(c << 8 ^ table[size_t(c >> 8 ^ p[i])]);
    return c;
}

// ---------------------------------------------------------------------------
// What the prediction leaves is written with Rice codes, each part of the block with its own
// ---------------------------------------------------------------------------
struct Rice {
    int partitions = 0;                 // 2^n parts
    std::array<uint8_t, 256> parameters {};
    uint64_t bits = ~uint64_t(0);
};
uint32_t folded(int32_t v) { return uint32_t(v) << 1 ^ uint32_t(v >> 31); }      // 0, -1, 1, -2, 2...

// residual: from sample `order` of a block of n samples
Rice bestRice(const std::vector<int32_t>& residual, int n, int order) {
    int finest = 0;
    while (finest < 6 && n % (2 << finest) == 0 && (n >> (finest + 1)) > order) ++finest;
    // The sums of the finest parts give those of the others
    std::vector<uint64_t> sums(size_t(1) << finest);
    const int size = n >> finest;
    for (int i = order; i < n; ++i) sums[size_t(i / size)] += folded(residual[size_t(i - order)]);
    Rice best;
    for (int level = finest; level >= 0; --level) {
        Rice r;
        r.partitions = level;
        r.bits = 6;
        const int length = n >> level;
        for (int k = 0; k < 1 << level; ++k) {
            const uint64_t count = uint64_t(length - (k ? 0 : order)), sum = sums[size_t(k)];
            int parameter = 0;
            while (parameter < 30 && count << (parameter + 1) < sum) ++parameter;
            uint64_t cost = ~uint64_t(0);
            for (int p = std::max(0, parameter - 1); p <= std::min(30, parameter + 1); ++p)
                if (const uint64_t c = count * uint64_t(p + 1) + (sum >> p); c < cost) { cost = c; r.parameters[size_t(k)] = uint8_t(p); }
            r.bits += 5 + cost;
        }
        if (r.bits < best.bits) best = r;
        for (int k = 0; k < (1 << level) / 2; ++k) sums[size_t(k)] = sums[size_t(2 * k)] + sums[size_t(2 * k + 1)];
    }
    return best;
}

void writeRice(Bits& out, const Rice& r, const std::vector<int32_t>& residual, int n, int order) {
    out.put(1, 2);                      // parameters of 5 bits
    out.put(uint64_t(r.partitions), 4);
    const int length = n >> r.partitions;
    size_t at = 0;
    for (int k = 0; k < 1 << r.partitions; ++k) {
        const int p = r.parameters[size_t(k)];
        out.put(uint64_t(p), 5);
        for (int i = k ? 0 : order; i < length; ++i) {
            const uint32_t v = folded(residual[at++]);
            out.zeros(v >> p);
            out.put(1, 1);
            out.put(v & ((uint32_t(1) << p) - 1), p);
        }
    }
}

// ---------------------------------------------------------------------------
// One channel of a block
// ---------------------------------------------------------------------------
struct Channel {
    enum Kind { Constant, Verbatim, Fixed, Linear } kind = Verbatim;
    const std::vector<int32_t>* samples = nullptr;
    int bits = 0;                       // of a sample; one more for the difference of the channels
    int order = 0, shift = 0;
    std::array<int32_t, MAX_ORDER> coefficients {};
    std::vector<int32_t> residual;
    Rice rice;
    uint64_t cost = 0;
};

bool fits(int64_t v) { return v > -(int64_t(1) << 30) && v < (int64_t(1) << 30); }

void tryFixed(Channel& best, const std::vector<int32_t>& x, int order) {
    static constexpr int c[5][4] = { { 0, 0, 0, 0 }, { 1, 0, 0, 0 }, { 2, -1, 0, 0 }, { 3, -3, 1, 0 }, { 4, -6, 4, -1 } };
    const int n = int(x.size());
    std::vector<int32_t> r(size_t(n - order));
    for (int i = order; i < n; ++i) {
        int64_t v = x[size_t(i)];
        for (int k = 0; k < order; ++k) v -= int64_t(c[order][k]) * x[size_t(i - 1 - k)];
        if (!fits(v)) return;
        r[size_t(i - order)] = int32_t(v);
    }
    const Rice rice = bestRice(r, n, order);
    const uint64_t cost = 8 + uint64_t(order * best.bits) + rice.bits;
    if (cost >= best.cost) return;
    best.kind = Channel::Fixed;
    best.order = order;
    best.residual = std::move(r);
    best.rice = rice;
    best.cost = cost;
}

void tryLinear(Channel& best, const std::vector<int32_t>& x) {
    const int n = int(x.size());
    if (n < 64) return;
    // Autocorrelation of the block, with soft ends, then Levinson-Durbin
    std::vector<double> w(x.size());
    const double middle = (n - 1) / 2.0;
    for (int i = 0; i < n; ++i) { const double t = (i - middle) / (middle + 1); w[size_t(i)] = x[size_t(i)] * (1 - t * t); }
    std::array<double, MAX_ORDER + 1> r {};
    for (int lag = 0; lag <= MAX_ORDER; ++lag) for (int i = lag; i < n; ++i) r[size_t(lag)] += w[size_t(i)] * w[size_t(i - lag)];
    if (r[0] <= 0) return;
    std::array<double, MAX_ORDER> a {};
    double error = r[0];
    for (int order = 1; order <= MAX_ORDER; ++order) {
        double k = r[size_t(order)];
        for (int i = 0; i < order - 1; ++i) k -= a[size_t(i)] * r[size_t(order - 1 - i)];
        k /= error;
        const auto before = a;
        a[size_t(order) - 1] = k;
        for (int i = 0; i < order - 1; ++i) a[size_t(i)] = before[size_t(i)] - k * before[size_t(order - 2 - i)];
        error *= 1 - k * k;
        if (error <= 0) return;
        if (order != 4 && order != 8 && order != MAX_ORDER) continue;
        double biggest = 0;
        for (int i = 0; i < order; ++i) biggest = std::max(biggest, std::abs(a[size_t(i)]));
        const int shift = std::min(15, PRECISION - 1 - (biggest > 0 ? std::max(0, int(std::floor(std::log2(biggest))) + 1) : 0));
        if (shift < 0) continue;
        std::array<int32_t, MAX_ORDER> q {};
        double left = 0;                // what rounding loses goes to the next one
        for (int i = 0; i < order; ++i) {
            left += a[size_t(i)] * double(1 << shift);
            q[size_t(i)] = int32_t(std::clamp(std::lround(left), -(1l << (PRECISION - 1)), (1l << (PRECISION - 1)) - 1));
            left -= q[size_t(i)];
        }
        std::vector<int32_t> residual(size_t(n - order));
        bool ok = true;
        for (int i = order; i < n && ok; ++i) {
            int64_t sum = 0;
            for (int j = 0; j < order; ++j) sum += int64_t(q[size_t(j)]) * x[size_t(i - 1 - j)];
            const int64_t v = x[size_t(i)] - (sum >> shift);
            ok = fits(v);
            residual[size_t(i - order)] = int32_t(v);
        }
        if (!ok) continue;
        const Rice rice = bestRice(residual, n, order);
        const uint64_t cost = 8 + uint64_t(order * best.bits) + 9 + uint64_t(order * PRECISION) + rice.bits;
        if (cost >= best.cost) continue;
        best.kind = Channel::Linear;
        best.order = order;
        best.shift = shift;
        best.coefficients = q;
        best.residual = std::move(residual);
        best.rice = rice;
        best.cost = cost;
    }
}

Channel smallest(const std::vector<int32_t>& x, int bits) {
    Channel c;
    c.samples = &x;
    c.bits = bits;
    c.cost = 8 + uint64_t(bits) * x.size();
    if (std::all_of(x.begin(), x.end(), [&](int32_t v) { return v == x.front(); })) {
        c.kind = Channel::Constant;
        c.cost = 8 + uint64_t(bits);
        return c;
    }
    for (int order = 0; order <= 4 && order < int(x.size()); ++order) tryFixed(c, x, order);
    tryLinear(c, x);
    return c;
}

void write(Bits& out, const Channel& c) {
    const auto& x = *c.samples;
    const int n = int(x.size());
    const int type = c.kind == Channel::Constant ? 0 : c.kind == Channel::Verbatim ? 1 : c.kind == Channel::Fixed ? 8 + c.order : 32 + c.order - 1;
    out.put(uint64_t(type) << 1, 8);
    if (c.kind == Channel::Constant) { out.number(x.front(), c.bits); return; }
    if (c.kind == Channel::Verbatim) { for (const int32_t v : x) out.number(v, c.bits); return; }
    for (int i = 0; i < c.order; ++i) out.number(x[size_t(i)], c.bits);
    if (c.kind == Channel::Linear) {
        out.put(PRECISION - 1, 4);
        out.number(c.shift, 5);
        for (int i = 0; i < c.order; ++i) out.number(c.coefficients[size_t(i)], PRECISION);
    }
    writeRice(out, c.rice, c.residual, n, c.order);
}

void putUtf8(Bits& out, uint32_t v) {
    if (v < 0x80) { out.put(v, 8); return; }
    int more = 1;
    while (more < 5 && v >= uint32_t(1) << (6 * more + 6 - more)) ++more;
    out.put((0xffu << (7 - more) & 0xff) | v >> (6 * more), 8);
    while (more--) out.put(0x80 | (v >> (6 * more) & 0x3f), 8);
}

} // namespace

std::vector<uint8_t> encode(const std::vector<int32_t>& left, const std::vector<int32_t>& right, int bits, int rate, const uint8_t* md5) {
    const size_t total = std::min(left.size(), right.size());
    std::vector<std::vector<uint8_t>> frames;
    size_t least = 0, most = 0;
    std::vector<int32_t> l, r, middle, side;
    for (size_t at = 0, number = 0; at < total; at += BLOCK, ++number) {
        const size_t n = std::min<size_t>(BLOCK, total - at);
        l.assign(left.begin() + long(at), left.begin() + long(at + n));
        r.assign(right.begin() + long(at), right.begin() + long(at + n));
        middle.resize(n);
        side.resize(n);
        for (size_t i = 0; i < n; ++i) { middle[i] = (l[i] + r[i]) >> 1; side[i] = l[i] - r[i]; }
        const Channel cl = smallest(l, bits), cr = smallest(r, bits), cm = smallest(middle, bits), cs = smallest(side, bits + 1);
        struct Way { int code; const Channel* a; const Channel* b; };
        Way best { 1, &cl, &cr };
        for (const Way& w : { Way { 8, &cl, &cs }, Way { 9, &cs, &cr }, Way { 10, &cm, &cs } })
            if (w.a->cost + w.b->cost < best.a->cost + best.b->cost) best = w;

        Bits out;
        out.put(0xfff8, 16);            // blocks of a fixed size
        out.put(n == BLOCK ? 12 : 7, 4);
        out.put(0, 4);                  // the rate is at the beginning of the file
        out.put(uint64_t(best.code), 4);
        out.put(bits == 16 ? 4 : 6, 3);
        out.put(0, 1);
        putUtf8(out, uint32_t(number));
        if (n != BLOCK) out.put(n - 1, 16);
        out.put(crc8(out.bytes.data(), out.bytes.size()), 8);
        write(out, *best.a);
        write(out, *best.b);
        out.align();
        out.put(crc16(out.bytes.data(), out.bytes.size()), 16);
        least = frames.empty() ? out.bytes.size() : std::min(least, out.bytes.size());
        most = std::max(most, out.bytes.size());
        frames.push_back(std::move(out.bytes));
    }
    Bits head;
    for (const char c : { 'f', 'L', 'a', 'C' }) head.put(uint8_t(c), 8);
    head.put(0x80, 8);                  // the only description of the stream
    head.put(34, 24);
    head.put(BLOCK, 16);
    head.put(BLOCK, 16);
    head.put(least, 24);
    head.put(most, 24);
    head.put(uint64_t(rate), 20);
    head.put(1, 3);                     // two channels
    head.put(uint64_t(bits - 1), 5);
    head.put(total, 36);
    for (int i = 0; i < 16; ++i) head.put(md5[i], 8);
    std::vector<uint8_t> file = std::move(head.bytes);
    for (const auto& f : frames) file.insert(file.end(), f.begin(), f.end());
    return file;
}

} // namespace halfstar::flac
