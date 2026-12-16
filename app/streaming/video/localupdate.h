#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <vector>

namespace LocalUpdate {

inline bool newer(uint32_t a, uint32_t b) { return a != b && a - b < 0x80000000u; }

inline uint32_t u32(const uint8_t* p)
{
    return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}

struct Format {
    uint32_t version, patternVersion;
    unsigned width, height;
    bool hdr;
};

using Bytes = std::vector<uint8_t>;
using Pixels = std::vector<uint32_t>;

// Commands keep their wire order. References share immutable pixels, never a
// chain of snapshots. The low byte is R for SDR. HDR stays R10G10B10A2 PQ.
struct Region {
    unsigned x, y, w, h;
    unsigned sourceW = 0, sourceH = 0;
    uint32_t fill = 0;
    std::shared_ptr<const Pixels> pixels;

    bool pattern() const { return pixels && (sourceW < w || sourceH < h); }
    uint32_t at(unsigned screenX, unsigned screenY) const;
};

// Pack the sparse pixels into one upload per layer. Repeated patterns use
// several quads from the same texture instead of a window-sized bitmap.
struct Rect {
    unsigned x, y, w, h;
};

struct Blit {
    Rect source, destination;
};

struct Atlas {
    unsigned width = 0, height = 0;
    Pixels pixels;
    std::vector<Blit> blits;
    void build(const std::vector<Region>& regions);
};

struct Image {
    Atlas atlas;
    std::vector<Region> regions;
    bool cachePatterns = false, reusable = false;
};

struct Snapshot {
    uint32_t sequence, base;
    uint64_t firstUs;
    bool hdr;
    std::shared_ptr<const Image> background, image;

    // The reusable background stays in slot zero when a foreground arrives.
    const std::shared_ptr<const Image>& layer(unsigned i) const {
        return i == 0 && background ? background : image;
    }
    unsigned layers() const { return background ? 2 : 1; }
    bool visible() const { return background || !image->regions.empty(); }
    bool reusable() const { return background || image->reusable; }
};

using Picture = std::shared_ptr<const Snapshot>;

struct Invalid : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct Transfer {
    Format format;
    uint32_t sequence, base, reference;
    uint64_t firstUs;
    unsigned regions, flags, raw, packed, stride, count, missing;
    bool requested = false;
    std::array<Bytes, 17> parts; // 16 data fragments and optional XOR parity.

    Picture decode(const Picture& previous) const;

private:
    Bytes body() const;
};

struct Missing {
    uint32_t sequence, base, mask;
    uint64_t dueUs;
};

// The receive path only validates headers and copies bounded slices. Never
// discard a complete picture just because a newer, partial one has arrived.
class Assembler
{
public:
    std::unique_ptr<Transfer> receive(const Format& format, const uint8_t* data, size_t length,
                                      uint32_t displayed, uint64_t nowUs);
    std::optional<Missing> pending(uint32_t displayed, uint64_t nowUs);
    void clear();

private:
    std::array<std::unique_ptr<Transfer>, 4> m_Incomplete;
    uint32_t m_Newest = 0, m_LastRequest = 0;
};

}
