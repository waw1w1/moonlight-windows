#pragma once

#include "streaming/video/localupdate.h"
#include <algorithm>
#include <cassert>
#include <zlib.h>

namespace fixture {
using namespace LocalUpdate;

inline void word(Bytes& out, unsigned v)
{
    out.push_back(uint8_t(v >> 8));
    out.push_back(uint8_t(v));
}

inline void number(Bytes& out, uint32_t v)
{
    word(out, v >> 16);
    word(out, v);
}

inline void pixel(Bytes& out, uint32_t value)
{
    for (int i = 0; i < 4; ++i) out.push_back(uint8_t(value >> (8 * i)));
}

inline Bytes compressed(const Bytes& in)
{
    uLongf length = compressBound(in.size());
    Bytes result(length);
    assert(compress2(result.data(), &length, in.data(), in.size(), 1) == Z_OK);
    result.resize(length);
    return result;
}

inline void region(Bytes& out, unsigned x, unsigned y, unsigned w, unsigned h, uint8_t op)
{
    for (auto v : {x, y, w, h}) word(out, v);
    out.push_back(op);
}

constexpr Format Sdr{4, 3, 96, 54, false};
constexpr Format Hdr{4, 3, 96, 54, true};

inline Bytes packet(const Format& f, uint32_t seq, uint32_t frame, const Bytes& body,
                    unsigned count = 1, unsigned reference = 0, unsigned flags = 0,
                    unsigned index = 0, unsigned fragments = 1)
{
    Bytes out;
    for (auto v : {f.version, seq, frame}) number(out, v);
    for (auto v : {f.width, f.height, count, flags | (f.hdr ? 4u : 0u)}) word(out, v);
    const auto bytes = (f.version == 1 && count) || (flags & 1) ? compressed(body) : body;
    if (f.version != 1) {
        number(out, reference);
        word(out, body.empty() ? 0 : unsigned(body.size() - 1));
        word(out, unsigned(bytes.size()));
        word(out, index);
        word(out, fragments);
    }
    const auto stride = (bytes.size() + fragments - 1) / fragments;
    if (index == fragments) {
        Bytes parity(stride);
        for (size_t i = 0; i < bytes.size(); ++i) parity[i % stride] ^= bytes[i];
        out.insert(out.end(), parity.begin(), parity.end());
    } else {
        out.insert(out.end(), bytes.begin() + index * stride, bytes.begin() + std::min(bytes.size(), (index + 1) * stride));
    }
    return out;
}

inline Bytes solid(bool hdr = false)
{
    Bytes out;
    region(out, 1, 2, 33, 17, 1);
    if (hdr) pixel(out, 0xe37868ffu);
    else out.insert(out.end(), {0x11, 0x22, 0x33});
    return out;
}

inline Bytes pattern()
{
    Bytes out;
    region(out, 3, 4, 91, 49, 5);
    word(out, 2);
    word(out, 1);
    pixel(out, 0xff030201);
    pixel(out, 0xff1000ff);
    return out;
}
}
