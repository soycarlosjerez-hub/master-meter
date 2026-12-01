#include "PluginEditor.h"
#include <cmath>
#include <algorithm>

using namespace juce;

MasterMeterEditor::MasterMeterEditor (MasterMeterAudioProcessor& p)
    : AudioProcessorEditor (&p), m_processor (p)
{
    m_apvts = &m_processor.getAPVTS();

    setOpaque (true);
    setSize (600, 450);

    // --- Reset Button ---
    m_resetButton.setButtonText ("Reset");
    m_resetButton.setColour (juce::TextButton::buttonColourId, Colour (0xFF404060));
    m_resetButton.setColour (juce::TextButton::buttonOnColourId, Colour (0xFFcc3333));
    m_resetButton.setColour (juce::TextButton::textColourOffId, Colour (0xFFcccccc));
    m_resetButton.setColour (juce::TextButton::textColourOnId, Colour (0xFFFFFFFF));
    m_resetButton.onClick = [this] { m_processor.resetMeasurements(); };
    addAndMakeVisible (m_resetButton);

    // --- View Buttons (clean ASCII text for FL Studio compatibility) ---
    const char* viewNames[] = { "Min", "Std", "Prec" };
    for (int i = 0; i < 3; i++) {
        m_viewButtons[i].setButtonText (viewNames[i]);
        m_viewButtons[i].setClickingTogglesState (true);
        m_viewButtons[i].setToggleState (i == m_view.load(), sendNotification);
        m_viewButtons[i].setColour (juce::TextButton::buttonColourId, Colour (0xFF2a2a3e));
        m_viewButtons[i].setColour (juce::TextButton::textColourOffId, Colour (0xFFaaaaaa));
        m_viewButtons[i].setColour (juce::TextButton::textColourOnId, Colour (0xFFFFFFFF));
        m_viewButtons[i].onClick = [this, i] { setView (i); };
        addAndMakeVisible (m_viewButtons[i]);
    }

    // --- Auto-reset with AudioProcessorValueTreeState::ButtonAttachment (Thread-safe) ---
    m_autoResetBox.setButtonText ("Auto Rst");
    m_autoResetBox.setClickingTogglesState (true);
    m_autoResetAttachment.reset (new juce::AudioProcessorValueTreeState::ButtonAttachment (
        m_apvts->state, "autoReset", m_autoResetBox));
    addAndMakeVisible (m_autoResetBox);

    startTimer (33); // ~30 FPS
    setView (m_view.load());
}

MasterMeterEditor::~MasterMeterEditor()
{
    stopTimer();
}

void MasterMeterEditor::setView (int viewIndex)
{
    m_view.store (viewIndex); // Thread-safe

    for (int i = 0; i < 3; i++)
        m_viewButtons[i].setToggleState (i == viewIndex, sendNotification);

    switch (viewIndex) {
        case 0:  setSize (260, 100);  break;
        case 1:  setSize (600, 450);  break;
        case 2:  setSize (600, 550);  break;
    }
    resized();
}

void MasterMeterEditor::timerCallback()
{
    // Read from APVTS safely
    m_targetLUFS.store (m_apvts->getRawParameterValue ("targetLUFS")->load());
    m_toleranceLU.store (m_apvts->getRawParameterValue ("toleranceLU")->load());
    m_tpLimitDBTP.store (m_apvts->getRawParameterValue ("tpLimitdBTP")->load());
    m_presetIndex.store (m_apvts->getRawParameterValue ("preset")->load());

    // Read measurements and update atomic display values
    auto& meas = m_processor.getMeasurements();
    if (meas.hasAudio) {
        m_shortTermLUFS.store (static_cast<float> (meas.shortTermLUFS));
        m_integratedLUFS.store (static_cast<float> (meas.integratedLUFS));
        m_momentaryLUFS.store (static_cast<float> (meas.momentaryLUFS));
        m_samplePeak.store (static_cast<float> (meas.samplePeak));
        m_truePeak.store (static_cast<float> (meas.truePeak));
        m_correlation.store (static_cast<float> (meas.correlation));
        m_stereoWidth.store (static_cast<float> (meas.stereoWidth));

        for (int i = 0; i < 4; i++)
            m_tonalBalance[i].store (static_cast<float> (meas.tonalBalance[i]));

        for (int i = 0; i < 512 && i < meas.spectrum.size(); i++)
            m_spectrum[i].store (static_cast<float> (meas.spectrum[i]));
    }

    repaint();
}

// ─── Paint ──────────────────────────────────────────────────

void MasterMeterEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xFF1a1a2e));

    auto v = m_view.load();

    if (v == 1) { // Standard
        // LUFS meter
        drawPanel (g, 10, 50, 190, 180, "LUFS");
        drawLufsBar (g, 10, 75, 190, 140);

        // Peak meter
        drawPanel (g, 210, 50, 190, 180, "PEAK");
        drawPeakMeter (g, 210, 75, 190, 140);

        // Stereo / Vectorscope
        drawPanel (g, 410, 50, 180, 180, "STEREO");
        drawVectorscope (g, 410, 75, 180, 140);

        // Tonal balance
        drawPanel (g, 10, 245, 580, 175, "BALANCE TONAL");
        drawTonalBars (g, 10, 260, 580, 145);

    } else if (v == 2) { // Precision
        // LUFS meter
        drawPanel (g, 10, 50, 260, 180, "LUFS");
        drawLufsBar (g, 10, 75, 260, 140);

        // Peak meter
        drawPanel (g, 285, 50, 305, 180, "PEAK");
        drawPeakMeter (g, 285, 75, 305, 140);

        // Tonal balance
        drawPanel (g, 10, 245, 580, 155, "BALANCE TONAL");
        drawTonalBars (g, 10, 260, 580, 135);

        // Spectrum analyzer
        drawPanel (g, 10, 415, 580, 90, "SPECTRUM");
        drawSpectrum (g, 10, 430, 580, 68);

    } else { // Minimal
        auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xFFcccccc));
        g.setFont (14.0f);
        g.drawText ("ST: " + juce::String (m_shortTermLUFS.load(), 1) + " LU",
                    r.removeFromTop (22), juce::Justification::left);
        g.drawText ("INT: " + juce::String (m_integratedLUFS.load(), 1) + " LU",
                    r.removeFromTop (22), juce::Justification::left);
        g.drawText ("TP: " + juce::String (m_truePeak.load(), 1) + " dB",
                    r, juce::Justification::left);
    }
}

// ─── Draw helpers ───────────────────────────────────────────

static bool isFiniteVal (float v) { return std::isfinite (v); }

void MasterMeterEditor::drawPanel (juce::Graphics& g, int x, int y, int w, int h, const juce::String& title)
{
    juce::Rectangle<int> r (x, y, w, h);
    g.setColour (juce::Colour (0xFF2a2a3e));
    g.fillRect (r);
    g.setColour (juce::Colour (0xFF404060));
    g.drawRect (r, 1);

    g.setColour (juce::Colour (0xFFaaaaaa));
    g.setFont (12.0f);
    g.drawText (title, r.removeFromTop (20), juce::Justification::left);
}

void MasterMeterEditor::drawLufsBar (juce::Graphics& g, float x, float y, float w, float h)
{
    float st = m_shortTermLUFS.load();
    float integr = m_integratedLUFS.load();
    float target = m_targetLUFS.load();
    float tol = m_toleranceLU.load();

    // Background bar
    g.setColour (juce::Colour (0xFF222233));
    g.fillRect (static_cast<int>(x) + 5, static_cast<int>(y) + 50, static_cast<int>(w) - 10, 2);

    // Target zone highlight
    float dbMin = -60.0f, dbMax = 0.0f;
    auto dbToX = [x, w, dbMin, dbMax] (float db) {
        return x + w * (db - dbMin) / (dbMax - dbMin);
    };

    float tzL = dbToX (target + tol);
    float tzR = dbToX (target - tol);
    g.setColour (juce::Colour (0x4400cc88));
    g.fillRect (std::min (tzL, tzR), y + 40, std::abs (tzR - tzL), 22);

    // Target line
    g.setColour (juce::Colour (0x8800cc88));
    g.fillRect (dbToX (target), y + 30, 1, 42);

    // ST marker
    if (isFiniteVal (st) && st > -60.0f && st < 0.0f) {
        juce::Colour col;
        if (st >= target - tol && st <= target + tol)
            col = juce::Colour (0xFF00cc88); // green
        else if (st < target - tol)
            col = juce::Colour (0xFFffaa00); // amber
        else
            col = juce::Colour (0xFFff3333); // red
        g.setColour (col);
        g.fillRect (dbToX (st), y + 30, 2, 42);
    }

    // Scale labels
    g.setColour (juce::Colour (0xFF888888));
    g.setFont (10.0f);
    g.drawText ("-60", static_cast<int>(x) + 2, static_cast<int>(y + h) - 14, 20, 12, juce::Justification::right);
    g.drawText ("-30", static_cast<int>(x + w * 0.5f), static_cast<int>(y + h) - 14, 20, 12, juce::Justification::centred);
    g.drawText ("0", static_cast<int>(x + w) - 15, static_cast<int>(y + h) - 14, 15, 12, juce::Justification::right);
}

void MasterMeterEditor::drawPeakMeter (juce::Graphics& g, float x, float y, float w, float h)
{
    float sp = m_samplePeak.load();
    float tp = m_truePeak.load();

    // Background
    g.setColour (juce::Colour (0xFF333344));
    g.fillRect (static_cast<int>(x + 10), static_cast<int>(y + 10), static_cast<int>(w - 20), static_cast<int>(h - 20));

    // Scale marks
    g.setColour (juce::Colour (0xFF666666));
    g.setFont (9.0f);
    g.drawText ("-60", static_cast<int>(x + w) - 22, static_cast<int>(y) + 10, 20, 10, juce::Justification::right);
    g.drawText ("0", static_cast<int>(x + w) - 22, static_cast<int>(y + h) - 10, 20, 10, juce::Justification::right);

    // Sample peak (green)
    if (isFiniteVal (sp)) {
        float dbSp = sp > 0.0001f ? 20.0f * std::log10 (sp) : -60.0f;
        if (dbSp > -60.0f && dbSp < 0.0f) {
            float py = y + h * (1.0f - (dbSp + 60.0f) / 60.0f);
            g.setColour (juce::Colour (0xFF00cc88));
            g.fillRect (static_cast<int>(x + 5), static_cast<int>(py), static_cast<int>(w - 10), 2);
        }
    }

    // True peak (orange)
    if (isFiniteVal (tp)) {
        float dbTp = tp > 0.0001f ? 20.0f * std::log10 (tp) : -60.0f;
        if (dbTp > -60.0f && dbTp < 0.0f) {
            float py = y + h * (1.0f - (dbTp + 60.0f) / 60.0f);
            g.setColour (juce::Colour (0xFFffaa00));
            g.fillRect (static_cast<int>(x + 5), static_cast<int>(py), static_cast<int>(w - 10), 2);
        }
    }

    // Value display
    g.setColour (juce::Colour (0xFFcccccc));
    g.setFont (13.0f);
    if (isFiniteVal (sp) && sp > 0.0001f) {
        float dbSp = 20.0f * std::log10 (sp);
        g.drawText (juce::String (dbSp, 1), static_cast<int>(x + 5), static_cast<int>(y + 30), static_cast<int>(w - 10), 16, juce::Justification::left);
    }
    if (isFiniteVal (tp) && tp > 0.0001f) {
        float dbTp = 20.0f * std::log10 (tp);
        g.setColour (juce::Colour (0xFFffaa00));
        g.drawText (juce::String (dbTp, 1), static_cast<int>(x + 5), static_cast<int>(y + 50), static_cast<int>(w - 10), 16, juce::Justification::left);
    }
}

void MasterMeterEditor::drawVectorscope (juce::Graphics& g, float x, float y, float w, float h)
{
    float cx = static_cast<float> (static_cast<int>(x) + static_cast<int>(w) / 2);
    float cy = static_cast<float> (static_cast<int>(y) + static_cast<int>(h) / 2);
    float r = std::min (w, h) * 0.35f;

    // Background
    g.setColour (juce::Colour (0xFF222233));
    g.fillEllipse (static_cast<int>(cx - r), static_cast<int>(cy - r), static_cast<int>(r * 2), static_cast<int>(r * 2));

    // Circle border
    g.setColour (juce::Colour (0xFF404060));
    g.drawEllipse (static_cast<int>(cx - r), static_cast<int>(cy - r), static_cast<int>(r * 2), static_cast<int>(r * 2), 1.0f);

    // Axes
    g.setColour (juce::Colour (0xFF303050));
    g.drawLine (cx - r, cy, cx + r, cy, 0.5f);
    g.drawLine (cx, cy - r, cx, cy + r, 0.5f);

    // Center dot (correlation + stereo width)
    if (isFiniteVal (m_correlation.load()) && isFiniteVal (m_stereoWidth.load())) {
        float corr = m_correlation.load();
        float width = m_stereoWidth.load();
        float dotX = cx + corr * r * 0.5f;
        float dotY = cy - width * r * 0.5f;

        g.setColour (juce::Colour (0xFF00cc88));
        g.fillEllipse (static_cast<int>(dotX - 3), static_cast<int>(dotY - 3), 6, 6);
    }

    // Labels
    g.setColour (juce::Colour (0xFF888888));
    g.setFont (9.0f);
    g.drawText ("M", cx, cy - r - 8, 12, 12, juce::Justification::centred);
    g.drawText ("-1", static_cast<int>(cx - r) - 12, static_cast<int>(cy - 4), 12, 12, juce::Justification::right);
    g.drawText ("+1", static_cast<int>(cx + r) + 2, static_cast<int>(cy - 4), 12, 12, juce::Justification::left);
}

void MasterMeterEditor::drawSpectrum (juce::Graphics& g, float x, float y, float w, float h)
{
    g.setColour (juce::Colour (0xFF222233));
    g.fillRect (static_cast<int>(x), static_cast<int>(y), static_cast<int>(w), static_cast<int>(h));

    float logMin = std::log10 (20.0f);
    float logMax = std::log10 (20000.0f);
    float maxMag = 0.0f;

    for (int i = 0; i < 512; i++) {
        float v = m_spectrum[i].load();
        if (isFiniteVal (v) && v > maxMag) maxMag = v;
    }

    int bars = static_cast<int> (w);
    for (int i = 0; i < bars; i++) {
        float freq = std::pow (10.0f, logMin + (logMax - logMin) * static_cast<float> (i) / bars);
        float binSize = m_processor.getSampleRate() / 1024.0f;
        int bin = static_cast<int> (freq / binSize);
        if (bin < 1) bin = 1;
        if (bin > 511) bin = 511;

        float mag = m_spectrum[bin].load();
        if (isFiniteVal (mag) && mag > 0 && maxMag > 0.0001f) {
            float norm = mag / maxMag;
            float barH = norm * h * 0.9f;

            juce::Colour col;
            if (norm < 0.5f)
                col = juce::Colour (0x6600cc88);
            else if (norm < 0.75f)
                col = juce::Colour (0xFFffaa00);
            else
                col = juce::Colour (0xFFff3333);

            g.setColour (col);
            g.fillRect (static_cast<int>(x) + i, static_cast<int>(y + h) - static_cast<int>(barH), 1, static_cast<int>(barH));
        }
    }

    // Labels
    g.setColour (juce::Colour (0xFF888888));
    g.setFont (9.0f);
    g.drawText ("20 Hz", static_cast<int>(x + 2), static_cast<int>(y), 30, 12, juce::Justification::left);
    g.drawText ("20 kHz", static_cast<int>(x + w) - 32, static_cast<int>(y), 32, 12, juce::Justification::right);
}

void MasterMeterEditor::drawTonalBars (juce::Graphics& g, float x, float y, float w, float h)
{
    struct BandInfo { const char* label; };
    BandInfo bands[4] = { {"Low"}, {"Mid"}, {"High"}, {"Brigh"} };

    for (int i = 0; i < 4; i++) {
        float db = m_tonalBalance[i].load();
        float cy = static_cast<float> (static_cast<int>(y) + i * static_cast<int>(h / 4) + static_cast<int>(h * 0.06f));
        float barH = h * 0.13f;

        // Label
        g.setColour (juce::Colour (0xFF888888));
        g.setFont (10.0f);
        g.drawText (bands[i].label, static_cast<int>(x), static_cast<int>(cy - barH * 0.3f),
                    static_cast<int>(w * 0.2f), static_cast<int>(barH), juce::Justification::right);

        // Value
        g.setColour (juce::Colour (0xFFcccccc));
        g.drawText (isFiniteVal (db) ? juce::String (static_cast<int> (db)) + " dB" : "---",
                    static_cast<int>(x + w * 0.22f), static_cast<int>(cy - barH * 0.3f),
                    static_cast<int>(w * 0.15f), static_cast<int>(barH), juce::Justification::left);

        // Bar background
        float barX = x + w * 0.4f;
        float barW = w * 0.55f;
        g.setColour (juce::Colour (0xFF2a2a3e));
        g.fillRect (static_cast<int>(barX), static_cast<int>(cy), static_cast<int>(barW), static_cast<int>(barH));

        // Bar fill
        if (isFiniteVal (db)) {
            float fillW = barW * std::max (0.0f, std::min (1.0f, (db + 60.0f) / 60.0f));
            bool inRange = m_processor.getMeasurements().tonalInRange[i];
            juce::Colour col = inRange ? juce::Colour (0xFF00cc88) : juce::Colour (0xFFff3333);
            g.setColour (col);
            g.fillRect (static_cast<int>(barX), static_cast<int>(cy), static_cast<int>(fillW), static_cast<int>(barH));
        }
    }
}

// ─── Resized (Layout) ──────────────────────────────────────

void MasterMeterEditor::resized()
{
    auto b = getLocalBounds();
    const int controlBarHeight = 35;
    auto controlBar = b.removeFromBottom (controlBarHeight);
    auto mainArea = b.reduced (10);

    // Calculate button widths based on available space
    int numButtons = 5; // 3 view + 1 reset + 1 autoReset
    float btnAreaWidth = static_cast<float> (controlBar.getWidth() - 20);
    float btnW = btnAreaWidth / static_cast<float> (numButtons);

    int x = static_cast<int> (b.getX() + 10);
    int btnY = controlBar.getY();
    int btnH = controlBar.getHeight();

    m_viewButtons[0].setBounds (x, btnY, static_cast<int> (btnW * 1.2f), btnH);
    x += static_cast<int> (btnW * 1.2f) + 5;
    m_viewButtons[1].setBounds (x, btnY, static_cast<int> (btnW * 1.2f), btnH);
    x += static_cast<int> (btnW * 1.2f) + 5;
    m_viewButtons[2].setBounds (x, btnY, static_cast<int> (btnW * 1.2f), btnH);
    x += static_cast<int> (btnW * 1.2f) + 5;

    m_resetButton.setBounds (x, btnY, static_cast<int> (btnW * 0.8f), btnH);
    x += static_cast<int> (btnW * 0.8f) + 5;

    m_autoResetBox.setBounds (x, btnY, static_cast<int> (btnW * 1.8f), btnH);
}
