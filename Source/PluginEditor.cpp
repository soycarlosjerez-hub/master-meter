#include "PluginEditor.h"
#include <cmath>
#include <algorithm>

using namespace juce;

MasterMeterEditor::MasterMeterEditor (MasterMeterAudioProcessor& p)
    : AudioProcessorEditor (&p), m_processor (p)
{
    m_apvts = &m_processor.getAPVTS();

    setOpaque (true);

    // Reset button
    m_resetButton.proc = &m_processor;
    addAndMakeVisible (m_resetButton);

    // View buttons
    const char* viewNames[] = { "Mín", "Estándar", "Precisión" };
    for (int i = 0; i < 3; i++) {
        m_viewButtons[i].editor = this;
        m_viewButtons[i].viewIndex = i;
        m_viewButtons[i].setButtonText (viewNames[i]);
        m_viewButtons[i].setToggleState (i == 1, sendNotification);
        addAndMakeVisible (m_viewButtons[i]);
    }

    // Auto-reset checkbox
    m_autoResetBox.setButtonText ("Auto reset");
    m_autoResetBox.setClickingTogglesState (true);
    m_autoResetBox.setToggleState (true, sendNotification);
    addAndMakeVisible (m_autoResetBox);

    // Connect auto-reset checkbox to processor
    m_autoResetBox.onClick = [this] {
        m_processor.setAutomatedReset (m_autoResetBox.getToggleState());
    };

    // Start timer at 30 Hz
    startTimer (33);

    // Default size: Standard view
    setSize (520, 420);
}

MasterMeterEditor::~MasterMeterEditor()
{
    stopTimer();
}

void MasterMeterEditor::setView (int viewIndex)
{
    m_view = viewIndex;

    for (int i = 0; i < 3; i++) {
        m_viewButtons[i].setToggleState (i == viewIndex, sendNotification);
    }

    switch (viewIndex) {
        case 0:  setSize (220, 90);  break;
        case 1:  setSize (520, 420); break;
        case 2:  setSize (520, 540); break;
    }
}

void MasterMeterEditor::timerCallback()
{
    auto& meas = m_processor.getMeasurements();

    if (meas.hasAudio) {
        m_shortTermLUFS.setTarget (static_cast<float> (meas.shortTermLUFS));
        m_integratedLUFS.setTarget (static_cast<float> (meas.integratedLUFS));
        m_momentaryLUFS.setTarget (static_cast<float> (meas.momentaryLUFS));
        m_samplePeak.setTarget (static_cast<float> (meas.samplePeak));
        m_truePeak.setTarget (static_cast<float> (meas.truePeak));
        m_correlation.setTarget (static_cast<float> (meas.correlation));
        m_stereoWidth.setTarget (static_cast<float> (meas.stereoWidth));

        for (int i = 0; i < 4; i++)
            m_tonalBalance[i].setTarget (static_cast<float> (meas.tonalBalance[i]));

        for (int i = 0; i < 512 && i < meas.spectrum.size(); i++)
            m_spectrum[i].setTarget (static_cast<float> (meas.spectrum[i]));
    }

    // Parameters
    m_targetLUFS = m_apvts->getRawParameterValue ("targetLUFS")->load();
    m_toleranceLU = m_apvts->getRawParameterValue ("toleranceLU")->load();
    m_tpLimitDBTP = m_apvts->getRawParameterValue ("tpLimitdBTP")->load();
    m_presetIndex = static_cast<int> (m_apvts->getRawParameterValue ("preset")->load());

    // Smoothed values
    m_shortTermLUFS.update();
    m_integratedLUFS.update();
    m_momentaryLUFS.update();
    m_samplePeak.update();
    m_truePeak.update();
    m_correlation.update();
    m_stereoWidth.update();
    for (int i = 0; i < 4; i++) m_tonalBalance[i].update();
    for (int i = 0; i < 512; i++) m_spectrum[i].update();

    repaint();
}

// ─── Color helpers ────────────────────────────────────────────

juce::Colour MasterMeterEditor::getLufsColor (float lufs, float target, float tol)
{
    if (lufs < -90.0f || std::isnan (lufs) || std::isinf (lufs))
        return juce::Colour (0xFF555577);
    if (lufs >= target - tol && lufs <= target + tol)
        return juce::Colour (0xFF00cc88);    // verde
    if (lufs < target - tol)
        return juce::Colour (0xFFffaa00);    // amarillo
    return juce::Colour (0xFFff3333);        // rojo
}

juce::Colour MasterMeterEditor::getTonalColor (float db, bool inRange)
{
    if (db < -90.0f || std::isnan (db))
        return juce::Colour (0xFF555577);
    return inRange ? juce::Colour (0xFF00cc88) : juce::Colour (0xFFff3333);
}

static String lufsToString (float lufs)
{
    if (lufs < -90.0f || std::isnan (lufs) || std::isinf (lufs))
        return "--.-";
    return String (lufs, 1);
}

static String peakDbToString (float peakDb)
{
    if (peakDb < -90.0f || std::isnan (peakDb) || std::isinf (peakDb))
        return "-inf";
    return String (peakDb, 1);
}

// ─── Draw helpers ────────────────────────────────────────────

void MasterMeterEditor::drawLufsBar (juce::Graphics& g, float x, float y, float w, float h)
{
    float dbMin = -60.0f, dbMax = 0.0f;
    auto dbToX = [x, w, dbMin, dbMax] (float db) {
        return x + w * (db - dbMin) / (dbMax - dbMin);
    };

    float st = m_shortTermLUFS.get();
    float integr = m_integratedLUFS.get();

    // Target zone
    float tzL = dbToX (m_targetLUFS + m_toleranceLU);
    float tzR = dbToX (m_targetLUFS - m_toleranceLU);
    g.setColour (juce::Colour (0x4400cc88));
    g.fillRect (std::min (tzL, tzR), y, std::abs (tzR - tzL), h);

    // Target line
    g.setColour (juce::Colour (0x8800cc88));
    g.fillRect (dbToX (m_targetLUFS), y, 1.5f, h);

    // Markers
    g.setColour (juce::Colour (0x88ff3333));
    g.fillRect (dbToX (m_targetLUFS + m_toleranceLU) - 0.5f, y, 1.0f, h);
    g.fillRect (dbToX (m_targetLUFS - m_toleranceLU) - 0.5f, y, 1.0f, h);

    // ST marker
    g.setColour (getLufsColor (st, m_targetLUFS, m_toleranceLU));
    g.fillRect (dbToX (st), y, 2.0f, h);

    // INT marker
    g.setColour (juce::Colour (0x886699ff));
    g.fillRect (dbToX (integr), y, 2.0f, h);

    // Scale labels
    g.setColour (juce::Colour (0x888888));
    g.setFont (h * 0.18f);
    g.drawText ("-60", x, y + h * 0.75f, w * 0.15f, h * 0.25f, juce::Justification::left);
    g.drawText ("-30", x + w * 0.5f, y + h * 0.75f, w * 0.15f, h * 0.25f, juce::Justification::centred);
    g.drawText ("0 dB", x + w * 0.85f, y + h * 0.75f, w * 0.1f, h * 0.25f, juce::Justification::right);
}

void MasterMeterEditor::drawPeakMeter (juce::Graphics& g, float x, float y, float w, float h)
{
    float spDb = m_samplePeak.get() > 0.0001f ? 20.0f * std::log10 (m_samplePeak.get()) : -100.0f;
    float tpDb = m_truePeak.get() > 0.0001f ? 20.0f * std::log10 (m_truePeak.get()) : -100.0f;

    float tpMin = -60.0f, tpMax = 0.0f;
    auto dbToY = [y, h, tpMin, tpMax] (float db) {
        return y + h * (tpMax - db) / (tpMax - tpMin);
    };

    g.setColour (juce::Colour (0xFF00cc88));
    g.fillRect (x, dbToY (spDb), w, 1.5f);

    g.setColour (juce::Colour (0xFFffaa00));
    g.fillRect (x, dbToY (tpDb), w, 1.5f);

    // TP limit
    g.setColour (juce::Colour (0xFFff3333));
    g.fillRect (x, dbToY (m_tpLimitDBTP), w, 1.0f);

    g.setColour (juce::Colour (0x888888));
    g.setFont (h * 0.12f);
    g.drawText ("-60", x + w - 22, y, 22, h * 0.15f, juce::Justification::right);
    g.drawText ("0", x + w - 22, y + h * 0.8f, 22, h * 0.15f, juce::Justification::right);

    g.setColour (juce::Colour (0xcccccc));
    g.setFont (h * 0.2f);
    g.drawText (peakDbToString (spDb), x + 2, y + h * 0.3f, w - 4, h * 0.2f, juce::Justification::left);
    g.setColour (m_processor.getMeasurements().tpAlert ? juce::Colour (0xFFff3333) : juce::Colour (0xFFffaa00));
    g.drawText (peakDbToString (tpDb), x + 2, y + h * 0.55f, w - 4, h * 0.2f, juce::Justification::left);
}

void MasterMeterEditor::drawVectorscope (juce::Graphics& g, float x, float y, float w, float h)
{
    float cx = x + w * 0.5f;
    float cy = y + h * 0.5f;
    float r = std::min (w, h) * 0.35f;

    g.setColour (juce::Colour (0x222233));
    g.fillEllipse (cx - r, cy - r, r * 2, r * 2);

    g.setColour (juce::Colour (0x404060));
    g.drawEllipse (cx - r, cy - r, r * 2, r * 2, 1.0f);
    g.setColour (juce::Colour (0x303050));
    g.drawLine (cx - r, cy, cx + r, cy, 0.5f);
    g.drawLine (cx, cy - r, cx, cy + r, 0.5f);

    float corr = m_correlation.get();
    float width = m_stereoWidth.get();

    float dotX = cx + corr * r * 0.5f;
    float dotY = cy - width * r * 0.5f;

    g.setColour (juce::Colour (0xFF00cc88));
    g.fillEllipse (dotX - 3, dotY - 3, 6, 6);

    g.setColour (juce::Colour (0x888888));
    g.setFont (h * 0.1f);
    g.drawText ("M", cx, cy - r - 8, 12, h * 0.1f, juce::Justification::centred);
    g.drawText ("-1", cx - r - 12, cy - 4, 12, h * 0.1f, juce::Justification::right);
    g.drawText ("+1", cx + r + 2, cy - 4, 12, h * 0.1f, juce::Justification::left);
}

void MasterMeterEditor::drawSpectrum (juce::Graphics& g, float x, float y, float w, float h)
{
    g.setColour (juce::Colour (0xFF1a1a2e));
    g.fillRect (x, y, w, h);

    float logMin = std::log10 (20.0f);
    float logMax = std::log10 (20000.0f);

    // Find max magnitude
    float maxMag = 0.0f;
    for (int i = 0; i < 512; i++)
        if (m_spectrum[i].get() > maxMag) maxMag = m_spectrum[i].get();

    int bars = static_cast<int> (w);
    for (int i = 0; i < bars; i++) {
        float freq = std::pow (10.0f, logMin + (logMax - logMin) * static_cast<float> (i) / bars);
        float binSize = m_processor.getSampleRate() / 1024.0f;
        int bin = static_cast<int> (freq / binSize);
        if (bin < 1) bin = 1;
        if (bin > 511) bin = 511;

        float mag = m_spectrum[bin].get();
        if (mag > 0 && maxMag > 0.0001f) {
            float norm = mag / maxMag;
            float barH = norm * h * 0.9f;

            juce::Colour col;
            if (norm < 0.5f) col = juce::Colour (0x6600cc88);
            else if (norm < 0.75f) col = juce::Colour (0xFFffaa00);
            else col = juce::Colour (0xFFff3333);

            g.setColour (col);
            g.fillRect (x + i, y + h - barH, 1.0f, barH);
        }
    }

    // Labels + band markers
    struct FreqLabel { float freq; const char* text; };
    FreqLabel labels[] = { {250, "250"}, {2000, "2k"}, {6000, "6k"} };
    g.setColour (juce::Colour (0x404060));
    for (auto& fl : labels) {
        float fx = x + w * (std::log10 (fl.freq) - logMin) / (logMax - logMin);
        g.fillRect (fx, y, 1.0f, h);
    }

    g.setColour (juce::Colour (0x888888));
    g.setFont (h * 0.2f);
    g.drawText ("20 Hz", x + 2, y, 30, h * 0.2f, juce::Justification::left);
    g.drawText ("20 kHz", x + w - 32, y, 32, h * 0.2f, juce::Justification::right);
}

void MasterMeterEditor::drawTonalBars (juce::Graphics& g, float x, float y, float w, float h)
{
    const char* labels[] = { "Graves", "Medios", "Altos", "Brillo" };

    for (int i = 0; i < 4; i++) {
        float db = m_tonalBalance[i].get();
        bool inRange = m_processor.getMeasurements().tonalInRange[i];

        float cy = y + i * h * 0.25f + h * 0.06f;
        float barH = h * 0.13f;

        g.setColour (juce::Colour (0x888888));
        g.setFont (h * 0.14f);
        g.drawText (labels[i], x, cy - barH * 0.3f, w * 0.2f, barH, juce::Justification::right);

        g.setColour (juce::Colour (0xcccccc));
        g.drawText (db < -90.0f ? "---" : String (static_cast<int> (db)) + " dB",
                    x + w * 0.22f, cy - barH * 0.3f, w * 0.15f, barH, juce::Justification::left);

        float barX = x + w * 0.4f;
        float barW = w * 0.55f;

        g.setColour (juce::Colour (0xFF2a2a3e));
        g.fillRect (barX, cy, barW, barH);

        float fillW = barW * std::max (0.0f, std::min (1.0f, (db + 60.0f) / 60.0f));
        g.setColour (getTonalColor (db, inRange));
        g.fillRect (barX, cy, fillW, barH);
    }
}

// ─── paint: Minimal ─────────────────────────────────────────

void MasterMeterEditor::paintMinimal (juce::Graphics& g)
{
    float pad = 6.0f;
    auto r = getLocalBounds().toFloat().reduced (pad);
    float rowH = r.getHeight() / 3.5f;

    g.setColour (juce::Colour (0xcccccc));
    g.setFont (rowH * 0.4f);

    g.drawText ("ST: " + lufsToString (m_shortTermLUFS.get()) + " LU",
                r.removeFromTop (rowH), juce::Justification::left);
    g.drawText ("INT: " + lufsToString (m_integratedLUFS.get()) + " LU",
                r.removeFromTop (rowH), juce::Justification::left);

    float tpDb = m_truePeak.get() > 0.0001f ? 20.0f * std::log10 (m_truePeak.get()) : -100.0f;
    r.removeFromTop (rowH);
    g.drawText ("TP: " + peakDbToString (tpDb) + "   Corr: " +
                String (m_correlation.get(), 3),
                r, juce::Justification::left);
}

// ─── paint: Standard ────────────────────────────────────────

void MasterMeterEditor::paintStandard (juce::Graphics& g)
{
    auto mainArea = getLocalBounds().reduced (8);

    // Title
    g.setColour (juce::Colour (0xcccccc));
    g.setFont (14.0f);
    g.drawText ("MasterMeter", mainArea.removeFromTop (22), juce::Justification::left);

    // Alert bar
    auto& meas = m_processor.getMeasurements();
    if (meas.alertMessage.isNotEmpty()) {
        g.setColour (meas.tpAlert ? juce::Colour (0x55ff3333) : juce::Colour (0x55ffaa00));
        mainArea.removeFromTop (16);
        g.fillRect (mainArea);
        g.setColour (juce::Colour (0xFFFFFFFF));
        g.setFont (10.0f);
        g.drawText (meas.alertMessage, mainArea, juce::Justification::left);
        mainArea = getLocalBounds().reduced (8);
    }

    mainArea.removeFromTop (26);

    float panelW = mainArea.getWidth() * 0.6f;
    float panelH = mainArea.getHeight() * 0.35f;

    // LUFS
    {
        auto r = mainArea.removeFromLeft (panelW);
        g.setColour (juce::Colour (0xFF2a2a3e)); g.fillRect (r);
        g.setColour (juce::Colour (0xFF404060)); g.drawRect (r, 1.0f);
        g.setColour (juce::Colour (0x888888)); g.setFont (11.0f);
        g.drawText ("LUFS", r.removeFromTop (14), juce::Justification::left);
        drawLufsBar (g, r.getX(), r.getY(), r.getWidth(), r.getHeight());
    }

    // Pico / True Peak
    {
        auto r = mainArea.removeFromLeft (mainArea.getWidth() * 0.2f);
        g.setColour (juce::Colour (0xFF2a2a3e)); g.fillRect (r);
        g.setColour (juce::Colour (0xFF404060)); g.drawRect (r, 1.0f);
        g.setColour (juce::Colour (0x888888)); g.setFont (11.0f);
        g.drawText ("Pico / TP", r.removeFromTop (14), juce::Justification::left);
        r.removeFromTop (4);
        drawPeakMeter (g, r.getX(), r.getY(), r.getWidth(), r.getHeight());
    }

    // Stereo
    {
        auto r = mainArea.removeFromLeft (mainArea.getWidth() * 0.18f);
        g.setColour (juce::Colour (0xFF2a2a3e)); g.fillRect (r);
        g.setColour (juce::Colour (0xFF404060)); g.drawRect (r, 1.0f);
        g.setColour (juce::Colour (0x888888)); g.setFont (11.0f);
        g.drawText ("Stereo", r.removeFromTop (14), juce::Justification::left);
        r.removeFromTop (4);
        drawVectorscope (g, r.getX(), r.getY(), r.getWidth(), r.getHeight());
    }

    // Balance Tonal
    {
        auto r = mainArea.removeFromTop (mainArea.getHeight() * 0.4f);
        g.setColour (juce::Colour (0xFF2a2a3e)); g.fillRect (r);
        g.setColour (juce::Colour (0xFF404060)); g.drawRect (r, 1.0f);
        g.setColour (juce::Colour (0x888888)); g.setFont (11.0f);
        g.drawText ("Balance Tonal", r.removeFromTop (14), juce::Justification::left);
        r.removeFromTop (4);
        drawTonalBars (g, r.getX(), r.getY(), r.getWidth(), r.getHeight());
    }
}

// ─── paint: Precision ──────────────────────────────────────

void MasterMeterEditor::paintPrecision (juce::Graphics& g)
{
    paintStandard (g);

    auto mainArea = getLocalBounds().reduced (8);
    mainArea.removeFromTop (22);

    auto& meas = m_processor.getMeasurements();
    if (meas.alertMessage.isNotEmpty()) {
        g.setColour (meas.tpAlert ? juce::Colour (0x55ff3333) : juce::Colour (0x55ffaa00));
        g.fillRect (mainArea.removeFromTop (16));
        mainArea = getLocalBounds().reduced (8);
    }

    mainArea.removeFromTop (26);

    // Spectrum
    {
        auto r = mainArea;
        r = r.withHeight (100);
        g.setColour (juce::Colour (0xFF2a2a3e)); g.fillRect (r);
        g.setColour (juce::Colour (0xFF404060)); g.drawRect (r, 1.0f);
        g.setColour (juce::Colour (0x888888)); g.setFont (11.0f);
        g.drawText ("Espectro", r.removeFromTop (14), juce::Justification::left);
        r.removeFromTop (2);
        drawSpectrum (g, r.getX(), r.getY(), r.getWidth(), r.getHeight());
    }
}

void MasterMeterEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xFF1a1a2e));

    switch (m_view) {
        case 0:  paintMinimal (g);  break;
        case 1:  paintStandard (g); break;
        case 2:  paintPrecision (g); break;
    }
}

void MasterMeterEditor::resized()
{
    // ── Control bar at the very bottom (buttons + auto-reset) ──
    auto b = getLocalBounds();
    const int controlBarHeight = 30;
    auto controlBar = b.withHeight (controlBarHeight).withTrimmedTop (b.getHeight() - controlBarHeight);

    float btnW = 60.0f, btnGap = 5.0f;
    float totalBtnW = 3.0f * btnW + 2.0f * btnGap;
    float startX = static_cast<float> (controlBar.getX()) + (controlBar.getWidth() - totalBtnW) * 0.5f;

    for (int i = 0; i < 3; i++) {
        m_viewButtons[i].setBounds (static_cast<int> (startX) + i * static_cast<int> (btnW + btnGap),
                                    controlBar.getY(),
                                    static_cast<int> (btnW),
                                    controlBar.getHeight());
    }

    int resetBtnX = static_cast<int> (startX + 3.0f * btnW + 3.0f * btnGap);
    m_resetButton.setBounds (resetBtnX, controlBar.getY(), 24, controlBar.getHeight());
    m_autoResetBox.setBounds (resetBtnX + 28, controlBar.getY(), 100, controlBar.getHeight());
}
