#include "QrCode.h"
#include <QPainter>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <vector>

// Written after ISO/IEC 18004. Versions 1 to 10 at level M are more than enough for an address with a code.

namespace amvon {

namespace {
struct Version { int check; /*!< correction bytes per block */ int blocks, bytes; /*!< blocks and data bytes in each */ int more; /*!< blocks with one byte more */ };
constexpr std::array<Version, 10> versions{{{10, 1, 16, 0}, {16, 1, 28, 0}, {26, 1, 44, 0}, {18, 2, 32, 0}, {24, 2, 43, 0}, {16, 4, 27, 0}, {18, 4, 31, 0}, {22, 2, 38, 2}, {22, 3, 36, 2}, {26, 4, 43, 1}}};
int room(int v) { const auto &x = versions[size_t(v - 1)]; return x.blocks * x.bytes + x.more * (x.bytes + 1); }

using Bytes = std::vector<std::uint8_t>;
std::uint8_t times(int a, int b)
{
    int r = 0;
    for (int i = 7; i >= 0; --i) { r = (r << 1) ^ ((r >> 7) * 0x11D); if (b >> i & 1) r ^= a; }
    return std::uint8_t(r);
}
/// The bytes that let a reader repair a block.
Bytes correction(const Bytes &data, int count)
{
    Bytes divisor(size_t(count), 0);
    divisor.back() = 1;
    int root = 1;
    for (int i = 0; i < count; ++i) {
        for (int j = 0; j < count; ++j) divisor[size_t(j)] = std::uint8_t(times(divisor[size_t(j)], root) ^ (j + 1 < count ? divisor[size_t(j + 1)] : 0));
        root = times(root, 2);
    }
    Bytes rest(size_t(count), 0);
    for (const auto b : data) {
        const int f = b ^ rest.front();
        rest.erase(rest.begin());
        rest.push_back(0);
        for (int j = 0; j < count; ++j) rest[size_t(j)] ^= times(divisor[size_t(j)], f);
    }
    return rest;
}

struct Drawing {
    int version, size;
    std::vector<char> dark, fixed;
    explicit Drawing(int v) : version(v), size(17 + 4 * v), dark(size_t(size * size), 0), fixed(size_t(size * size), 0) {}
    size_t place(int x, int y) const { return size_t(y * size + x); }
    void set(int x, int y, bool on) { dark[place(x, y)] = on; fixed[place(x, y)] = 1; }
    void finder(int cx, int cy)
    {
        for (int y = -4; y <= 4; ++y) for (int x = -4; x <= 4; ++x) {
            const int d = std::max(std::abs(x), std::abs(y)), px = cx + x, py = cy + y;
            if (px >= 0 && py >= 0 && px < size && py < size) set(px, py, d != 2 && d != 4);
        }
    }
    QList<int> centres() const
    {
        if (version == 1) return {};
        const int n = version / 7 + 2, step = (version * 4 + n * 2 + 1) / (n * 2 - 2) * 2;
        QList<int> l{6};
        for (int i = n - 2; i >= 0; --i) l.append(size - 7 - i * step);
        return l;
    }
    void format(int mask)
    {
        int rest = mask; // level M is 00
        for (int i = 0; i < 10; ++i) rest = (rest << 1) ^ ((rest >> 9) * 0x537);
        const int bits = (mask << 10 | rest) ^ 0x5412;
        const auto bit = [&](int i) { return bits >> i & 1; };
        for (int i = 0; i < 6; ++i) set(8, i, bit(i));
        set(8, 7, bit(6)); set(8, 8, bit(7)); set(7, 8, bit(8));
        for (int i = 9; i < 15; ++i) set(14 - i, 8, bit(i));
        for (int i = 0; i < 8; ++i) set(size - 1 - i, 8, bit(i));
        for (int i = 8; i < 15; ++i) set(8, size - 15 + i, bit(i));
        set(8, size - 8, true);
    }
    void frame()
    {
        for (int i = 0; i < size; ++i) { set(6, i, i % 2 == 0); set(i, 6, i % 2 == 0); }
        finder(3, 3); finder(size - 4, 3); finder(3, size - 4);
        const auto c = centres();
        for (int i = 0; i < c.size(); ++i) for (int j = 0; j < c.size(); ++j) {
            if ((i == 0 && j == 0) || (i == 0 && j == c.size() - 1) || (i == c.size() - 1 && j == 0)) continue;
            for (int y = -2; y <= 2; ++y) for (int x = -2; x <= 2; ++x) set(c[i] + x, c[j] + y, std::max(std::abs(x), std::abs(y)) != 1);
        }
        format(0);
        if (version < 7) return;
        int rest = version;
        for (int i = 0; i < 12; ++i) rest = (rest << 1) ^ ((rest >> 11) * 0x1F25);
        const int bits = version << 12 | rest;
        for (int i = 0; i < 18; ++i) { const bool on = bits >> i & 1; const int a = size - 11 + i % 3, b = i / 3; set(a, b, on); set(b, a, on); }
    }
    void fill(const Bytes &data)
    {
        size_t i = 0;
        for (int right = size - 1; right >= 1; right -= 2) {
            if (right == 6) right = 5;
            for (int k = 0; k < size; ++k) for (int j = 0; j < 2; ++j) {
                const int x = right - j, y = ((right + 1) & 2) == 0 ? size - 1 - k : k;
                if (fixed[place(x, y)] || i >= data.size() * 8) continue;
                dark[place(x, y)] = data[i >> 3] >> (7 - (i & 7)) & 1;
                ++i;
            }
        }
    }
    void turn(int mask)
    {
        for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x) {
            bool flip = false;
            switch (mask) {
            case 0: flip = (x + y) % 2 == 0; break;
            case 1: flip = y % 2 == 0; break;
            case 2: flip = x % 3 == 0; break;
            case 3: flip = (x + y) % 3 == 0; break;
            case 4: flip = (x / 3 + y / 2) % 2 == 0; break;
            case 5: flip = x * y % 2 + x * y % 3 == 0; break;
            case 6: flip = (x * y % 2 + x * y % 3) % 2 == 0; break;
            default: flip = ((x + y) % 2 + x * y % 3) % 2 == 0; break;
            }
            if (flip && !fixed[place(x, y)]) dark[place(x, y)] ^= 1;
        }
    }
    /// How hard it is to read: long runs, blocks, false corners, too much of one colour.
    int badness() const
    {
        int bad = 0, count = 0;
        const auto line = [&](auto at) {
            int run = 0, history = 0;
            bool last = false;
            for (int i = 0; i < size; ++i) {
                const bool d = at(i);
                run = i && d == last ? run + 1 : 1;
                last = d;
                if (run == 5) bad += 3; else if (run > 5) ++bad;
                history = (history << 1 | int(d)) & 0x7FF;
                if (i >= 10 && (history == 0x05D || history == 0x5D0)) bad += 40;
            }
        };
        for (int i = 0; i < size; ++i) { line([&](int k) { return dark[place(k, i)] != 0; }); line([&](int k) { return dark[place(i, k)] != 0; }); }
        for (int y = 0; y + 1 < size; ++y) for (int x = 0; x + 1 < size; ++x) { const auto d = dark[place(x, y)]; if (d == dark[place(x + 1, y)] && d == dark[place(x, y + 1)] && d == dark[place(x + 1, y + 1)]) bad += 3; }
        for (const auto d : dark) count += d;
        return bad + std::abs(count * 20 - size * size * 10) / (size * size) * 10;
    }
};
}

QrSquare QrSquare::of(const QByteArray &text)
{
    int v = 1;
    const auto head = [](int version) { return 4 + (version < 10 ? 8 : 16); };
    while (v <= 10 && head(v) + 8 * text.size() > 8 * room(v)) ++v;
    if (v > 10 || text.isEmpty()) return {};
    // Kind and length, the bytes, an end, and padding.
    std::vector<bool> bits;
    const auto put = [&](int value, int n) { for (int i = n - 1; i >= 0; --i) bits.push_back(value >> i & 1); };
    put(4, 4);
    put(int(text.size()), head(v) - 4);
    for (const char c : text) put(std::uint8_t(c), 8);
    const size_t all = size_t(8 * room(v));
    put(0, int(std::min<size_t>(4, all - bits.size())));
    while (bits.size() % 8) bits.push_back(false);
    for (int pad = 0xEC; bits.size() < all; pad ^= 0xEC ^ 0x11) put(pad, 8);
    // Blocks, each with its correction, taken in turns.
    const auto &x = versions[size_t(v - 1)];
    std::vector<Bytes> blocks, checks;
    size_t at = 0;
    for (int b = 0; b < x.blocks + x.more; ++b) {
        Bytes one(size_t(x.bytes + (b >= x.blocks)), 0);
        for (auto &byte : one) for (int i = 0; i < 8; ++i) byte = std::uint8_t(byte << 1 | int(bits[at++]));
        checks.push_back(correction(one, x.check));
        blocks.push_back(std::move(one));
    }
    Bytes out;
    for (size_t i = 0; i <= size_t(x.bytes); ++i) for (const auto &b : blocks) if (i < b.size()) out.push_back(b[i]);
    for (size_t i = 0; i < size_t(x.check); ++i) for (const auto &b : checks) out.push_back(b[i]);

    Drawing d(v);
    d.frame();
    d.fill(out);
    int best = 0, least = -1;
    for (int m = 0; m < 8; ++m) { d.turn(m); d.format(m); if (const int b = d.badness(); least < 0 || b < least) { least = b; best = m; } d.turn(m); }
    d.turn(best);
    d.format(best);
    QrSquare r;
    r.size = d.size;
    r.dark.resize(d.size * d.size);
    for (int i = 0; i < d.size * d.size; ++i) r.dark.setBit(i, d.dark[size_t(i)]);
    return r;
}

void QrCode::paint(QPainter *p)
{
    if (!square.size) return;
    // Whole pixels, so that the edges stay sharp.
    const qreal unit = p->transform().m11();
    const int side = std::max(1, int(std::min(width(), height()) * unit / square.size));
    const qreal cell = side / unit, x0 = std::floor((width() * unit - side * square.size) / 2) / unit, y0 = std::floor((height() * unit - side * square.size) / 2) / unit;
    p->setRenderHint(QPainter::Antialiasing, false);
    for (int y = 0; y < square.size; ++y) for (int x = 0; x < square.size; ++x) if (square.at(x, y)) p->fillRect(QRectF(x0 + x * cell, y0 + y * cell, cell, cell), Qt::black);
}

} // namespace amvon
