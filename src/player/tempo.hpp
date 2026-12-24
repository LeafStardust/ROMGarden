#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// Stereo waveform similarity overlap-add. Advance the input clock by the
// requested speed, but play each short slice at the original sample rate.
class Tempo {
    using Samples = std::vector<int16_t>;
    Samples input, tail, output;
    bool priming{};
    size_t hop{}, radius{}, next{};

    size_t match() const {
        size_t best = next;
        double score = -INFINITY;
        // Search both channels together so their relative phase is preserved.
        // Subsample the comparison, never the rendered audio.
        for (size_t pos = next - radius; pos <= next + radius; ++pos) {
            const auto* candidate = input.data() + 2 * pos;
            double dot = 0, energy = 1;
            for (size_t i = 0; i < tail.size(); i += 8) {
                for (size_t c = i; c < i + 2; ++c) {
                    double x = candidate[c];
                    dot += x * tail[c];
                    energy += x * x;
                }
            }
            double similarity = dot / std::sqrt(energy);
            if (similarity > score || (similarity == score && pos == next)) {
                score = similarity;
                best = pos;
            }
        }
        return best;
    }

public:
    void configure(int sampleRate) {
        hop = 2 * std::max(1, sampleRate / 100); // 20 ms, even for half steps
        radius = hop / 3;
        reset();
    }

    void reset() {
        next = 0;
        input.clear();
        tail.clear();
        output.clear();
        priming = true;
    }

    const Samples& push(const int16_t* data, size_t frames, int speedSteps) {
        if (!priming) output.clear();
        input.insert(input.end(), data, data + frames * 2);
        while (input.size() / 2 >= next + radius + 2 * hop) {
            const size_t start = tail.empty() ? 0 : match();
            const auto* slice = input.data() + 2 * start;
            if (tail.empty()) output.insert(output.end(), slice, slice + 2 * hop);
            else {
                for (size_t i = 0; i < hop; ++i) {
                    // Zero slope at both ends avoids an abrupt change in the mix.
                    const double t = double(i) / (hop - 1);
                    const double weight = t * t * (3 - 2 * t);
                    for (size_t c = 2 * i; c < 2 * i + 2; ++c)
                        output.push_back(static_cast<int16_t>(tail[c] + weight * (slice[c] - tail[c])));
                }
            }
            tail.assign(slice + 2 * hop, slice + 4 * hop);
            // Keep alignment adjustments local so they cannot change tempo.
            next += hop * speedSteps / 2;
        }
        if (next > radius) {
            const size_t drop = std::min(input.size() / 2, next - radius);
            input.erase(input.begin(), input.begin() + 2 * drop);
            next -= drop;
        }
        // Deliver three 20 ms slices together on entry. This leaves two slices
        // in reserve while the next one is produced in uneven emulator frames.
        if (priming && output.size() < 6 * hop) {
            static const Samples empty;
            return empty;
        }
        priming = false;
        return output;
    }
};
