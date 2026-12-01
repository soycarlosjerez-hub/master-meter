#include "PluginEditor.h"
#include <cmath>
#include <algorithm>

using namespace juce;

MasterMeterEditor::MasterMeterEditor (MasterMeterAudioProcessor& p)
    : AudioProcessorEditor (&p), m_processor (p)
{
    m_apvts = &m_processor.getAPVTS();
    
    setOpaque (true);
    setSize (650, 480);

    // View Buttons
    const char* viewNames[] = { "MIN", "STD", "PREC" };
    for (int i = 0; i < 3; i++) {
        m_viewButtons[i].setButtonText (viewNames[i]);
        m_viewButtons[i].setClickingTogglesState (true);
        m_viewButtons[i].setToggleState (i == 1, sendNotification);
        m_viewButtons[i].setColour (juce::TextButton::buttonColourId, Colour (0xFF2a2a3e));
        m_viewButtons[i].setColour (juce::TextButton::textColourOffId, Colour (0xFFaaaaaa));
        m_viewButtons[i].setColour (juce::TextButton::buttonOnColourId, Colour (0xFF404060));
        m_viewButtons[i].setColour (juce::TextButton::textColourOnId, Colour (0xFFFFFFFF));
        
        int idx = i;
        m_viewButtons[i].onClick = [this, idx] { setView (idx); };
        addAndMakeVisible (m_viewButtons[i]);
    }

    // Reset Button
    m_resetButton.setButtonText ("RESET");
    m_resetButton.setColour (juce::TextButton::buttonColourId, Colour (0xFF2a2a3e));
    m_resetButton.setColour (juce::TextButton::buttonOnColourId, Colour (0xFFcc3333));
    m_resetButton.setColour (juce::TextButton::textColourOffId, Colour (0xFFcccccc));
    m_resetButton.setColour (juce::TextButton::textColourOnId, Colour (0xFFFFFFFF));
    m_resetButton.onClick = [this] { m_processor.resetMeasurements(); };
    addAndMakeVisible (m_resetButton);

    // Auto Reset Toggle
    m_autoResetBox.setButtonText ("AUTO RST");
    m_autoResetBox.setClickingTogglesState (true);
    m_autoResetBox.setToggleState (true, sendNotification);
    m_autoResetBox.onClick = [this] { m_processor.setAutomatedReset (m_autoResetBox.getToggleState()); };
    addAndMakeVisible (m_autoResetBox);

    startTimer (33);
}

MasterMeterEditor::~MasterMeterEditor()
{
    stopTimer();
}

void MasterMeterEditor::setView (int viewIndex)
{
    m_view = viewIndex;
    for (int i = 0; i < 3; i++)
        m_viewButtons[i].setToggleState (i == viewIndex, dontSendNotification);
    
    switch (viewIndex) {
        case 0:  setSize (280, 120);  break;
        case 1:  setSize (650, 480);  break;
        case 2:  setSize (650, 580);  break;
    }
    resized();
}

void MasterMeterEditor::timerCallback()
{
    m_targetLUFS = m_apvts->getRawParameterValue ("targetLUFS")->load();
    m_toleranceLU = m_apvts->getRawParameterValue ("toleranceLU")->load();
    m_tpLimitDBTP = m_apvts->getRawParameterValue ("tpLimitdBTP")->load();

    auto& meas = m_processor.getMeasurements();
    if (meas.hasAudio) {
        m_shortTermLUFS.store (static_cast<float> (meas.shortTermLUFS));
        m_integratedLUFS.store (static_cast<float> (meas.integratedLUFS));
        m_momentaryLUFS.store (static_cast<float> (meas.momentaryLUFS));
        m_samplePeak.store (static_cast<float> (meas.samplePeak));
        m_truePeak.store (static_cast<float> (meas.truePeak));
        m_correlation.store (static_cast<float> (meas.correlation));
        m_stereoWidth.store (static_cast<float> (meas.stereoWidth));

        for (int i = 0; i < 4; i++) {
            m_tonalBalance[i].store (static_cast<float> (meas.tonalBalance[i]));
            m_tonalInRange[i].store (meas.tonalInRange[i]);
        }

        for (int i = 0; i < 512 && i < static_cast<int> (meas.spectrum.size()); i++)
            m_spectrum[i].store (static_cast<float> (meas.spectrum[i]));
    }

    repaint();
}

static bool isSafe (float v) { return std::isfinite (v); }

void MasterMeterEditor::paint (juce::Graphics& g)
{
    g.fillAll (Colour (0xFF1a1a2e));

    auto v = m_view;

    if (v == 1) { // Standard
        drawPanel (g, 10, 50, 190, 180, "LUFS");
        drawLufsBar (g, 10, 75, 190, 140);

        drawPanel (g, 210, 50, 190, 180, "PEAK");
        drawPeakMeter (g, 210, 75, 190, 140);

        drawPanel (g, 410, 50, 180, 180, "STEREO");
        drawVectorscope (g, 410, 75, 180, 140);

        drawPanel (g, 10, 245, 580, 175, "BALANCE");
        drawTonalBars (g, 10, 260, 580, 145);

    } else if (v == 2) { // Precision
        drawPanel (g, 10, 50, 260, 180, "LUFS");
        drawLufsBar (g, 10, 75, 260, 140);

        drawPanel (g, 285, 50, 305, 180, "PEAK");
        drawPeakMeter (g, 285, 75, 305, 140);

        drawPanel (g, 10, 245, 580, 155, "BALANCE");
        drawTonalBars (g, 10, 260, 580, 135);

        drawPanel (g, 10, 415, 580, 90, "SPECTRUM");
        drawSpectrum (g, 10, 430, 580, 68);

    } else { // Minimal
        auto r = getLocalBounds().toFloat();
        g.setColour (Colour (0xFFcccccc));
        g.setFont (14.0f);
        g.drawText ("ST: " + String (m_shortTermLUFS.load(), 1) + " LU", r.removeFromTop (22), Justification::left);
        g.drawText ("INT: " + String (m_integratedLUFS.load(), 1) + " LU", r.removeFromTop (22), Justification::left);
        g.drawText ("TP: " + String (m_truePeak.load(), 1) + " dB", r, Justification::left);
    }
}

void MasterMeterEditor::drawPanel (juce::Graphics& g, int x, int y, int w, int h, const String& title)
{
    Rectangle<int> r (x, y, w, h);
    g.setColour (Colour (0xFF2a2a3e));
    g.fillRoundedRectangle (r.toFloat(), 5.0f);
    
    g.setColour (Colour (0xFF404060));
    g.drawRoundedRectangle (r.toFloat(), 5.0f, 1.0f);

    g.setColour (Colour (0xFFaaaaaa));
    g.setFont (12.0f);
    g.drawText (title, x + 10, y + 8, 100, 20, Justification::left);
}

void MasterMeterEditor::drawLufsBar (juce::Graphics& g, float x, float y, float w, float h)
{
    float st = m_shortTermLUFS.load();
    float target = m_targetLUFS;
    float tol = m_toleranceLU;

    g.setColour (Colour (0xFF222233));
    g.fillRect (static_cast<int>(x) + 5, static_cast<int>(y + h) - 14, static_cast<int>(w) - 10, 2);

    float dbMin = -60.0f, dbMax = 0.0f;
    auto dbToX = [x, w, dbMin, dbMax] (float db) {
        return x + w * (db - dbMin) / (dbMax - dbMin);
    };

    float tzL = dbToX (target + tol);
    float tzR = dbToX (target - tol);
    g.setColour (Colour (0x4400cc88));
    g.fillRect (static_cast<int>(std::min (tzL, tzR)), static_cast<int>(y + h) - 62, static_cast<int>(std::abs (tzR - tzL)), 40);

    g.setColour (Colour (0x8800cc88));
    g.fillRect (static_cast<int>(dbToX (target)), static_cast<int>(y + h) - 62, 2, 40);

    if (isSafe (st) && st > -60.0f && st < 0.0f) {
        Colour col;
        if (st >= target - tol && st <= target + tol)
            col = Colour (0xFF00cc88);
        else if (st < target - tol)
            col = Colour (0xFFffaa00);
        else
            col = Colour (0xFFff3333);
        g.setColour (col);
        g.fillRect (static_cast<int>(dbToX (st)), static_cast<int>(y + h) - 62, 2, 40);
    }

    g.setColour (Colour (0xFF888888));
    g.setFont (10.0f);
    g.drawText ("-60", static_cast<int>(x) + 2, static_cast<int>(y + h) - 14, 20, 12, Justification::right);
    g.drawText ("-30", static_cast<int>(x + w * 0.5f), static_cast<int>(y + h) - 14, 20, 12, Justification::centred);
    g.drawText ("0", static_cast<int>(x + w) - 15, static_cast<int>(y + h) - 14, 15, 12, Justification::right);
}

void MasterMeterEditor::drawPeakMeter (juce::Graphics& g, float x, float y, float w, float h)
{
    float sp = m_samplePeak.load();
    float tp = m_truePeak.load();

    g.setColour (Colour (0xFF333344));
    g.fillRect (static_cast<int>(x + 10), static_cast<int>(y + 10), static_cast<int>(w - 20), static_cast<int>(h - 20));

    g.setColour (Colour (0xFF666666));
    g.setFont (9.0f);
    g.drawText ("-60", static_cast<int>(x + w) - 22, static_cast<int>(y) + 10, 20, 10, Justification::right);
    g.drawText ("0", static_cast<int>(x + w) - 22, static_cast<int>(y + h) - 10, 20, 10, Justification::right);

    if (isSafe (sp)) {
        float dbSp = sp > 0.0001f ? 20.0f * std::log10 (sp) : -60.0f;
        if (dbSp > -60.0f && dbSp < 0.0f) {
            float py = static_cast<float> (static_cast<int>(y) + static_cast<int>(h) - static_cast<int> (h * (1.0f - (dbSp + 60.0f) / 60.0f)));
            g.setColour (Colour (0xFF00cc88));
            g.fillRect (static_cast<int>(x + 5), static_cast<int>(py), static_cast<int>(w - 10), 2);
        }
    }

    if (isSafe (tp)) {
        float dbTp = tp > 0.0001f ? 20.0f * std::log10 (tp) : -60.0f;
        if (dbTp > -60.0f && dbTp < 0.0f) {
            float py = static_cast<float> (static_cast<int>(y) + static_cast<int>(h) - static_cast<int> (h * (1.0f - (dbTp + 60.0f) / 60.0f)));
            g.setColour (Colour (0xFFffaa00));
            g.fillRect (static_cast<int>(x + 5), static_cast<int>(py), static_cast<int>(w - 10), 2);
        }
    }

    g.setColour (Colour (0xFFcccccc));
    g.setFont (13.0f);
    if (isSafe (sp) && sp > 0.0001f) g.drawText (String (20.0f * std::log10 (sp), 1), static_cast<int>(x + 5), static_cast<int>(y + 30), static_cast<int>(w - 10), 16, Justification::left);
    if (isSafe (tp) && tp > 0.0001f) { g.setColour (Colour (0xFFffaa00)); g.drawText (String (20.0f * std::log10 (tp), 1), static_cast<int>(x + 5), static_cast<int>(y + 50), static_cast<int>(w - 10), 16, Justification::left); }
}

void MasterMeterEditor::drawVectorscope (juce::Graphics& g, float x, float y, float w, float h)
{
    int cx = static_cast<int>(x) + static_cast<int>(w) / 2;
    int cy = static_cast<int>(y) + static_cast<int>(h) / 2;
    int r = std::min (w, h) / 2 * 7 / 10;

    g.setColour (Colour (0xFF222233));
    g.fillEllipse (cx - r, cy - r, r * 2, r * 2);

    g.setColour (Colour (0xFF404060));
    g.drawEllipse (cx - r, cy - r, r * 2, r * 2, 1.0f);

    g.setColour (Colour (0xFF303050));
    g.drawLine (cx - r, cy, cx + r, cy, 0.5f);
    g.drawLine (cx, cy - r, cx, cy + r, 0.5f);

    if (isSafe (m_correlation.load()) && isSafe (m_stereoWidth.load())) {
        float corr = m_correlation.load();
        float width = m_stereoWidth.load();
        int dotX = cx + static_cast<int>(corr * r * 0.5f);
        int dotY = cy - static_cast<int>(width * r * 0.5f);

        g.setColour (Colour (0xFF00cc88));
        g.fillEllipse (dotX - 3, dotY - 3, 6, 6);
    }

    g.setColour (Colour (0xFF888888));
    g.setFont (9.0f);
    g.drawText ("M", cx, cy - r - 8, 12, 12, Justification::centred);
    g.drawText ("-1", cx - r - 12, cy - 4, 12, 12, Justification::right);
    g.drawText ("+1", cx + r + 2, cy - 4, 12, 12, Justification::left);
}

void MasterMeterEditor::drawSpectrum (juce::Graphics& g, float x, float y, float w, float h)
{
    g.setColour (Colour (0xFF222233));
    g.fillRect (static_cast<int>(x), static_cast<int>(y), static_cast<int>(w), static_cast<int>(h));

    float logMin = std::log10 (20.0f);
    float logMax = std::log10 (20000.0f);
    float maxMag = 0.0f;

    for (int i = 0; i < 512; i++) {
        float v = m_spectrum[i].load();
        if (isSafe (v) && v > maxMag) maxMag = v;
    }

    int bars = static_cast<int> (w);
    for (int i = 0; i < bars; i++) {
        float freq = std::pow (10.0f, logMin + (logMax - logMin) * static_cast<float> (i) / bars);
        float binSize = m_processor.getSampleRate() / 1024.0f;
        int bin = static_cast<int> (freq / binSize);
        if (bin < 1) bin = 1;
        if (bin > 511) bin = 511;

        float mag = m_spectrum[bin].load();
        if (isSafe (mag) && mag > 0 && maxMag > 0.0001f) {
            float norm = mag / maxMag;
            int barH = static_cast<int>(norm * h * 0.9f);

            Colour col;
            if (norm < 0.5f)
                col = Colour (0x6600cc88);
            else if (norm < 0.75f)
                col = Colour (0xFFffaa00);
            else
                col = Colour (0xFFff3333);

            g.setColour (col);
            g.fillRect (static_cast<int>(x) + i, static_cast<int>(y + h) - barH, 1, barH);
        }
    }

    g.setColour (Colour (0xFF888888));
    g.setFont (9.0f);
    g.drawText ("20 Hz", static_cast<int>(x + 2), static_cast<int>(y), 30, 12, Justification::left);
    g.drawText ("20 kHz", static_cast<int>(x + w) - 32, static_cast<int>(y), 32, 12, Justification::right);
}

void MasterMeterEditor::drawTonalBars (juce::Graphics& g, float x, float y, float w, float h)
{
    struct BandInfo { const char* label; };
    BandInfo bands[4] = { {"LOW"}, {"MID"}, {"HI"}, {"BRIGH"} };

    for (int i = 0; i < 4; i++) {
        float db = m_tonalBalance[i].load();
        int cy = static_cast<int>(y) + i * (static_cast<int>(h) / 4) + static_cast<int>(h * 0.06f);
        int barH = static_cast<int>(h * 0.13f);

        g.setColour (Colour (0xFF888888));
        g.setFont (10.0f);
        g.drawText (bands[i].label, static_cast<int>(x), cy - barH / 2, static_cast<int>(w * 0.2f), barH, Justification::right);

        g.setColour (Colour (0xFFcccccc));
        g.drawText (isSafe (db) ? String (static_cast<int> (db)) + " dB" : "---", static_cast<int>(x + w * 0.22f), cy - barH / 2, static_cast<int>(w * 0.15f), barH, Justification::left);

        int barX = static_cast<int>(x + w * 0.4f);
        int barW = static_cast<int>(w * 0.55f);
        g.setColour (Colour (0xFF2a2a3e));
        g.fillRect (barX, cy, barW, barH);

        if (isSafe (db)) {
            int fillW = static_cast<int>(barW * std::max (0.0f, std::min (1.0f, (db + 60.0f) / 60.0f)));
            bool inRange = m_tonalInRange[i].load();
            g.setColour (inRange ? Colour (0xFF00cc88) : Colour (0xFFff3333));
            g.fillRect (barX, cy, fillW, barH);
        }
    }
}

void MasterMeterEditor::resized()
{
    auto b = getLocalBounds();
    if (b.getWidth() <= 0 || b.getHeight() <= 0) return;

    const int controlBarHeight = 35;
    auto controlBar = b.removeFromBottom (controlBarHeight);

    int numButtons = 5;
    int btnAreaWidth = controlBar.getWidth() - 20;
    int btnW = btnAreaWidth / numButtons;

    int x = static_cast<int> (b.getX()) + 10;
    int btnY = controlBar.getY();
    int btnH = controlBar.getHeight();

    m_viewButtons[0].setBounds (x, btnY, btnW * 12 / 10, btnH);
    x += btnW * 12 / 10 + 5;
    m_viewButtons[1].setBounds (x, btnY, btnW * 12 / 10, btnH);
    x += btnW * 12 / 10 + 5;
    m_viewButtons[2].setBounds (x, btnY, btnW * 12 / 10, btnH);
    x += btnW * 12 / 10 + 5;

    m_resetButton.setBounds (x, btnY, btnW * 8 / 10, btnH);
    x += btnW * 8 / 10 + 5;

    m_autoResetBox.setBounds (x, btnY, btnW * 18 / 10, btnH);
}
