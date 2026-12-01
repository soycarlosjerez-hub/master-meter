#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include <atomic>

class MasterMeterEditor : public juce::AudioProcessorEditor,
                          public juce::Timer
{
public:
    explicit MasterMeterEditor (MasterMeterAudioProcessor&);
    ~MasterMeterEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void timerCallback() override;

    void setView (int viewIndex);

private:
    MasterMeterAudioProcessor& m_processor;
    juce::AudioProcessorValueTreeState* m_apvts = nullptr;
    
    std::atomic<int> m_view {1}; 
    std::atomic<float> m_targetLUFS {-14.0f};
    std::atomic<float> m_toleranceLU {1.0f};
    std::atomic<float> m_tpLimitDBTP {-1.0f};
    std::atomic<bool> m_autoReset {true};

    std::atomic<float> m_shortTermLUFS {-90.0f};
    std::atomic<float> m_integratedLUFS {-90.0f};
    std::atomic<float> m_momentaryLUFS {-90.0f};
    std::atomic<float> m_samplePeak {-90.0f};
    std::atomic<float> m_truePeak {-90.0f};
    std::atomic<float> m_correlation {0.0f};
    std::atomic<float> m_stereoWidth {0.0f};
    std::atomic<float> m_tonalBalance[4];
    std::atomic<bool> m_tonalInRange[4];
    std::atomic<float> m_spectrum[512];

    juce::TextButton m_viewButtons[3];
    juce::TextButton m_resetButton;
    juce::ToggleButton m_autoResetBox;

    void drawPanel (juce::Graphics& g, int x, int y, int w, int h, const juce::String& title);
    void drawLufsBar (juce::Graphics& g, float x, float y, float w, float h);
    void drawPeakMeter (juce::Graphics& g, float x, float y, float w, float h);
    void drawVectorscope (juce::Graphics& g, float x, float y, float w, float h);
    void drawSpectrum (juce::Graphics& g, float x, float y, float w, float h);
    void drawTonalBars (juce::Graphics& g, float x, float y, float w, float h);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterMeterEditor)
};
