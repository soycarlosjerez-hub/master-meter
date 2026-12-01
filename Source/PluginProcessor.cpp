#define _USE_MATH_DEFINES
#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

// ---- Presets ----
const MasterMeterAudioProcessor::PresetInfo MasterMeterAudioProcessor::presets[5] = {
    { -14.0,  1.0, -1.0, "Personalizado" },
    { -14.0,  1.0, -1.0, "YouTube/Spotify" },
    { -16.0,  1.5, -1.0, "Apple Music" },
    {  -9.0,  2.0, -2.0, "Club" },
    { -23.0,  3.0, -2.0, "EBU R128" }
};

MasterMeterAudioProcessor::MasterMeterAudioProcessor()
     : AudioProcessor (AudioProcessor::BusesProperties()
                            .withInput  (AudioProcessor::ChannelSet::stereo(), true)
                            .withInput  (AudioProcessor::ChannelSet::mono(), true)
                            .withOutput (AudioProcessor::ChannelSet::stereo(), true)
                            .withOutput (AudioProcessor::ChannelSet::mono(), true)
                        ),
       m_apvts (*this, nullptr, "params", createParameterLayout())
{
    // Apply default preset
    applyPreset (0);

    m_measurements.alertMessage = "";
    m_measurements.tpAlert = false;
    m_measurements.lufsAlert = false;
}

MasterMeterAudioProcessor::~MasterMeterAudioProcessor()
{
}

void MasterMeterAudioProcessor::prepareToPlay (double sampleRate, int)
{
    m_sampleRate = sampleRate;
    m_loudnessMeter.setSampleRate (m_sampleRate);
    m_stereoAnalyzer.setSampleRate (m_sampleRate);
    m_processBlockCount = 0;
    m_isPlaying = false;
    m_loudnessMeter.reset ();
    m_peakMeter.reset ();
    m_stereoAnalyzer.reset ();
}

void MasterMeterAudioProcessor::releaseResources ()
{
}

bool MasterMeterAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainBusNumInputChannels() > 2)
        return false;
    if (layouts.getMainBusNumOutputChannels() != layouts.getMainBusNumInputChannels())
        return false;
    return true;
}

void MasterMeterAudioProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    int numSamples = buffer.getNumSamples();
    int numChannels = buffer.getNumChannels();

    // ---- Reset al dar Play (AudioPlayHead) ----
    if (m_automatedReset) {
        bool currentPlaying = false;

        if (auto* playHead = getPlayHead()) {
            if (auto* state = playHead->getCurrentState()) {
                currentPlaying = state->isPlaying;
            }
        }

        if (currentPlaying && !m_isPlaying) {
            // Acaba de dar Play — resetear todos los medidores
            m_loudnessMeter.reset ();
            m_peakMeter.reset ();
            m_stereoAnalyzer.reset ();
            m_measurements = Measurements{};
        }
        m_isPlaying = currentPlaying;
    }

    m_processBlockCount++;

    // Get channel data
    const float* channelData[2] = {};
    int channelCount = std::min (numChannels, 2);

    for (int ch = 0; ch < channelCount; ch++) {
        channelData[ch] = buffer.getReadPointer (ch);
    }

    // If mono, use same data for both channels
    if (channelCount == 1) {
        channelData[1] = buffer.getReadPointer (0);
    }

    // Process in sub-blocks for accurate short-term integration (100 ms)
    int subBlockSamples = static_cast<int> (0.1 * m_sampleRate);
    if (subBlockSamples < 16) subBlockSamples = 16;

    for (int offset = 0; offset < numSamples; offset += subBlockSamples) {
        int remaining = numSamples - offset;
        int blockSize = std::min (subBlockSamples, remaining);

        m_loudnessMeter.process (channelData, blockSize, channelCount);
    }

    // Peak detection on full buffer
    m_peakMeter.process (channelData, numSamples, channelCount);

    // Stereo and tonal analysis (every 5 blocks for performance)
    if (m_processBlockCount % 5 == 0) {
        m_stereoAnalyzer.process (channelData, numSamples, channelCount, m_sampleRate);
    }

    // Gather measurements
    m_measurements.shortTermLUFS = m_loudnessMeter.getShortTermLUFS();
    m_measurements.integratedLUFS = m_loudnessMeter.getIntegratedLUFS();
    m_measurements.momentaryLUFS = m_loudnessMeter.getMomentaryLUFS();
    m_measurements.samplePeak = m_peakMeter.getSamplePeak();
    m_measurements.truePeak = m_peakMeter.getTruePeak();

    const auto& sf = m_stereoAnalyzer.getStereoField();
    m_measurements.correlation = sf.correlation;
    m_measurements.stereoWidth = sf.width;

    const auto& tb = m_stereoAnalyzer.getTonalBalance();
    for (int i = 0; i < 4; i++) {
        m_measurements.tonalBalance[i] = tb.bandDB[i];
        m_measurements.tonalInRange[i] = tb.inRange[i];
    }

    // Spectrum
    if (channelCount >= 1) {
        const float* spectrumData[2] = { buffer.getReadPointer (0) };
        if (channelCount > 1) spectrumData[1] = buffer.getReadPointer (1);
        auto mag = m_stereoAnalyzer.getSpectrum (spectrumData, numSamples, channelCount);
        m_measurements.spectrum.clear();
        m_measurements.spectrum.addArray (mag.data(), static_cast<int> (mag.size()));
    }

    m_measurements.hasAudio = (numSamples > 0);

    // Evaluate alert states
    float target = m_apvts.getRawParameterValue ("targetLUFS")->load();
    float tol = m_apvts.getRawParameterValue ("toleranceLU")->load();
    float tpLimit = m_apvts.getRawParameterValue ("tpLimitdBTP")->load();

    m_measurements.lufsAlert = false;
    m_measurements.tpAlert = false;
    m_measurements.alertMessage = "";

    // LUFS alert
    if (m_measurements.shortTermLUFS > -std::numeric_limits<double>::infinity()) {
        if (m_measurements.shortTermLUFS > target + tol) {
            m_measurements.lufsAlert = true;
            m_measurements.alertMessage = "LUFS por encima del objetivo";
        } else if (m_measurements.shortTermLUFS < target - tol - 3.0f) {
            m_measurements.lufsAlert = true;
            m_measurements.alertMessage = "LUFS por debajo del objetivo";
        }

        // Correlation alert
        if (m_measurements.correlation < -0.1) {
            if (m_measurements.alertMessage.isEmpty()) {
                m_measurements.alertMessage = "Correlación negativa (< -0.1)";
            }
            m_measurements.lufsAlert = true;
        }
    }

    // True peak alert
    if (m_measurements.samplePeak > 1.0 || m_measurements.truePeak > std::pow (10.0, tpLimit / 20.0)) {
        m_measurements.tpAlert = true;
        if (m_measurements.alertMessage.isEmpty()) {
            m_measurements.alertMessage = "Superación del límite de true peak";
        }
    }
}

void MasterMeterAudioProcessor::resetMeasurements()
{
    m_loudnessMeter.reset();
    m_peakMeter.reset();
    m_stereoAnalyzer.reset();
    m_measurements = Measurements{};
}

void MasterMeterAudioProcessor::applyPreset (int index)
{
    if (index < 0 || index >= 5) return;

    m_apvts.getParameter ("targetLUFS")->setValueNotifyingHost (static_cast<float> (presets[index].targetLUFS));
    m_apvts.getParameter ("toleranceLU")->setValueNotifyingHost (static_cast<float> (presets[index].toleranceLU));
    m_apvts.getParameter ("tpLimitdBTP")->setValueNotifyingHost (static_cast<float> (presets[index].tpLimitdBTP));
    m_apvts.getParameter ("preset")->setValueNotifyingHost (static_cast<float> (index));
}

juce::AudioProcessorValueTreeState::ParameterLayout
MasterMeterAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::AudioParameterFloat::Options()
            .withName ("Objetivo LUFS")
            .withMinimum (-30.0f)
            .withMaximum (-5.0f)
            .withStep (0.1f)
            .withLabel (" LU")
            .withStateParameterSegment (0)
            .withSegmentIndex (0),
        -14.0f,
        [] (float value, int) { return juce::String (value, 1); }
    ));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::AudioParameterFloat::Options()
            .withName ("Tolerancia (LU)")
            .withMinimum (0.5f)
            .withMaximum (3.0f)
            .withStep (0.1f)
            .withLabel (" LU"),
        1.0f,
        [] (float value, int) { return juce::String (value, 1); }
    ));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::AudioParameterFloat::Options()
            .withName ("Límite True Peak (dBTP)")
            .withMinimum (-3.0f)
            .withMaximum (0.0f)
            .withStep (0.1f)
            .withLabel (" dBTP"),
        -1.0f,
        [] (float value, int) { return juce::String (value, 1); }
    ));

    layout.add (std::make_unique<juce::AudioParameterInt> (
        juce::AudioParameterInt::Options()
            .withName ("Preset")
            .withMinimum (0)
            .withMaximum (4)
            .withDefaultIndex (0),
        0
    ));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::AudioParameterBool::Options()
            .withName ("Reinicio automático al Play"),
        true
    ));

    return layout;
}

juce::AudioProcessorEditor* MasterMeterAudioProcessor::createEditorReturningNonPointerType()
{
    return new MasterMeterEditor (*this);
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MasterMeterAudioProcessor();
}
