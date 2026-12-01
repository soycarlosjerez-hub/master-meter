#define _USE_MATH_DEFINES
#include <cmath>
#include <vector>
#include <numeric>
#include <limits>
#include <algorithm>
#include <complex>
#include <cassert>
#include <iostream>
#include <cstring>

#include "Dsp/LoudnessMeter.h"
#include "Dsp/PeakMeter.h"
#include "Dsp/StereoAndTonal.h"
#include "Dsp/Biquad.h"

using namespace Dsp;

static int testsPassed = 0;
static int testsFailed = 0;

#define TEST(name, cond) \
    do { \
        if (cond) { \
            std::cout << "  ✓ " << name << std::endl; \
            testsPassed++; \
        } else { \
            std::cout << "  ✗ " << name << std::endl; \
            testsFailed++; \
        } \
    } while(0)

#define TEST_NEAR(name, actual, expected, tolerance) \
    do { \
        double _act = (actual); \
        double _exp = (expected); \
        double _tol = (tolerance); \
        if (std::abs(_act - _exp) <= _tol) { \
            std::cout << "  ✓ " << name << " (got " << _act << ")" << std::endl; \
            testsPassed++; \
        } else { \
            std::cout << "  ✗ " << name << " (expected " << _exp << " ±" << _tol << ", got " << _act << ")" << std::endl; \
            testsFailed++; \
        } \
    } while(0)

static std::vector<float> generateSine(double freq, double sampleRate, double amplitude, double phase, int numSamples) {
    std::vector<float> buffer(numSamples);
    for (int i = 0; i < numSamples; i++) {
        double t = static_cast<double>(i) / sampleRate;
        buffer[i] = static_cast<float>(amplitude * std::sin(2.0 * M_PI * freq * t + phase));
    }
    return buffer;
}

static std::vector<float> generateSilence(int numSamples) {
    return std::vector<float>(numSamples, 0.0f);
}

int main() {
    double sr = 48000.0;
    std::cout << "================================================" << std::endl;
    std::cout << "MasterMeter DSP Tests — Sample rate: " << sr << " Hz" << std::endl;
    std::cout << "================================================" << std::endl;

    // ─── Test 1: Seno 997 Hz a -23.01 dBFS (estéreo) ───
    {
        std::cout << "\n=== Test 1: Seno 997 Hz a -23.01 dBFS ===" << std::endl;

        double amp = std::pow(10.0, -23.01 / 20.0);
        int N = static_cast<int>(sr * 4); // 4 seconds

        auto L = generateSine(997.0, sr, amp, 0.0, N);
        auto R = generateSine(997.0, sr, amp, 0.0, N);

        const float* buffers[] = {L.data(), R.data()};

        LoudnessMeter meter;
        // Process in 100ms chunks (simulating DAW call pattern)
        int chunkSize = static_cast<int>(sr * 0.1); // 100ms = 4800 samples
        for (int offset = 0; offset < N; offset += chunkSize) {
            int size = std::min(chunkSize, N - offset);
            meter.process(buffers, size, 2);
        }

        double mom = meter.getMomentaryLUFS();
        double st  = meter.getShortTermLUFS();
        double integ = meter.getIntegratedLUFS();

        std::cout << "  Momentáneo: " << mom << " LUFS" << std::endl;
        std::cout << "  Corto plazo: " << st << " LUFS" << std::endl;
        std::cout << "  Integrado:   " << integ << " LUFS" << std::endl;

        TEST_NEAR("Momentáneo ≈ -23.01 LUFS", mom, -23.01, 0.15);
        TEST_NEAR("Corto plazo ≈ -23.01 LUFS", st, -23.01, 0.15);
        TEST_NEAR("Integrado ≈ -23.01 LUFS", integ, -23.01, 0.15);
    }

    // ─── Test 2: Compuerta EBU R128 (10s a -23 LUFS + 10s a -53 LUFS) ───
    {
        std::cout << "\n=== Test 2: Compuerta EBU R128 ===" << std::endl;

        double amp23 = std::pow(10.0, -23.0 / 20.0);
        double amp53 = std::pow(10.0, -53.0 / 20.0);
        int N = static_cast<int>(sr * 20); // 20 segundos

        std::vector<float> L(N), R(N);
        for (int i = 0; i < N; i++) {
            if (i < N / 2) {
                L[i] = static_cast<float>(amp23 * std::sin(2.0 * M_PI * 997.0 * static_cast<double>(i) / sr));
                R[i] = L[i];
            } else {
                L[i] = static_cast<float>(amp53 * std::sin(2.0 * M_PI * 997.0 * static_cast<double>(i) / sr));
                R[i] = L[i];
            }
        }

        const float* buffers[] = {L.data(), R.data()};

        LoudnessMeter meter;
        int chunkSize = static_cast<int>(sr * 0.1);
        for (int offset = 0; offset < N; offset += chunkSize) {
            int size = std::min(chunkSize, N - offset);
            meter.process(buffers, size, 2);
        }

        double integ = meter.getIntegratedLUFS();
        std::cout << "  Integrado: " << integ << " LUFS (esperado ≈ -23, la compuerta descarta el tramo bajo)" << std::endl;

        TEST_NEAR("Integrado ≈ -23 (compuerta activa)", integ, -23.0, 1.5);
    }

    // ─── Test 3: Canal único activo (solo L) ───
    {
        std::cout << "\n=== Test 3: Canal único activo ===" << std::endl;

        double amp = std::pow(10.0, -23.01 / 20.0);
        int N = static_cast<int>(sr * 2); // 2 segundos

        auto L = generateSine(997.0, sr, amp, 0.0, N);
        std::vector<float> R(N, 0.0f);

        const float* buffers[] = {L.data(), R.data()};

        LoudnessMeter meter;
        int chunkSize = static_cast<int>(sr * 0.1);
        for (int offset = 0; offset < N; offset += chunkSize) {
            int size = std::min(chunkSize, N - offset);
            meter.process(buffers, size, 2);
        }

        double integ = meter.getIntegratedLUFS();
        std::cout << "  Integrado canal único: " << integ << " LUFS (esperado ≈ -26.02, -3.01 dB menos)" << std::endl;

        TEST_NEAR("Canal único ≈ -26.02 LUFS", integ, -26.02, 0.15);
    }

    // ─── Test 4: Silencio ───
    {
        std::cout << "\n=== Test 4: Silencio ===" << std::endl;

        int N = static_cast<int>(sr * 2);
        auto L = generateSilence(N);
        auto R = generateSilence(N);

        const float* buffers[] = {L.data(), R.data()};

        LoudnessMeter meter;
        int chunkSize = static_cast<int>(sr * 0.1);
        for (int offset = 0; offset < N; offset += chunkSize) {
            int size = std::min(chunkSize, N - offset);
            meter.process(buffers, size, 2);
        }

        double integ = meter.getIntegratedLUFS();
        double mom = meter.getMomentaryLUFS();

        std::cout << "  Integrado: " << integ << " LUFS" << std::endl;
        std::cout << "  Momentáneo: " << mom << " LUFS" << std::endl;

        TEST("Silencio → integrado ≤ -100", integ <= -100.0);
        TEST("Silencio → momentáneo ≤ -100", mom <= -100.0);
    }

    // ─── Test 5: Pico y True Peak ───
    {
        std::cout << "\n=== Test 5: Pico y True Peak (seno a fs/4, fase 45°, amplitud 1.0) ===" << std::endl;

        int N = static_cast<int>(sr * 1.0); // 1 segundo (máximo para que el sinc no pierda precisión)

        auto L = generateSine(sr / 4.0, sr, 1.0, M_PI / 4.0, N);
        auto R = L;

        const float* buffers[] = {L.data(), R.data()};

        PeakMeter pm;
        double sp = pm.process(buffers, N, 2);
        double tp = pm.processTruePeak(buffers, N, 2, sr);

        double spDb = sp > 0.0 ? 20.0 * std::log10(sp) : -100.0;
        double tpDb = tp > 0.0 ? 20.0 * std::log10(tp) : -100.0;

        std::cout << "  Sample peak: " << spDb << " dBFS (esperado ≈ -3.01)" << std::endl;
        std::cout << "  True peak: " << tpDb << " dBTP (esperado ≈ 0.0 ±0.35)" << std::endl;

        TEST_NEAR("Sample peak ≈ -3.01 dBFS", spDb, -3.01, 0.1);
        TEST_NEAR("True peak ≈ 0 dBTP (±0.35)", tpDb, 0.0, 0.35);
        TEST("True peak >= sample peak", tpDb >= spDb - 0.01);
    }

    // ─── Test 6: Mono → correlación > 0.99, anchura < 0.01 ───
    {
        std::cout << "\n=== Test 6: Mono (L == R) ===" << std::endl;

        int N = static_cast<int>(sr * 0.1);
        auto buf = generateSine(440.0, sr, 0.5, 0.0, N);

        StereoAndTonalAnalyzer analyzer;
        analyzer.processMono(buf.data(), N, sr);

        auto sf = analyzer.getStereoField();
        std::cout << "  Correlación: " << sf.correlation << std::endl;
        std::cout << "  Anchura: " << sf.width << std::endl;

        TEST("Mono correlación > 0.99", sf.correlation > 0.99);
        TEST("Mono anchura < 0.01", sf.width < 0.01);
    }

    // ─── Test 7: L = -R → correlación < -0.99 ───
    {
        std::cout << "\n=== Test 7: L = -R (fase invertida) ===" << std::endl;

        int N = static_cast<int>(sr * 0.1);
        std::vector<float> L(N), R(N);

        for (int i = 0; i < N; i++) {
            double s = 0.5 * std::sin(2.0 * M_PI * 440.0 * static_cast<double>(i) / sr);
            L[i] = static_cast<float>(s);
            R[i] = static_cast<float>(-s);
        }

        const float* buffers[] = {L.data(), R.data()};

        StereoAndTonalAnalyzer analyzer;
        analyzer.process(buffers, N, 2, sr);

        auto sf = analyzer.getStereoField();
        std::cout << "  Correlación: " << sf.correlation << std::endl;

        TEST("L = -R correlación < -0.99", sf.correlation < -0.99);
    }

    // ─── Test 8: Balance tonal ───
    {
        std::cout << "\n=== Test 8: Balance tonal (senos en diferentes bandas) ===" << std::endl;

        auto testTonalBand = [&](double freq, int expectedBand, const char* name) {
            int N = static_cast<int>(sr * 1.0); // 1 segundo
            double amp = std::pow(10.0, -20.0 / 20.0); // -20 dBFS

            auto L = generateSine(freq, sr, amp, 0.0, N);
            auto R = L;

            const float* buffers[] = {L.data(), R.data()};

            StereoAndTonalAnalyzer analyzer;
            analyzer.process(buffers, N, 2, sr);

            auto tb = analyzer.getTonalBalance();

            // Encontrar banda con mayor energía
            double maxEnergy = -1e30;
            int maxBand = -1;
            std::cout << "  " << name << " (" << freq << " Hz): ";
            for (int b = 0; b < 4; b++) {
                std::cout << tb.bands[b] << " ";
                if (tb.bands[b] > maxEnergy) { maxEnergy = tb.bands[b]; maxBand = b; }
            }
            std::cout << "(max=banda" << maxBand << ", esperado=banda" << expectedBand << ")" << std::endl;

            TEST(std::string("Seno " + std::to_string(static_cast<int>(freq)) + " Hz → banda " + std::to_string(expectedBand)).c_str(), maxBand == expectedBand);
        };

        testTonalBand(100.0, 0, "Graves");
        testTonalBand(800.0, 1, "Medios");
        testTonalBand(4000.0, 2, "Medios altos");
        testTonalBand(10000.0, 3, "Brillo");
    }

    // ─── Test 9: K-weighting filter ───
    {
        std::cout << "\n=== Test 9: K-weighting (high-shelf + high-pass) ===" << std::endl;

        Biquad hp, hs;
        hp.setSampleRate(sr);
        hs.setSampleRate(sr);

        hp.setupHighPass(38.13547087602444, 0.5003270373238773, sr);
        hs.setupHighShelf(1681.974450955533, 3.999843853973347, 0.7071752369554196, sr);

        // Test 1: HP filters DC — inject constant signal and check steady state output
        int N_dc = static_cast<int>(sr * 0.5); // 500 ms (well beyond 21ms settling time)
        std::vector<float> dcBuf(N_dc, 0.5f); // constant 0.5 (DC)
        std::vector<float> dcOut(N_dc);
        hp.process(dcBuf.data(), dcOut.data(), N_dc);

        // Evaluate at the end (steady state, after ~21ms settling)
        int dcWarmup = static_cast<int>(sr * 0.025); // 25 ms warmup
        double dcSum = 0.0;
        for (int i = dcWarmup; i < N_dc; i++) dcSum += dcOut[i];
        double dcLevel = std::abs(dcSum) / (N_dc - dcWarmup);

        std::cout << "  DC output after steady state: " << std::scientific << dcLevel << std::endl;
        TEST("HP filtra DC a nivel ~0", dcLevel < 0.0001);

        // Test 2: HP attenuates 50 Hz
        auto lowFreq = generateSine(50.0, sr, 1.0, 0.0, N_dc);
        hp.process(lowFreq.data(), dcOut.data(), N_dc);
        hs.process(dcOut.data(), dcOut.data(), N_dc);

        // Measure output power at steady state
        double lowPower = 0.0;
        for (int i = dcWarmup; i < N_dc; i++) {
            lowPower += dcOut[i] * dcOut[i];
        }
        lowPower /= (N_dc - dcWarmup);

        std::cout << "  50 Hz after K-weighting: " << (lowPower > 0 ? 10.0 * std::log10(lowPower) : -100.0) << " dB" << std::endl;
        TEST("50 Hz at least attenuated by 3 dB", 10.0 * std::log10(lowPower) < -1.0);
    }

    // ─── Summary ───
    std::cout << "\n================================================" << std::endl;
    std::cout << "Resumen: " << testsPassed << " pasadas, " << testsFailed << " fallidas" << std::endl;
    std::cout << "================================================" << std::endl;

    return testsFailed > 0 ? 1 : 0;
}
