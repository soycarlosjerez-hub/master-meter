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
                            .withInput  ("Input", AudioChannelSet::stereo(), true)
                            .withInput  ("Input", AudioChannelSet::mono(), true)
                            .withOutput ("Output", AudioChannelSet::stereo(), true)
                            .withOutput ("Output", AudioChannelSet::mono(), true)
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
    if (layouts.getMainInputChannelSet() == AudioChannelSet::disabled()
        || layouts.getMainOutputChannelSet() == AudioChannelSet::disabled())
        return false;
    if (layouts.getMainOutputChannelSet() != AudioChannelSet::mono()
        && layouts.getMainOutputChannelSet() != AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == layouts.getMainOutputChannelSet();
}

void MasterMeterAudioProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    int numSamples = buffer.getNumSamples();
    int numChannels = buffer.getNumChannels();

    // ---- Reset al dar Play (AudioPlayHead) ----
    if (m_automatedReset) {
        bool currentPlaying = false;

        if (auto* playHead = getPlayHead()) {
            auto pos = playHead->getPosition();
            if (pos.hasValue()) {
                currentPlaying = pos->getIsPlaying();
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

    auto floatAttr = juce::AudioParameterFloatAttributes()
                         .withLabel (" LU")
                         .withStringFromValueFunction ([] (float v, auto) { return juce::String (v, 1); });

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID ("targetLUFS", 1),
        "Objetivo LUFS",
        juce::NormalisableRange<float> (-30.0f, -5.0f, 0.1f),
        -14.0f,
        floatAttr
    ));

    auto tolAttr = juce::AudioParameterFloatAttributes()
                       .withLabel (" LU")
                       .withStringFromValueFunction ([] (float v, auto) { return juce::String (v, 1); });

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID ("toleranceLU", 1),
        "Tolerancia (LU)",
        juce::NormalisableRange<float> (0.5f, 3.0f, 0.1f),
        1.0f,
        tolAttr
    ));

    auto tpAttr = juce::AudioParameterFloatAttributes()
                      .withLabel (" dBTP")
                      .withStringFromValueFunction ([] (float v, auto) { return juce::String (v, 1); });

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID ("tpLimitdBTP", 1),
        "Límite True Peak (dBTP)",
        juce::NormalisableRange<float> (-3.0f, 0.0f, 0.1f),
        -1.0f,
        tpAttr
    ));

    auto intAttr = juce::AudioParameterIntAttributes()
                       .withStringFromValueFunction ([] (int v, auto) { return juce::String (v); });

    layout.add (std::make_unique<juce::AudioParameterInt> (
        juce::ParameterID ("preset", 1),
        "Preset",
        0, 4, 0,
        intAttr
    ));

    auto boolAttr = juce::AudioParameterBoolAttributes()
                        .withStringFromValueFunction ([] (bool v, auto) { return juce::String (v ? "Sí" : "No"); });

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID ("autoReset", 1),
        "Reinicio automático al Play",
        true,
        boolAttr
    ));

    return layout;
}

juce::AudioProcessorEditor* MasterMeterAudioProcessor::createEditor ()
{
    return new MasterMeterEditor (*this);
}

const juce::String MasterMeterAudioProcessor::getName() const
{
    return "MasterMeter";
}

double MasterMeterAudioProcessor::getTailLengthSeconds() const
{
    return 0.0;
}

bool MasterMeterAudioProcessor::acceptsMidi() const
{
    return false;
}

bool MasterMeterAudioProcessor::producesMidi() const
{
    return false;
}

bool MasterMeterAudioProcessor::hasEditor() const
{
    return true;
}

int MasterMeterAudioProcessor::getNumPrograms()
{
    return 5;  // number of presets
}

int MasterMeterAudioProcessor::getCurrentProgram()
{
    return static_cast<int> (m_apvts.getRawParameterValue ("preset")->load());
}

void MasterMeterAudioProcessor::setCurrentProgram (int index)
{
    m_apvts.getParameter ("preset")->setValueNotifyingHost (static_cast<float> (index));
}

const juce::String MasterMeterAudioProcessor::getProgramName (int index)
{
    if (index < 0 || index >= 5) return juce::String();
    return juce::String (presets[index].name);
}

void MasterMeterAudioProcessor::changeProgramName (int, const juce::String&)
{
    // Presets are read-only
}

void MasterMeterAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = m_apvts.copyState();
    juce::String text = state.createXml()->toString ();
    destData.append (text.toUTF8(), text.getNumBytesAsUTF8());
}

void MasterMeterAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    juce::String xmlData (static_cast<const char*>(data), sizeInBytes);
    auto xml = juce::XmlDocument::parse (xmlData);
    if (xml.get() != nullptr) {
        auto state = juce::ValueTree::fromXml (*xml);
        if (state.isValid()) {
            m_apvts.replaceState (state);
        }
    }
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MasterMeterAudioProcessor();
}
