// Wire format shared with Moonbeam Android's LocalUpdatePacket, AdaptiveUpdate
// and AdaptiveImage. Byte-order conversion is independent of the renderer.
#include "localupdate.h"

#include <algorithm>
#include <cstring>
#include <zlib.h>

namespace LocalUpdate {
namespace {
constexpr unsigned Compressed = 1, Foreground = 2, Hdr = 4;
constexpr unsigned TileSide = 16, TileBytes = 4 + TileSide * TileSide * 4;

unsigned u16(const uint8_t* p)
{
    return unsigned(p[0]) << 8 | p[1];
}

class Reader
{
public:
    explicit Reader(const Bytes& bytes) : m_Data(bytes.data()), m_Left(bytes.size()) {}
    unsigned byte() { return *take(1); }
    unsigned word() { return u16(take(2)); }
    uint32_t pixel() {
        const auto p = take(4);
        return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
    }
    bool empty() const { return !m_Left; }

private:
    const uint8_t* take(size_t size) {
        if (size > m_Left) throw Invalid("truncated region");
        const auto result = m_Data;
        m_Data += size;
        m_Left -= size;
        return result;
    }

    const uint8_t* m_Data;
    size_t m_Left;
};

Bytes unpack(const Bytes& bytes, unsigned raw)
{
    // The validated header bounds the output even for a malicious zlib stream.
    Bytes decoded(raw + 1);
    z_stream z{};
    z.next_in = const_cast<Bytef*>(bytes.data());
    z.avail_in = static_cast<uInt>(bytes.size());
    z.next_out = decoded.data();
    z.avail_out = static_cast<uInt>(decoded.size());
    if (inflateInit(&z) != Z_OK) throw Invalid("inflate init");
    const int result = inflate(&z, Z_FINISH);
    inflateEnd(&z);
    if (result != Z_STREAM_END || z.total_out != raw || z.avail_in) throw Invalid("zlib length");
    decoded.resize(raw);
    return decoded;
}

void validate(const Transfer& t, unsigned rawMinusOne)
{
    if (!t.count || t.count > 16 || t.regions > 256 || t.packed > 12800 ||
        (t.flags & ~(Compressed | Foreground | Hdr)) || ((t.flags & Hdr) && t.format.version != 4))
        throw Invalid("fragment limits");
    if ((t.flags & Foreground) && (t.format.patternVersion != 3 || !t.reference))
        throw Invalid("foreground capability");
    if (t.reference && (!newer(t.sequence, t.reference) || t.sequence - t.reference > 8))
        throw Invalid("reference age");
    if (!t.regions) {
        if (t.packed || rawMinusOne || (t.flags & Compressed) || (!(t.flags & Foreground) && t.reference) || t.count != 1)
            throw Invalid("clear");
    } else if (t.stride > 800 || t.stride * (t.count - 1) >= t.packed || t.raw < t.regions * 11 ||
               (!(t.flags & Compressed) && t.packed != t.raw)) {
        throw Invalid("fragment layout");
    }
}

uint32_t addBytes(uint32_t original, uint32_t delta)
{
    // Each byte is a separate modulo-256 residual, even for packed HDR.
    constexpr uint32_t mask = 0x00ff00ffu;
    return (((original & mask) + (delta & mask)) & mask) |
           (((original & ~mask) + (delta & ~mask)) & ~mask);
}

void legacyTiles(Reader& reader, const Transfer& t, Image& image)
{
    for (unsigned i = 0; i < t.regions; ++i) {
        const auto x = reader.word(), y = reader.word();
        if (((x | y) & 15) || x >= t.format.width || y >= t.format.height) throw Invalid("tile position");
        if (i) {
            const auto& prev = image.regions.back();
            if (y < prev.y || (y == prev.y && x <= prev.x)) throw Invalid("tile order");
        }
        const unsigned w = std::min(TileSide, t.format.width - x), h = std::min(TileSide, t.format.height - y);
        auto pixels = std::make_shared<Pixels>(w * h);
        for (unsigned j = 0; j < TileSide * TileSide; ++j) {
            const uint32_t value = reader.pixel();
            if (!value) continue;
            if (value >> 24 != 255 || j % TileSide >= w || j / TileSide >= h) throw Invalid("tile pixel");
            (*pixels)[j / TileSide * w + j % TileSide] = value;
        }
        image.regions.push_back({x, y, w, h, w, h, 0, pixels});
    }
}

void adaptiveRegions(Reader& reader, const Transfer& t, const Picture& previous, Image& image)
{
    const auto& f = t.format;
    const unsigned maxOp = f.patternVersion >= 2 ? 7 : f.version >= 3 ? 5 : 4;
    unsigned budget = 16384, patterns = 0;
    bool referenced = (t.flags & Foreground) != 0;
    for (unsigned i = 0; i < t.regions; ++i) {
        const auto x = reader.word(), y = reader.word(), w = reader.word(), h = reader.word();
        const auto op = reader.byte();
        if (!w || !h || x + w > f.width || y + h > f.height || !op || op > maxOp)
            throw Invalid("region");
        for (const auto& r : image.regions) {
            if (x < r.x + r.w && r.x < x + w && y < r.y + r.h && r.y < y + h) throw Invalid("overlap");
        }

        if (op == 1) {
            uint32_t color;
            if (f.hdr) {
                color = reader.pixel();
                if (color >> 30 != 3) throw Invalid("HDR fill");
            } else {
                const auto red = reader.byte(), green = reader.byte(), blue = reader.byte();
                color = 0xff000000u | red | green << 8 | blue << 16;
            }
            image.regions.push_back({x, y, w, h, 0, 0, color, {}});
            continue;
        }

        const Region* old = nullptr;
        if (op == 3 || op == 4 || op == 6 || op == 7) {
            const auto index = reader.word();
            if (!previous || index >= previous->image->regions.size()) throw Invalid("region reference");
            old = &previous->image->regions[index];
            if (!old->pixels || (op >= 6 ? !old->pattern() : old->pattern() || old->w != w || old->h != h))
                throw Invalid("reference type");
            referenced = true;
        }

        unsigned sw = w, sh = h;
        if (op >= 5) {
            if (++patterns > 32) throw Invalid("pattern count");
            sw = op == 6 ? old->sourceW : reader.word();
            sh = op == 6 ? old->sourceH : reader.word();
            if (!sw || !sh || sw > w || sh > h || sw > 2048 || sh > 2048 || (sw == w && sh == h))
                throw Invalid("pattern size");
        } else image.reusable = true;

        if (uint64_t(sw) * sh > budget) throw Invalid("pixel budget");
        budget -= sw * sh;
        std::shared_ptr<const Pixels> pixels;
        if (op == 3 || op == 6) {
            pixels = old->pixels;
        } else {
            auto literal = std::make_shared<Pixels>(sw * sh);
            for (unsigned j = 0; j < sw * sh; ++j) {
                uint32_t value = reader.pixel();
                if (op == 4) value = addBytes((*old->pixels)[j], value);
                if (op == 7) value = addBytes(old->at(x + j % sw, y + j / sw), value);
                if (value && (f.hdr ? value >> 30 != 3 : value >> 24 != 255)) throw Invalid("alpha");
                (*literal)[j] = value;
            }
            pixels = std::move(literal);
        }
        image.regions.push_back({x, y, w, h, sw, sh, 0, std::move(pixels)});
    }
    image.cachePatterns = patterns && f.patternVersion >= 2;
    image.reusable |= image.cachePatterns;
    if (referenced != (t.reference != 0)) throw Invalid("unused reference");
}
}

uint32_t Region::at(unsigned screenX, unsigned screenY) const
{
    if (screenX - x >= w || screenY - y >= h) return 0;
    if (!pixels) return fill;
    return (*pixels)[((screenY - y) % sourceH) * sourceW + (screenX - x) % sourceW];
}

void Atlas::build(const std::vector<Region>& regions)
{
    if (regions.empty()) return;
    struct Item {
        const Region* region;
        Rect slot;
        unsigned offsetX, offsetY;
    };
    std::vector<Item> items;
    items.reserve(regions.size());
    uint64_t area = 0;
    const auto add = [&](const Region& region, unsigned x, unsigned y, unsigned w, unsigned h) {
        items.push_back({&region, {0, 0, w, h}, x, y});
        area += uint64_t(w) * h;
        width = std::max(width, w);
    };
    for (const auto& r : regions) {
        // Pack long bitmaps in pieces so a horizontal and a vertical strip
        // cannot force an almost empty screen-sized texture. Keep the original
        // regions intact for future references.
        if (r.pixels && !r.pattern()) {
            constexpr unsigned side = 256;
            for (unsigned y = 0; y < r.h; y += side)
                for (unsigned x = 0; x < r.w; x += side)
                    add(r, x, y, std::min(side, r.w - x), std::min(side, r.h - y));
            continue;
        }
        // Expand only whole periods, enough for at most 8x8 draws per
        // pattern. Solid fills always stretch from a single texel.
        const auto extent = [](unsigned size, unsigned period) {
            return period ? ((size + 8 * period - 1) / (8 * period)) * period : 1u;
        };
        const unsigned w = extent(r.w, r.sourceW), h = extent(r.h, r.sourceH);
        add(r, 0, 0, w, h);
    }
    // Tallest first keeps short regions from wasting the next row.
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.slot.h > b.slot.h; });
    while (uint64_t(width) * width < area && width < 8192) width *= 2;
    unsigned x = 0, y = 0;
    for (auto& item : items) {
        auto& slot = item.slot;
        if (x + slot.w > width) {
            x = 0;
            y = height;
        }
        slot.x = x;
        slot.y = y;
        x += slot.w;
        height = std::max(height, y + slot.h);
    }
    if (width > 16384 || height > 16384 || uint64_t(width) * height > 4 * 1024 * 1024)
        throw Invalid("texture budget");
    pixels.resize(width * height);
    for (const auto& item : items) {
        const auto& r = *item.region;
        const auto& slot = item.slot;
        if (!r.pixels) {
            pixels[slot.y * width + slot.x] = r.fill;
            blits.push_back({slot, {r.x, r.y, r.w, r.h}});
            continue;
        }
        if (!r.pattern()) {
            for (unsigned j = 0; j < slot.h; ++j) {
                const auto* source = r.pixels->data() + (item.offsetY + j) * r.sourceW + item.offsetX;
                std::copy_n(source, slot.w, pixels.data() + (slot.y + j) * width + slot.x);
            }
            blits.push_back({slot, {r.x + item.offsetX, r.y + item.offsetY, slot.w, slot.h}});
            continue;
        }
        for (unsigned j = 0; j < slot.h; ++j) {
            auto* row = pixels.data() + (slot.y + j) * width + slot.x;
            auto* source = r.pixels->data() + (j % r.sourceH) * r.sourceW;
            std::copy_n(source, r.sourceW, row);
            for (unsigned k = r.sourceW; k < slot.w; k *= 2)
                std::copy_n(row, std::min(k, slot.w - k), row + k);
        }
        for (unsigned j = 0; j < r.h; j += slot.h) {
            for (unsigned k = 0; k < r.w; k += slot.w) {
                const auto w = std::min(slot.w, r.w - k), h = std::min(slot.h, r.h - j);
                blits.push_back({{slot.x, slot.y, w, h}, {r.x + k, r.y + j, w, h}});
            }
        }
    }
}

Bytes Transfer::body() const
{
    if (!regions) return {};
    Bytes data(packed);
    for (unsigned i = 0; i < count; ++i) {
        if (!(missing & (1u << i))) std::copy(parts[i].begin(), parts[i].end(), data.begin() + i * stride);
    }
    if (missing) {
        unsigned absent = 0;
        while (!(missing & (1u << absent))) ++absent;
        for (unsigned j = 0; j < stride; ++j) {
            uint8_t value = parts[count][j];
            for (unsigned i = 0; i < count; ++i)
                if (j < parts[i].size()) value ^= parts[i][j];
            const auto offset = absent * stride + j;
            if (offset < packed) data[offset] = value;
            else if (value) throw Invalid("parity padding");
        }
    }
    if (flags & Compressed) return unpack(data, raw);
    return data;
}

Picture Transfer::decode(const Picture& previous) const
{
    if (reference && (!previous || previous->sequence != reference || previous->base != base ||
                      previous->hdr != format.hdr)) throw Invalid("uncommitted reference");
    auto result = std::make_shared<Snapshot>();
    result->sequence = sequence;
    result->base = base;
    result->firstUs = firstUs;
    result->hdr = format.hdr;
    if (flags & Foreground) {
        // Flatten the background. A new foreground must never retain the old one.
        result->background = previous->background ? previous->background : previous->image;
        if (!result->background->cachePatterns) throw Invalid("background without pattern");
    }
    auto image = std::make_shared<Image>();
    image->regions.reserve(regions);
    const auto data = body();
    Reader reader(data);
    if (format.version == 1) legacyTiles(reader, *this, *image);
    else adaptiveRegions(reader, *this, previous, *image);
    if (!reader.empty()) throw Invalid("trailing data");
    image->atlas.build(image->regions);
    result->image = std::move(image);
    return result;
}

void Assembler::clear()
{
    for (auto& slot : m_Incomplete) slot.reset();
    m_Newest = m_LastRequest = 0;
}

std::unique_ptr<Transfer> Assembler::receive(const Format& f, const uint8_t* data, size_t length,
                                             uint32_t displayed, uint64_t nowUs)
{
    const bool legacy = f.version == 1;
    const unsigned header = legacy ? 20 : 32;
    if (length < header || length > (legacy ? 1100u : 832u) || !f.version || f.version > 4 ||
        u32(data) != f.version || u16(data + 12) != f.width || u16(data + 14) != f.height)
        throw Invalid("canvas");
    const auto seq = u32(data + 4), base = u32(data + 8);
    const auto regions = u16(data + 16), flags = u16(data + 18);
    if (!seq || !base) throw Invalid("serial");
    if (f.version == 4 && bool(flags & Hdr) != f.hdr) return {}; // In flight during a colour change.
    if ((displayed && newer(displayed, base)) || (m_Newest && newer(m_Newest, seq))) return {};

    if (legacy) {
        if (flags || regions > 96 || (!regions && length != header)) throw Invalid("tile header");
        auto t = std::make_unique<Transfer>();
        t->format = f;
        t->sequence = seq;
        t->base = base;
        t->firstUs = nowUs;
        t->regions = regions;
        t->flags = Compressed;
        t->raw = regions * TileBytes;
        t->packed = unsigned(length - header);
        t->count = 1;
        t->parts[0].assign(data + header, data + length);
        m_Newest = seq;
        return t;
    }

    const auto reference = u32(data + 20);
    const auto rawMinusOne = u16(data + 24), packed = u16(data + 26);
    const auto index = u16(data + 28), count = u16(data + 30);
    if (seq == m_Newest && index == count) return {}; // Late parity is not an ACK retry.
    if (!count || count > 16 || index > count || (!regions && index)) throw Invalid("fragment index");
    const auto raw = regions ? rawMinusOne + 1 : 0;
    const auto stride = (packed + count - 1) / count;

    std::unique_ptr<Transfer> *found = nullptr, *freeSlot = nullptr, *oldest = nullptr;
    for (auto& slot : m_Incomplete) {
        if (slot && (nowUs - slot->firstUs > 100000 || (displayed && newer(displayed, slot->base)))) slot.reset();
        if (!slot) freeSlot = &slot;
        else if (slot->sequence == seq) found = &slot;
        else if (!oldest || newer((*oldest)->sequence, slot->sequence)) oldest = &slot;
    }
    if (!found) {
        if (!freeSlot && !newer(seq, (*oldest)->sequence)) return {};
        found = freeSlot ? freeSlot : oldest;
        auto next = std::make_unique<Transfer>();
        next->format = f;
        next->sequence = seq;
        next->base = base;
        next->firstUs = nowUs;
        next->reference = reference;
        next->regions = regions;
        next->flags = flags;
        next->raw = raw;
        next->packed = packed;
        next->stride = stride;
        next->count = count;
        next->missing = (1u << count) - 1;
        validate(*next, rawMinusOne);
        *found = std::move(next);
    }
    auto& t = **found;
    if (base != t.base || regions != t.regions || flags != t.flags || reference != t.reference ||
        raw != t.raw || packed != t.packed || count != t.count) throw Invalid("fragment mismatch");
    const unsigned size = index == count - 1 ? packed - index * stride : stride;
    if (length != header + size) throw Invalid("fragment length");
    auto& part = t.parts[index];
    if (!part.empty() && !std::equal(part.begin(), part.end(), data + header)) throw Invalid("conflicting fragment");
    part.assign(data + header, data + length);
    t.missing &= ~(1u << index);
    if (t.missing && (t.parts[count].empty() || (t.missing & (t.missing - 1)))) return {};
    m_Newest = seq;
    auto result = std::move(*found);
    for (auto& slot : m_Incomplete)
        if (slot && !newer(slot->sequence, seq)) slot.reset();
    return result;
}

std::optional<Missing> Assembler::pending(uint32_t displayed, uint64_t nowUs)
{
    Transfer* best = nullptr;
    for (const auto& t : m_Incomplete) {
        if (!t || t->count == 1 || t->requested || t->sequence == m_Newest ||
            (m_LastRequest && !newer(t->sequence, m_LastRequest)) ||
            (displayed && newer(displayed, t->base)) || nowUs - t->firstUs > 40000) continue;
        if (!best || newer(t->sequence, best->sequence)) best = t.get();
    }
    if (!best) return {};
    const auto due = best->firstUs + 6000;
    if (nowUs >= due) {
        best->requested = true;
        m_LastRequest = best->sequence;
    }
    return Missing{best->sequence, best->base, best->missing, due};
}

}
