#pragma once
#define _USE_MATH_DEFINES
#include <cmath>
#include <cstring>

namespace Dsp {

class Biquad {
public:
    Biquad() : m_sampleRate(44100.0), m_initialized(false) {}

    void reset() {
        m_d1 = 0.0;
        m_d2 = 0.0;
        m_initialized = false;
    }

    void setSampleRate(double sr) {
        m_sampleRate = sr;
        m_initialized = false;
    }

    void setupHighPass(double f0, double Q, double sampleRate) {
        m_sampleRate = sampleRate;
        m_type = Type::HighPass;
        m_f0 = f0;
        m_Q = Q;
        m_gain = 1.0;
        m_initialized = false;
    }

    void setupHighShelf(double f0, double gaindB, double Q, double sampleRate) {
        m_sampleRate = sampleRate;
        m_type = Type::HighShelf;
        m_f0 = f0;
        m_Q = Q;
        // A = sqrt(10^(gain_dB / 20)) = 10^(gain_dB / 40)  [amplitude gain, per Zolzer/ESS]
        m_gain = std::pow(10.0, gaindB / 40.0);
        m_initialized = false;
    }

    template<typename T>
    void process(const T* in, T* out, int numSamples) {
        if (!m_initialized) computeCoeffs();

        double d1 = m_d1;
        double d2 = m_d2;

        for (int i = 0; i < numSamples; i++) {
            double x = static_cast<double>(in[i]);
            double y = m_b0 * x + d1;
            d1 = m_b1 * x - m_a1 * y + m_d2;
            m_d2 = m_b2 * x - m_a2 * y;
            out[i] = static_cast<T>(y);
        }

        m_d1 = d1;
        m_d2 = m_d2;
    }

    void process(const float* in, double* out, int numSamples) {
        if (!m_initialized) computeCoeffs();

        double d1 = m_d1;
        double d2 = m_d2;

        for (int i = 0; i < numSamples; i++) {
            double x = static_cast<double>(in[i]);
            double y = m_b0 * x + d1;
            d1 = m_b1 * x - m_a1 * y + m_d2;
            m_d2 = m_b2 * x - m_a2 * y;
            out[i] = y;
        }

        m_d1 = d1;
        m_d2 = m_d2;
    }

    template<typename T>
    void processBlock(const T** inputs, T** outputs, int numChannels, int numSamples) {
        if (!m_initialized) computeCoeffs();

        for (int ch = 0; ch < numChannels; ch++) {
            process(inputs[ch], outputs[ch], numSamples);
        }
    }

private:
    enum class Type { HighPass, HighShelf };

    void computeCoeffs() {
        double w0 = 2.0 * M_PI * m_f0 / m_sampleRate;
        double sinW0 = std::sin(w0);
        double cosW0 = std::cos(w0);

        switch (m_type) {
            case Type::HighPass: {
                // Paul Kellett HP (2nd order Butterworth)
                // w0 = 2π·f0 / sr
                // sinW0 = sin(w0), cosW0 = cos(w0)
                // alpha = sinW0 / (2·Q)
                //
                // b0 = (1 + cosW0) / 2
                // b1 = -(1 + cosW0)
                // b2 = (1 + cosW0) / 2
                // a0 = 1 + alpha
                // a1 = -2·cosW0
                // a2 = 1 - alpha
                //
                // Normalized: m_bi = bi/a0, m_ai = ai/a0

                double alpha = sinW0 / (2.0 * m_Q);

                double b0 = (1.0 + cosW0) / 2.0;
                double b1 = -(1.0 + cosW0);
                double b2 = (1.0 + cosW0) / 2.0;
                double a0 = 1.0 + alpha;
                double a1 = -2.0 * cosW0;
                double a2 = 1.0 - alpha;

                double h = 1.0 / a0;
                m_b0 = b0 * h;
                m_b1 = b1 * h;
                m_b2 = b2 * h;
                m_a1 = a1 * h;
                m_a2 = a2 * h;
                break;
            }
            case Type::HighShelf: {
                // Zolzer DDSM2 / Audio EQ Cookbook High Shelf
                // w0 = 2π·f0 / sr
                // A = sqrt(10^(gain_dB / 20))  [this IS the amplitude gain]
                // beta = sin(w0) * sinh(ln(2)/2 · Q · w0 / sin(w0))
                //
                // b0 = A * ((A+1) - (A-1)*cos(w0) + beta)
                // b1 = -A * ((A-1) - (A+1)*cos(w0))
                // b2 = A * ((A+1) - (A-1)*cos(w0) - beta)
                // a0 = (A+1) + (A-1)*cos(w0) + beta
                // a1 = (A-1) + (A+1)*cos(w0)
                // a2 = (A+1) + (A-1)*cos(w0) - beta
                //
                // Normalized: m_bi = bi/a0, m_ai = ai/a0

                double A = m_gain;
                double beta = sinW0 * std::sinh(std::log(2.0) / 2.0 * m_Q * w0 / sinW0);

                double cosTerm = A * (A - 1.0) * cosW0;
                double cosTerm2 = A * (A + 1.0) * cosW0;
                double cosTerm3 = (A - 1.0) * cosW0;
                double cosTerm4 = (A + 1.0) * cosW0;

                double b0 = A * ((A + 1.0) - cosTerm3 + beta);
                double b1 = -A * ((A - 1.0) - cosTerm4);
                double b2 = A * ((A + 1.0) - cosTerm3 - beta);
                double a0 = (A + 1.0) + cosTerm3 + beta;
                double a1 = (A - 1.0) + cosTerm4;
                double a2 = (A + 1.0) + cosTerm3 - beta;

                double h = 1.0 / a0;
                m_b0 = b0 * h;
                m_b1 = b1 * h;
                m_b2 = b2 * h;
                m_a1 = a1 * h;
                m_a2 = a2 * h;
                break;
            }
        }

        m_initialized = true;
    }

    Type m_type = Type::HighPass;
    double m_f0 = 0.0;
    double m_Q = 0.0;
    double m_gain = 1.0;
    double m_sampleRate = 44100.0;
    bool m_initialized = false;

    double m_b0 = 0.0, m_b1 = 0.0, m_b2 = 0.0;
    double m_a1 = 0.0, m_a2 = 0.0;
    double m_d1 = 0.0, m_d2 = 0.0;
};

} // namespace Dsp
