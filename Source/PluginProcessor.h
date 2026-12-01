#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Dsp/LoudnessMeter.h"
#include "Dsp/PeakMeter.h"
#include "Dsp/StereoAndTonal.h"

class MasterMeterAudioProcessor : public juce::AudioProcessor {
public:
    MasterMeterAudioProcessor();
    ~MasterMeterAudioProcessor() override;

    void prepareToRender (juce::AudioProcessor::RenderParameters) override;
    void releaseResources (juce::AudioProcessor::RenderParameters) override;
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

    // Editor factory (JUCE 8 name)
    juce::AudioProcessorEditor* createEditorReturningNonPointerType();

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

    LoudnessMeter m_loudnessMeter;
    PeakMeter m_peakMeter;
    StereoAndTonalAnalyzer m_stereoAnalyzer;

    Measurements m_measurements;

    juce::AudioProcessorValueTreeState m_apvts;
    std::unique_ptr<juce::AudioParameterFloat> m_targetParam;
    std::unique_ptr<juce::AudioParameterFloat> m_toleranceParam;
    std::unique_ptr<juce::AudioParameterFloat> m_tpLimitParam;
    std::unique_ptr<juce::AudioParameterInt> m_presetParam;
    std::unique_ptr<juce::AudioParameterBool> m_autoResetParam;

    double m_sampleRate = 48000.0;
    int m_processBlockCount = 0;
    bool m_isPlaying = false;
    bool m_automatedReset = true;
};
