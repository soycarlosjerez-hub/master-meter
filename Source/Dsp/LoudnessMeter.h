#pragma once
#define _USE_MATH_DEFINES
#include <vector>
#include <cmath>
#include <algorithm>
#include <cstring>
#include <limits>
#include <numeric>
#include "Biquad.h"

namespace Dsp {

// ITU-R BS.1770-4 / EBU R128 loudness meter
class LoudnessMeter {
public:
    LoudnessMeter() : m_sampleRate(48000.0), m_subBlockSamples(4800) {
        m_kWeightingHP.setSampleRate(m_sampleRate);
        m_kWeightingHS.setSampleRate(m_sampleRate);
        m_kWeightingHP.setupHighPass(38.13547087602444, 0.5003270373238773, m_sampleRate);
        m_kWeightingHS.setupHighShelf(1681.974450955533, 3.999843853973347, 0.7071752369554196, m_sampleRate);
    }

    void setSampleRate(double sr) {
        m_sampleRate = sr;
        m_subBlockSamples = static_cast<int>(0.1 * sr);
        if (m_subBlockSamples < 16) m_subBlockSamples = 16;
        m_kWeightingHP.setSampleRate(sr);
        m_kWeightingHS.setSampleRate(sr);
        m_kWeightingHP.setupHighPass(38.13547087602444, 0.5003270373238773, sr);
        m_kWeightingHS.setupHighShelf(1681.974450955533, 3.999843853973347, 0.7071752369554196, sr);
    }

    void reset() {
        m_kWeightingHP.reset();
        m_kWeightingHS.reset();
        m_samplePeak = 0.0;
        m_shortTermBuffer.clear();
        m_gatedEnergySum = 0.0;
        m_gatedBlockCount = 0;
        m_totalSamples = 0;
        m_integratedReady = false;
        m_histogramData.clear();
        m_firstGatedLevel = std::numeric_limits<double>::infinity();
        m_passCount = 0;
        m_pass1Done = false;
        m_pass2Done = false;
    }

    void process(const float* const* buffer, int numSamples, int numChannels) {
        m_totalSamples += numSamples;
        int channelCount = std::min(numChannels, 2);

        // Ensure work buffers: one buffer per channel for K-weighting
        size_t needed = static_cast<size_t>(numSamples) * channelCount;
        if (m_workBuffer.size() < needed) {
            m_workBuffer.resize(needed);
        }

        // Split into 100 ms sub-blocks for loudness integration
        int offset = 0;
        while (offset < numSamples) {
            int remaining = numSamples - offset;
            int subSize = std::min(m_subBlockSamples, remaining);

            // K-weight each channel
            for (int ch = 0; ch < channelCount; ch++) {
                const float* in = buffer[ch] + offset;
                double* out = m_workBuffer.data() + ch * subSize;
                m_kWeightingHP.process(in, out, subSize);
                m_kWeightingHS.process(out, out, subSize);
            }

            // Compute channel powers and combined power
            double sumOfPowers = 0.0;
            for (int ch = 0; ch < channelCount; ch++) {
                const double* samples = m_workBuffer.data() + ch * subSize;
                double channelPower = 0.0;
                for (int i = 0; i < subSize; i++) {
                    double s = samples[i];
                    channelPower += s * s;
                }
                channelPower /= subSize;
                sumOfPowers += channelPower;
            }
            // Combined power = average of channel powers (BS.1770)
            double combinedPower = sumOfPowers / channelCount;

            // Peak detection (on original float samples)
            for (int ch = 0; ch < channelCount; ch++) {
                const float* in = buffer[ch] + offset;
                for (int i = 0; i < subSize; i++) {
                    double s = std::abs(static_cast<double>(in[i]));
                    if (s > m_samplePeak) m_samplePeak = s;
                }
            }

            m_shortTermBuffer.push_back(combinedPower);

            offset += subSize;
        }

        // Evaluate gating after adding sub-blocks
        evaluateGating();

        // Limit memory growth
        if (m_shortTermBuffer.size() > 3000) {
            m_shortTermBuffer.erase(m_shortTermBuffer.begin(), m_shortTermBuffer.begin() + 1000);
        }
    }

    static constexpr double K_STEREO = 3.01;

    double getMomentaryLUFS() const {
        if (m_shortTermBuffer.size() < 4) return -std::numeric_limits<double>::infinity();
        int n = std::min(4, static_cast<int>(m_shortTermBuffer.size()));
        int start = static_cast<int>(m_shortTermBuffer.size()) - n;
        double avg = 0.0;
        for (int i = start; i < static_cast<int>(m_shortTermBuffer.size()); i++) {
            avg += m_shortTermBuffer[i];
        }
        avg /= n;
        return K_STEREO + 10.0 * std::log10(std::max(avg, 1e-20));
    }

    double getShortTermLUFS() const {
        if (m_shortTermBuffer.size() < 30) return -std::numeric_limits<double>::infinity();
        int n = std::min(30, static_cast<int>(m_shortTermBuffer.size()));
        int start = static_cast<int>(m_shortTermBuffer.size()) - n;
        double avg = 0.0;
        for (int i = start; i < static_cast<int>(m_shortTermBuffer.size()); i++) {
            avg += m_shortTermBuffer[i];
        }
        avg /= n;
        return K_STEREO + 10.0 * std::log10(std::max(avg, 1e-20));
    }

    double getIntegratedLUFS() const {
        if (m_gatedBlockCount == 0) return -std::numeric_limits<double>::infinity();
        if (m_histogramData.size() > 0) {
            double weightedSum = 0.0;
            int totalCount = 0;
            for (const auto& entry : m_histogramData) {
                weightedSum += entry.power * static_cast<double>(entry.count);
                totalCount += entry.count;
            }
            if (totalCount > 0) {
                double avgPower = weightedSum / totalCount;
                return K_STEREO + 10.0 * std::log10(std::max(avgPower, 1e-20));
            }
        }
        if (m_gatedEnergySum > 0 && m_gatedBlockCount > 0) {
            double avgPower = m_gatedEnergySum / m_gatedBlockCount;
            return K_STEREO + 10.0 * std::log10(std::max(avgPower, 1e-20));
        }
        return -std::numeric_limits<double>::infinity();
    }

    bool isIntegratedReady() const { return m_integratedReady; }
    int getGatedBlockCount() const { return m_gatedBlockCount; }

    void resetIntegrated() {
        m_gatedEnergySum = 0.0;
        m_gatedBlockCount = 0;
        m_histogramData.clear();
        m_firstGatedLevel = std::numeric_limits<double>::infinity();
        m_passCount = 0;
        m_pass1Done = false;
        m_pass2Done = false;
    }

private:
    void evaluateGating() {
        if (m_shortTermBuffer.size() < 4) return;

        // Always check the last full 4-sub-block window (400 ms, 75% overlap)
        int idx = static_cast<int>(m_shortTermBuffer.size()) - 4;
        double blockPower = (m_shortTermBuffer[idx] + m_shortTermBuffer[idx+1] +
                             m_shortTermBuffer[idx+2] + m_shortTermBuffer[idx+3]) / 4.0;

        double blockLUFS = K_STEREO + 10.0 * std::log10(std::max(blockPower, 1e-20));

        // Absolute gate: reject if below -70 LUFS
        if (blockLUFS < -70.0) {
            // Still check if we need to start pass 2 (if pass 1 is done)
            if (m_pass1Done && !m_pass2Done) {
                doPass2(blockLUFS, blockPower);
            }
            return;
        }

        // Pass 1: compute initial loudness mean (need ≥ 0.4 s of audio)
        if (!m_pass1Done) {
            if (static_cast<int>(m_shortTermBuffer.size()) < 4) return; // need at least 4 sub-blocks

            double sum = 0.0;
            int cnt = 0;
            for (size_t i = 0; i < m_shortTermBuffer.size() && cnt < 40; i++) {
                sum += m_shortTermBuffer[i];
                cnt++;
            }
            if (cnt >= 4) {
                double avgPower = sum / cnt;
                double currentLUFS = K_STEREO + 10.0 * std::log10(std::max(avgPower, 1e-20));
                m_firstGatedLevel = currentLUFS;
                m_pass1Done = true;
                m_integratedReady = true;
            }
        }

        // Pass 2: relative gate — accumulate gated blocks and update histogram
        if (m_pass1Done && !m_pass2Done) {
            m_pass2Done = true;
        }
        if (m_pass2Done) {
            doPass2(blockLUFS, blockPower);
        }
    }

    void doPass2(double blockLUFS, double blockPower) {
        // Relative gate: keep blocks within ±10 LU of the current integrated level
        if (!std::isfinite(m_firstGatedLevel)) {
            m_firstGatedLevel = blockLUFS;
            m_gatedEnergySum += blockPower;
            m_gatedBlockCount++;
            return;
        }

        double relThresh = m_firstGatedLevel - 10.0;

        if (blockLUFS >= relThresh) {
            m_gatedEnergySum += blockPower;
            m_gatedBlockCount++;

            // Update histogram (0.1 LU resolution, bins -70..30 → 0..1000)
            int histIdx = static_cast<int>(std::round((blockLUFS + 70.0) * 10.0));
            histIdx = std::max(0, std::min(1000, histIdx));

            bool found = false;
            for (auto& entry : m_histogramData) {
                if (entry.index == histIdx) {
                    entry.count++;
                    entry.power = blockPower;
                    found = true;
                    break;
                }
            }
            if (!found) {
                m_histogramData.push_back({histIdx, blockPower, 1});
            }
        }
    }

    double m_sampleRate;
    int m_subBlockSamples;
    Biquad m_kWeightingHP;
    Biquad m_kWeightingHS;
    double m_samplePeak = 0.0;
    std::vector<double> m_shortTermBuffer;
    double m_gatedEnergySum = 0.0;
    int m_gatedBlockCount = 0;
    int m_totalSamples = 0;
    bool m_integratedReady = false;
    double m_firstGatedLevel = std::numeric_limits<double>::infinity();
    int m_passCount = 0;
    bool m_pass1Done = false;
    bool m_pass2Done = false;

    struct HistEntry { int index; double power; int count; };
    std::vector<HistEntry> m_histogramData;
    std::vector<double> m_workBuffer;
};

} // namespace Dsp
