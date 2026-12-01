#define _USE_MATH_DEFINES
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Dsp/LoudnessMeter.h"
#include "Dsp/PeakMeter.h"
#include "Dsp/StereoAndTonal.h"

class MasterMeterAudioProcessor : public juce::AudioProcessor {
public:
    MasterMeterAudioProcessor();
    ~MasterMeterAudioProcessor() override;

    void prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources () override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported (const juce::AudioProcessor::BusesLayout& layouts) const override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    juce::AudioProcessorValueTreeState& getAPVTS() { return m_apvts; }

    struct Measurements {
        double shortTermLUFS = -INFINITY;
        double integratedLUFS = -INFINITY;
        double momentaryLUFS = -INFINITY;
        double samplePeak = -INFINITY;
        double truePeak = -INFINITY;
        double correlation = 1.0;
        double stereoWidth = 0.0;
        double tonalBalance[4] = {};
        bool tonalInRange[4] = {};
        juce::Array<double> spectrum;
        juce::String alertMessage;
        bool hasAudio = false;
        bool tpAlert = false;
        bool lufsAlert = false;
    };

    const Measurements& getMeasurements() const { return m_measurements; }
    void resetMeasurements();
    float getSampleRate() const { return static_cast<float> (m_sampleRate); }
    bool getAutomatedReset() const { return m_automatedReset; }
    void setAutomatedReset (bool val) { m_automatedReset = val; }

    juce::AudioProcessorEditor* createEditor () override;

    // JUCE 8 required overrides
    const juce::String getName() const override;
    double getTailLengthSeconds() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool hasEditor() const override;
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Presets
    struct PresetInfo {
        double targetLUFS;
        double toleranceLU;
        double tpLimitdBTP;
        const char* name;
    };
    static const PresetInfo presets[5];

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterMeterAudioProcessor)

    void applyPreset (int index);

    Dsp::LoudnessMeter m_loudnessMeter;
    Dsp::PeakMeter m_peakMeter;
    Dsp::StereoAndTonalAnalyzer m_stereoAnalyzer;

    Measurements m_measurements;

    juce::AudioProcessorValueTreeState m_apvts;

    double m_sampleRate = 48000.0;
    int m_processBlockCount = 0;
    bool m_isPlaying = false;
    bool m_automatedReset = true;
};
