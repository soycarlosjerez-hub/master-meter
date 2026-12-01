#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

class MasterMeterEditor : public juce::AudioProcessorEditor,
                          public juce::Timer {
public:
    explicit MasterMeterEditor (MasterMeterAudioProcessor&);
    ~MasterMeterEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void timerCallback() override;
    void parameterChanged (const juce::String&, float) override;

    void setView (int viewIndex);

private:
    MasterMeterAudioProcessor& m_processor;
    juce::AudioProcessorValueTreeState* m_apvts;
    int m_view = 1; // 0=Minimal, 1=Standard, 2=Precision

    // Smoothed values (30 Hz smoothing filter)
    struct SmoothValue {
        float value = -100.0f;
        float target = -100.0f;
        void setTarget (float t) { target = t; }
        void setImmediate (float v) { value = v; target = v; }
        float update (float rate = 30.0f) {
            float step = 1.0f - std::exp (-rate / 60.0f);
            value += (target - value) * step;
            return value;
        }
        float get() const { return value; }
        bool isDirty() const { return std::abs(value - target) > 1e-6f; }
    };

    SmoothValue m_shortTermLUFS, m_integratedLUFS, m_momentaryLUFS;
    SmoothValue m_samplePeak, m_truePeak, m_correlation, m_stereoWidth;
    SmoothValue m_tonalBalance[4];
    SmoothValue m_spectrum[512];

    // UI state
    float m_targetLUFS = -14.0f;
    float m_toleranceLU = 1.0f;
    float m_tpLimitDBTP = -1.0f;
    int m_presetIndex = 0;

    // Button
    struct ResetButton : public juce::TextButton {
        MasterMeterAudioProcessor* proc = nullptr;
        ResetButton() {
            setButtonText ("R");
            setColour (juce::TextButton::buttonColourId, juce::Colour (0xFF404060));
            setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xFFff3333));
            setColour (juce::TextButton::textColourOffId, juce::Colour (0xFFcccccc));
            setColour (juce::TextButton::textColourOnId, juce::Colour (0xFFFFFFFF));
        }
        void buttonClicked() override {
            if (proc) proc->resetMeasurements();
        }
        void paintButton (juce::Graphics& g, bool, bool) override {
            float s = getHeight() - 6.0f;
            g.setColour (juce::Colour (0xFF404060));
            g.fillEllipse (getLocalBounds().toFloat().reduced (3.0f));
            g.setColour (juce::Colour (0xFFcccccc));
            g.setFont (s * 0.7f);
            g.drawText ("R", getLocalBounds().toFloat(), juce::Justification::centred, true);
        }
    };

    ResetButton m_resetButton;

    // View buttons
    struct ViewButton : public juce::TextButton {
        MasterMeterEditor* editor = nullptr;
        int viewIndex = 0;
        ViewButton() {
            setColour (juce::TextButton::buttonColourId, juce::Colour (0xFF2a2a3e));
            setColour (juce::TextButton::textColourOffId, juce::Colour (0xFFaaaaaa));
            setColour (juce::TextButton::textColourOnId, juce::Colour (0xFFFFFFFF));
        }
        void buttonClicked() override {
            if (editor) editor->setView (viewIndex);
        }
    };
    ViewButton m_viewButtons[3];

    // Auto-reset checkbox
    juce::ToggleButton m_autoResetBox;

    // Draw helpers
    void drawLufsBar (juce::Graphics& g, float x, float y, float w, float h);
    void drawPeakMeter (juce::Graphics& g, float x, float y, float w, float h);
    void drawVectorscope (juce::Graphics& g, float x, float y, float w, float h);
    void drawSpectrum (juce::Graphics& g, float x, float y, float w, float h);
    void drawTonalBars (juce::Graphics& g, float x, float y, float w, float h);

    // Color helpers
    juce::Colour getLufsColor (float lufs, float target, float tol);
    juce::Colour getTonalColor (float db, bool inRange);

    // paint views
    void paintMinimal (juce::Graphics& g);
    void paintStandard (juce::Graphics& g);
    void paintPrecision (juce::Graphics& g);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterMeterEditor)
};
