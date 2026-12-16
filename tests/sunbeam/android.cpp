// Provide the two clients with identical packets and uncompressed audio.
// Compare decoded region data independently of the display backend.
#include "packets.h"
#include "streaming/audio/imablock.h"

#include <fstream>
#include <iostream>

using namespace fixture;

static void trace(const Picture& picture)
{
    const auto& image = *picture->image;
    uint32_t hash = 0;
    for (const auto& region : image.regions) {
        for (auto word : {region.x, region.y, region.w, region.h}) hash = 31 * hash + word;
        for (unsigned y = region.y; y < region.y + region.h; ++y)
            for (unsigned x = region.x; x < region.x + region.w; ++x)
                hash = 31 * hash + region.at(x, y);
    }
    std::cout << picture->sequence << " " << image.regions.size() << " " << hash << "\n";
}

static void video(std::ostream& samples, Format f)
{
    Assembler assembler;
    Picture previous;
    auto deliver = [&](const Bytes& bytes) {
        samples.put(char(bytes.size() >> 8));
        samples.put(char(bytes.size()));
        samples.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        auto transfer = assembler.receive(f, bytes.data(), bytes.size(), 90, 100);
        if (transfer) {
            previous = transfer->decode(transfer->reference ? previous : Picture{});
            trace(previous);
        }
    };
    if (f.version == 1) {
        Bytes tile;
        word(tile, 32);
        word(tile, 16);
        for (unsigned j = 0; j < 256; ++j) pixel(tile, 0xff001100 + j);
        deliver(packet(f, 1, 90, tile));
        deliver(packet(f, 2, 90, {}, 0));
        return;
    }
    deliver(packet(f, 1, 90, solid(f.hdr)));
    Bytes bitmap;
    region(bitmap, 1, 0, 24, 16, 2);
    for (unsigned j = 0; j < 384; ++j) pixel(bitmap, (f.hdr ? 0xe6933520 : 0xff381920) + j * 123);
    // Out of order with one lost fragment and parity.
    for (auto part : {2, 3, 0}) deliver(packet(f, 2, 90, bitmap, 1, 0, 0, part, 3));
    Bytes moved;
    region(moved, 50, 1, 24, 16, 3);
    word(moved, 0);
    deliver(packet(f, 3, 90, moved, 1, 2));
    moved[8] = 4;
    for (unsigned j = 0; j < 384; ++j) pixel(moved, 0x00ff55ff);
    deliver(packet(f, 4, 90, moved, 1, 3, 1));
    if (f.version >= 3) {
        deliver(packet(f, 5, 90, pattern()));
        Bytes dst;
        region(dst, 8, 0, 80, 13, 6);
        word(dst, 0);
        deliver(packet(f, 6, 90, dst, 1, 5));
        dst[8] = 7;
        word(dst, 2);
        word(dst, 1);
        pixel(dst, 0x00ffff00);
        pixel(dst, 0x00112233);
        deliver(packet(f, 7, 90, dst, 1, 6));
        deliver(packet(f, 8, 90, solid(f.hdr), 1, 7, 2));
        deliver(packet(f, 9, 90, {}, 0, 8, 2));
    }
    deliver(packet(f, 10, 90, {}, 0));
}

static void audio(std::ostream& samples)
{
    ImaBlock encoder;
    ImaBlock::Samples pcm;
    for (unsigned block = 0; block < 256; ++block) {
        for (unsigned i = 0; i < pcm.size(); ++i) {
            pcm[i] = block ? int16_t((block * 1739 + i * 511) ^ (i * block * 12345))
                           : int16_t(i % 2 ? 32767 : -32768);
            samples.put(char(uint16_t(pcm[i]) >> 8));
            samples.put(char(pcm[i]));
        }
        auto encoded = encoder.encode(pcm, 0x01234567 + block);
        samples.write(reinterpret_cast<const char*>(encoded.data()), encoded.size());
    }
}

int main(int argc, char** argv)
{
    assert(argc == 3);
    std::ofstream updates(argv[1], std::ios::binary), mic(argv[2], std::ios::binary);
    for (auto format : {Format{1, 0, 96, 54, false}, Format{2, 0, 96, 54, false},
                        Format{3, 3, 96, 54, false}, Sdr, Hdr}) video(updates, format);
    audio(mic);
    assert(updates && mic);
}
