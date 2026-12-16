#include "packets.h"
#include <cstdio>

using namespace fixture;

static Picture decode(Format f, const Bytes& data, const Picture& previous = {})
{
    Assembler assembler;
    auto transfer = assembler.receive(f, data.data(), data.size(), 0, 1);
    assert(transfer);
    return transfer->decode(previous);
}

static void invalid(Format f, const Bytes& data, const Picture& previous = {})
{
    try {
        decode(f, data, previous);
        assert(false);
    } catch (const Invalid&) {}
}

static void checkAtlas(const Image& image, const Format& f)
{
    const auto& atlas = image.atlas;
    Pixels screen(f.width * f.height);
    for (const auto& blit : atlas.blits) {
        auto s = blit.source, d = blit.destination;
        assert(s.x + s.w <= atlas.width && s.y + s.h <= atlas.height);
        assert(d.x + d.w <= f.width && d.y + d.h <= f.height);
        for (unsigned y = 0; y < d.h; ++y)
            for (unsigned x = 0; x < d.w; ++x)
                screen[(d.y + y) * f.width + d.x + x] =
                    atlas.pixels[(s.y + y * s.h / d.h) * atlas.width + s.x + x * s.w / d.w];
    }
    for (const auto& r : image.regions)
        for (unsigned y = r.y; y < r.y + r.h; ++y)
            for (unsigned x = r.x; x < r.x + r.w; ++x)
                assert(screen[y * f.width + x] == r.at(x, y));
}

static void legacy()
{
    const Format f{1, 0, 17, 17, false};
    Bytes body;
    word(body, 16);
    word(body, 16);
    pixel(body, 0xff998811);
    body.resize(1028);
    auto bytes = packet(f, 1, 51, body);
    auto image = decode(f, bytes);
    assert(image->image->regions.front().at(16, 16) == 0xff998811);
    checkAtlas(*image->image, f);
    bytes.push_back(0);
    invalid(f, bytes);
    body[11] = 255;
    invalid(f, packet(f, 2, 51, body)); // Non-transparent padding outside canvas.
    body.resize(1027);
    invalid(f, packet(f, 2, 51, body));
    assert(!decode(f, packet(f, 2, 51, {}, 0))->visible());
}

static void fragments()
{
    const Format f{2, 0, 96, 54, false};
    Bytes body;
    region(body, 0, 0, 18, 20, 2);
    for (unsigned i = 0; i < 360; ++i) pixel(body, 0xff007f00 + i);
    Assembler a;
    auto add = [&](unsigned index, uint64_t time) {
        auto data = packet(f, 11, 12, body, 1, 0, 0, index, 4);
        return a.receive(f, data.data(), data.size(), 12, time);
    };
    assert(!add(2, 100) && !add(0, 500) && !add(2, 600));
    assert(a.pending(12, 6000)->dueUs == 6100);
    auto missing = a.pending(12, 6100);
    assert(missing && missing->mask == 10 && !a.pending(12, 6200));
    assert(!add(4, 7000));
    auto t = add(1, 8000); // Last, short fragment recovered by XOR.
    assert(t && t->missing == 8);
    auto first = t->decode({});
    assert(first->firstUs == 100 && first->image->regions[0].at(17, 19) == 0xff007f00 + 359);
    assert(!add(4, 9000)); // Late parity never causes a duplicate.
    a.clear();
    assert(!add(3, 1) && !a.pending(12, 40002));
    assert(!add(2, 100002) && a.pending(12, 106002)->mask == 11);
    assert(!a.pending(13, 106003));
    Bytes refs;
    region(refs, 40, 0, 18, 20, 3);
    word(refs, 0);
    auto moved = decode(f, packet(f, 12, 12, refs, 1, 11), first);
    assert(moved->image->regions[0].pixels == first->image->regions[0].pixels);
    refs[8] = 4;
    pixel(refs, 0x00ff01ff);
    refs.resize(11 + 360 * 4);
    auto diff = decode(f, packet(f, 13, 12, refs, 1, 12, 1), moved);
    assert(diff->image->regions[0].at(40, 0) == 0xffff80ff);
    checkAtlas(*diff->image, f);
    invalid(f, packet(f, 14, 12, refs, 1, 13, 1)); // Missing reference.
    invalid(f, packet(f, 23, 12, refs, 1, 13, 1), diff); // Too old.
    invalid(f, packet(f, 14, 13, refs, 1, 13, 1), diff); // Different base.
    invalid(f, packet(f, 15, 12, pattern()));
}

static void patterns()
{
    const Format f{3, 3, 96, 54, false};
    auto first = decode(f, packet(f, UINT32_MAX, 2, pattern()));
    checkAtlas(*first->image, f);
    assert(first->image->cachePatterns && first->image->atlas.blits.size() <= 64);
    Bytes body;
    region(body, 0, 0, 5, 2, 6);
    word(body, 0);
    region(body, 91, 4, 5, 2, 7);
    word(body, 0);
    word(body, 4);
    word(body, 1);
    for (auto value : {0u, 1u, 0u, 0xff998888u}) pixel(body, value);
    // Repeat at a new origin and delta from a cropped desktop position.
    const auto secondPacket = packet(f, 1, 2, body, 2, UINT32_MAX);
    auto next = decode(f, secondPacket, first);
    assert(next->image->regions[0].at(4, 1) == 0xff030201);
    assert(next->image->regions[1].at(92, 4) == 0xff100000);
    assert(next->image->regions[1].at(94, 4) == 0xff998888);
    checkAtlas(*next->image, f);
    auto front = decode(f, packet(f, 2, 2, solid(), 1, 1, 2), next);
    auto clear = decode(f, packet(f, 3, 2, {}, 0, 2, 2), front);
    assert(clear->background == next->image && clear->visible() && clear->image->regions.empty());
    assert(!decode(f, packet(f, 4, 2, {}, 0))->visible());
    auto old = f;
    old.patternVersion = 1;
    invalid(old, secondPacket, first);
    old.patternVersion = 2;
    invalid(old, packet(old, 2, 2, solid(), 1, 1, 2), next);
}

static void colors()
{
    const auto pq = packet(Hdr, 1, 15, solid(true));
    assert(decode(Hdr, pq)->image->regions[0].fill == 0xe37868ff);
    const auto rgb = packet(Sdr, 2, 15, solid());
    assert(decode(Sdr, rgb)->image->regions[0].fill == 0xff332211);
    Assembler a;
    assert(!a.receive(Hdr, rgb.data(), rgb.size(), 15, 0));
    assert(a.receive(Hdr, pq.data(), pq.size(), 15, 1));
    assert(!a.receive(Hdr, pq.data(), pq.size(), 16, 2));
    assert(!decode(Hdr, packet(Hdr, 2, 15, {}, 0))->visible());
    auto invalidAlpha = solid(true);
    invalidAlpha.back() = 0x3f;
    invalid(Hdr, packet(Hdr, 1, 15, invalidAlpha));
    auto overlap = solid();
    auto repeated = solid();
    overlap.insert(overlap.end(), repeated.begin(), repeated.end());
    invalid(Sdr, packet(Sdr, 5, 15, overlap, 2));
    invalid(Sdr, packet(Sdr, 0, 15, solid()));
    invalid(Sdr, packet(Sdr, 5, 15, solid(), 1, 0, 8));
    invalid(Sdr, packet(Sdr, 5, 15, {}, 0, 0, 0, 0, 17));
    for (size_t i = 0; i < pq.size(); ++i) invalid(Hdr, Bytes(pq.begin(), pq.begin() + i));
}

static void thinBitmaps()
{
    const Format f{4, 3, 3840, 2160, false};
    Bytes body;
    region(body, 0, 0, 3840, 1, 2);
    for (unsigned i = 0; i < 3840; ++i) pixel(body, 0xff000000 | (i % 17));
    region(body, 128, 1, 1, 2048, 2);
    for (unsigned i = 0; i < 2048; ++i) pixel(body, 0xff000000 | (i % 23));
    auto picture = decode(f, packet(f, 1, 90, body, 2, 0, 1));
    checkAtlas(*picture->image, f);
}

int main()
{
    thinBitmaps();
    legacy();
    fragments();
    patterns();
    colors();
    std::puts("Local updates OK: v1-v4, seven commands, fragments, references, SDR and PQ");
}
