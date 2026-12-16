#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>

// Sunbeam 0x5518. Each 20 ms block is independently decodable after packet loss.
// Only the adaptive step index carries over, and is repeated in every header.
class ImaBlock
{
public:
    using Samples = std::array<int16_t, 320>;
    using Packet = std::array<uint8_t, 168>;

    Packet encode(const Samples& samples, uint32_t sequence)
    {
        static constexpr int adjustment[] = {-1, -1, -1, -1, 2, 4, 6, 8};
        static constexpr int steps[] = {
            7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,
            88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,
            598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,
            3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,
            12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767
        };
        int predictor = samples[0];
        // Network-order sequence, then little-endian PCM predictor, index and reserved zero.
        Packet result{uint8_t(sequence >> 24), uint8_t(sequence >> 16), uint8_t(sequence >> 8),
                      uint8_t(sequence), uint8_t(predictor), uint8_t(uint16_t(predictor) >> 8),
                      uint8_t(m_Index), 0};
        for (size_t i = 1; i < samples.size(); ++i) {
            const int difference = samples[i] - predictor;
            const int step = steps[m_Index];
            int remainder = std::abs(difference);
            int delta = step >> 3;
            int code = difference < 0 ? 8 : 0;
            for (int bit = 0; bit < 3; ++bit) {
                const int part = step >> bit;
                if (remainder >= part) {
                    code |= 4 >> bit;
                    remainder -= part;
                    delta += part;
                }
            }
            predictor = std::clamp(predictor + (difference < 0 ? -delta : delta), -32768, 32767);
            m_Index = std::clamp(m_Index + adjustment[code & 7], 0, 88);
            result[8 + (i - 1) / 2] |= uint8_t(code << ((i & 1) ? 0 : 4));
        }
        return result;
    }

private:
    int m_Index = 0;
};
