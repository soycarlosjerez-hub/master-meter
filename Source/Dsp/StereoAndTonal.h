#pragma once
#define _USE_MATH_DEFINES
#include <vector>
#include <complex>
#include <cmath>
#include <algorithm>
#include <numeric>
#include <limits>
#include <cstdint>

namespace Dsp {

struct TonalBalance {
    double bands[4] = {};       // energy in each band
    double bandDB[4] = {};      // dB relative to total energy
    bool inRange[4] = {};       // whether each band is within reference range
    double nominalRange[4] = {}; // reference range in dB (0 means no reference)
    bool hasReference[4] = {};  // whether a reference range is set

    void reset() {
        for (int i = 0; i < 4; i++) {
            bands[i] = 0.0;
            bandDB[i] = -std::numeric_limits<double>::infinity();
            inRange[i] = false;
        }
    }
};

struct StereoField {
    double correlation = 1.0;   // -1 to +1
    double width = 0.0;         // 0 to 1
    double midEnergy = 0.0;     // |M|^2
    double sideEnergy = 0.0;    // |S|^2
    double mid = 0.0;
    double side = 0.0;
    void reset() {
        correlation = 1.0;
        width = 0.0;
        midEnergy = 0.0;
        sideEnergy = 0.0;
        mid = 0.0;
        side = 0.0;
    }
};

// Radix-2 FFT (Cooley-Tukey)
class FFT {
public:
    void fft1024(const std::vector<std::complex<double>>& input,
                 std::vector<std::complex<double>>& output) {
        int n = 1024;
        output.assign(n, 0.0);

        // Bit-reversal permutation
        for (int i = 0; i < n; i++) {
            int rev = bitReverse(i, 10);
            output[rev] = input[i];
        }

        // FFT stages
        for (int size = 2; size <= n; size *= 2) {
            double angle = -2.0 * M_PI / size;
            double wnR = std::cos(angle);
            double wnI = std::sin(angle);

            for (int start = 0; start < n; start += size) {
                double wr = 1.0;
                double wi = 0.0;

                for (int j = 0; j < size / 2; j++) {
                    int evenIdx = start + j;
                    int oddIdx = start + j + size / 2;

                    double tR = wr * output[oddIdx].real() - wi * output[oddIdx].imag();
                    double tI = wr * output[oddIdx].imag() + wi * output[oddIdx].real();

                    std::complex<double> temp(output[evenIdx].real(), output[evenIdx].imag());
                    output[evenIdx] = temp + std::complex<double>(tR, tI);
                    output[oddIdx] = temp - std::complex<double>(tR, tI);

                    // Twiddle factor update
                    double newWr = wr * wnR - wi * wnI;
                    double newWi = wr * wnI + wi * wnR;
                    wr = newWr;
                    wi = newWi;
                }
            }
        }
    }

    void ifft1024(const std::vector<std::complex<double>>& input,
                  std::vector<std::complex<double>>& output) {
        // Conjugate, FFT, conjugate, divide by N
        std::vector<std::complex<double>> conjInput(input.size());
        for (size_t i = 0; i < input.size(); i++) {
            conjInput[i] = std::conj(input[i]);
        }

        fft1024(conjInput, output);

        for (size_t i = 0; i < output.size(); i++) {
            output[i] = std::conj(output[i]) / 1024.0;
        }
    }

private:
    int bitReverse(int x, int bits) {
        int result = 0;
        for (int i = 0; i < bits; i++) {
            result = (result << 1) | (x & 1);
            x >>= 1;
        }
        return result;
    }
};

class StereoAndTonalAnalyzer {
public:
    StereoAndTonalAnalyzer() : m_sampleRate(48000.0) {}

    void setSampleRate(double sr) {
        m_sampleRate = sr;
    }

    void reset() {
        m_stereo.reset();
        m_tonal.reset();
        m_fftWindow.assign(1024, 0.0);
        m_windowType = Window::Hanning;
    }

    // Main processing: stereo field + tonal balance in one pass
    void process(const float* const* buffer, int numSamples, int numChannels, double sampleRate) {
        setSampleRate(sampleRate);

        int channelCount = std::min(numChannels, 2);

        // Compute stereo field
        computeStereoField(buffer, numSamples, channelCount);

        // Compute tonal balance
        computeTonalBalance(buffer, numSamples, channelCount);
    }

    // For mono: buffer is treated as both L and R
    void processMono(const float* buffer, int numSamples, double sampleRate) {
        // Process as if stereo with L = R = buffer
        const float* stereoBuffers[2] = { buffer, buffer };
        process(stereoBuffers, numSamples, 1, sampleRate);
    }

    const TonalBalance& getTonalBalance() const { return m_tonal; }
    const StereoField& getStereoField() const { return m_stereo; }

    // Get spectrum magnitudes (1024 points, magnitude spectrum)
    std::vector<double> getSpectrum(const float* const* buffer, int numSamples, int numChannels) {
        int channelCount = std::min(numChannels, 2);

        // Mix to mono for spectrum
        std::vector<double> windowed(1024, 0.0);
        int blockSize = std::min(numSamples, 1024);

        for (int i = 0; i < blockSize; i++) {
            double val = 0.0;
            for (int ch = 0; ch < channelCount; ch++) {
                val += static_cast<double>(buffer[ch][i]);
            }
            val /= channelCount;
            windowed[i] = applyWindow(i, blockSize, val);
        }

        std::vector<std::complex<double>> input(1024, 0.0);
        for (int i = 0; i < blockSize; i++) {
            input[i] = windowed[i];
        }

        std::vector<std::complex<double>> spectrum;
        m_fft.fft1024(input, spectrum);

        // Magnitude
        std::vector<double> mag(512);
        for (int i = 0; i < 512; i++) {
            mag[i] = std::abs(spectrum[i]);
        }

        return mag;
    }

private:
    enum class Window { Hanning, Hamming, Blackman };

    double applyWindow(int i, int N, double value) {
        double windowVal = 1.0;
        switch (m_windowType) {
            case Window::Hanning:
                windowVal = 0.5 * (1.0 - std::cos(2.0 * M_PI * i / (N - 1)));
                break;
            case Window::Hamming:
                windowVal = 0.54 - 0.46 * std::cos(2.0 * M_PI * i / (N - 1));
                break;
            case Window::Blackman:
                windowVal = 0.42 - 0.5 * std::cos(2.0 * M_PI * i / (N - 1))
                          + 0.08 * std::cos(4.0 * M_PI * i / (N - 1));
                break;
        }
        return value * windowVal;
    }

    void computeStereoField(const float* const* buffer, int numSamples, int numChannels) {
        double sumLR = 0.0;  // Σ(L * R)
        double sumL2 = 0.0;  // Σ(L²)
        double sumR2 = 0.0;  // Σ(R²)
        double sumM2 = 0.0;  // Σ(M²) where M = (L+R)/2
        double sumS2 = 0.0;  // Σ(S²) where S = (L-R)/2

        for (int i = 0; i < numSamples; i++) {
            double l = static_cast<double>(buffer[0][i]);
            double r = (numChannels > 1) ? static_cast<double>(buffer[1][i]) : l;

            sumLR += l * r;
            sumL2 += l * l;
            sumR2 += r * r;

            double m = (l + r) * 0.5;
            double s = (l - r) * 0.5;
            sumM2 += m * m;
            sumS2 += s * s;
        }

        m_stereo.midEnergy = sumM2 / numSamples;
        m_stereo.sideEnergy = sumS2 / numSamples;
        m_stereo.mid = std::sqrt(std::max(sumM2 / numSamples, 0.0));
        m_stereo.side = std::sqrt(std::max(sumS2 / numSamples, 0.0));

        // Correlation: sum(L*R) / sqrt(sum(L²) * sum(R²))
        double denom = std::sqrt(sumL2 * sumR2);
        if (denom > 1e-20) {
            m_stereo.correlation = sumLR / denom;
        } else {
            m_stereo.correlation = 1.0;
        }
        m_stereo.correlation = std::max(-1.0, std::min(1.0, m_stereo.correlation));

        // Width: 2 * |S| / (|M| + |S|)
        double msSum = m_stereo.mid + m_stereo.side;
        if (msSum > 1e-20) {
            m_stereo.width = 2.0 * m_stereo.side / msSum;
        } else {
            m_stereo.width = 0.0;
        }
        m_stereo.width = std::max(0.0, std::min(1.0, m_stereo.width));
    }

    void computeTonalBalance(const float* const* buffer, int numSamples, int numChannels) {
        int channelCount = std::min(numChannels, 2);

        // Use one channel for tonal balance (L or mono)
        const float* data = buffer[0];

        // FFT
        std::vector<double> windowed(1024, 0.0);
        int blockSize = std::min(numSamples, 1024);

        for (int i = 0; i < blockSize; i++) {
            double val = static_cast<double>(data[i]);
            windowed[i] = applyWindow(i, blockSize, val);
        }

        std::vector<std::complex<double>> input(1024, 0.0);
        for (int i = 0; i < blockSize; i++) input[i] = windowed[i];

        std::vector<std::complex<double>> spectrum;
        m_fft.fft1024(input, spectrum);

        int sr = static_cast<int>(m_sampleRate);
        double binResolution = static_cast<double>(sr) / 1024.0;

        // Energy per band
        double bandEnergy[4] = {};
        double totalEnergy = 0.0;

        for (int bin = 1; bin < 512; bin++) { // skip DC
            double freq = bin * binResolution;
            double power = spectrum[bin].real() * spectrum[bin].real()
                         + spectrum[bin].imag() * spectrum[bin].imag();
            // Double for symmetrical spectrum
            power *= 2.0;

            totalEnergy += power;

            if (freq < 250.0) {
                bandEnergy[0] += power;
            } else if (freq < 2000.0) {
                bandEnergy[1] += power;
            } else if (freq < 6000.0) {
                bandEnergy[2] += power;
            } else {
                bandEnergy[3] += power;
            }
        }

        m_tonal.reset();
        m_tonal.bands[0] = bandEnergy[0];
        m_tonal.bands[1] = bandEnergy[1];
        m_tonal.bands[2] = bandEnergy[2];
        m_tonal.bands[3] = bandEnergy[3];

        // dB relative to total
        for (int i = 0; i < 4; i++) {
            if (totalEnergy > 1e-20) {
                double ratio = bandEnergy[i] / totalEnergy;
                if (ratio > 1e-20) {
                    m_tonal.bandDB[i] = 10.0 * std::log10(ratio);
                } else {
                    m_tonal.bandDB[i] = -std::numeric_limits<double>::infinity();
                }
            } else {
                m_tonal.bandDB[i] = -std::numeric_limits<double>::infinity();
            }
        }

        // Check if in reference range
        for (int i = 0; i < 4; i++) {
            if (m_tonal.hasReference[i] && m_tonal.nominalRange[i] > 0.0) {
                // Assuming reference is like -24 dB (band energy should be within ±range of total)
                double lower = -m_tonal.nominalRange[i] - 3.0; // -27 dB
                double upper = -m_tonal.nominalRange[i] + 3.0; // -21 dB
                m_tonal.inRange[i] = (m_tonal.bandDB[i] >= lower && m_tonal.bandDB[i] <= upper);
            } else {
                m_tonal.inRange[i] = true;
            }
        }
    }

    FFT m_fft;
    double m_sampleRate;
    Window m_windowType;
    std::vector<double> m_fftWindow;
    StereoField m_stereo;
    TonalBalance m_tonal;
};

} // namespace Dsp
