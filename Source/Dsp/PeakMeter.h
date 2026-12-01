#pragma once
#define _USE_MATH_DEFINES
#include <cmath>
#include <vector>
#include <algorithm>
#include <limits>
#include <cstring>

namespace Dsp {

// True peak detector: ideal sinc reconstruction at x16 oversampling with 512-tap kernel.
class PeakMeter {
public:
    PeakMeter() : m_halfKernel(256), m_oversampleFactor(16) {}

    void reset() {
        m_samplePeak = 0.0;
        m_truePeak = 0.0;
    }

    double process(const float* const* buffer, int numSamples, int numChannels) {
        double peak = 0.0;
        int chCount = std::min(numChannels, 2);
        for (int ch = 0; ch < chCount; ch++) {
            const float* data = buffer[ch];
            for (int i = 0; i < numSamples; i++) {
                double s = std::abs(static_cast<double>(data[i]));
                if (s > peak) peak = s;
            }
        }
        m_samplePeak = std::max(m_samplePeak, peak);
        return peak;
    }

    double processTruePeak(const float* const* buffer, int numSamples, int numChannels, double /*sampleRate*/) {
        double tp = 0.0;
        int chCount = std::min(numChannels, 2);
        for (int ch = 0; ch < chCount; ch++) {
            double tpCh = oversample(buffer[ch], numSamples);
            if (tpCh > tp) tp = tpCh;
        }
        m_truePeak = std::max(m_truePeak, tp);
        return tp;
    }

    double getSamplePeak() const { return m_samplePeak; }
    double getTruePeak() const { return m_truePeak; }

private:
    inline double sincFunc(double x) {
        if (std::abs(x) < 1e-10) return 1.0;
        double piX = M_PI * x;
        return std::sin(piX) / piX;
    }

    double oversample(const float* buffer, int numSamples) {
        double peak = 0.0;
        int halfK = m_halfKernel;
        int oversamp = m_oversampleFactor;

        // Pad the signal with zeros at edges
        int padSize = halfK + 32;
        std::vector<double> padded(numSamples + 2 * padSize, 0.0);
        for (int i = 0; i < numSamples; i++) {
            padded[i + padSize] = static_cast<double>(buffer[i]);
        }

        // Oversample every pair of adjacent samples
        for (int i = 0; i < numSamples - 1; i++) {
            for (int frac = 1; frac < oversamp; frac++) {
                // t is the fractional position in sample coordinates
                double t = static_cast<double>(i) + static_cast<double>(frac) / static_cast<double>(oversamp);

                // sinc reconstruction: y(t) = Σ padded[n] * sinc(t - (n - padSize))
                int nMin = static_cast<int>(std::ceil(static_cast<double>(padSize) + t - halfK));
                int nMax = static_cast<int>(std::floor(static_cast<double>(padSize) + t + halfK));

                if (nMin < padSize) nMin = padSize;
                if (nMax >= static_cast<int>(padded.size())) nMax = static_cast<int>(padded.size()) - 1;

                double result = 0.0;
                for (int n = nMin; n <= nMax; n++) {
                    double diff = t - static_cast<double>(n - padSize);
                    result += padded[n] * sincFunc(diff);
                }

                double s = std::abs(result);
                if (s > peak) peak = s;
            }
        }

        // Check actual sample values
        for (int i = 0; i < numSamples; i++) {
            double s = std::abs(static_cast<double>(buffer[i]));
            if (s > peak) peak = s;
        }

        return peak;
    }

    double m_samplePeak = 0.0;
    double m_truePeak = 0.0;
    int m_halfKernel = 256;
    int m_oversampleFactor = 16;
};

} // namespace Dsp
