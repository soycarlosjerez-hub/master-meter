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

    // Reset Button
    m_resetButton.setButtonText ("Reset");
    m_resetButton.onClick = [this] { m_processor.resetMeasurements(); };
    
    // View Buttons (Texto limpio para evitar fallos de codificación en FL)
    const char* viewNames[] = { "Min", "Estnd", "Prec" };
    for (int i = 0; i < 3; i++) {
        m_viewButtons[i].setButtonText (viewNames[i]);
        m_viewButtons[i].setClickingTogglesState (true);
        m_viewButtons[i].setToggleState (i == m_view.load(), sendNotification);
        m_viewButtons[i].onClick = [this, i] { setView (i); };
    }

    // Auto-reset Box with ButtonAttachment (Seguro para hilos)
    m_autoResetBox.setButtonText ("Auto Rst");
    m_autoResetAttachment = std::make_unique<juce::Button::ButtonAttachment> 
        (*m_apvts, "autoReset", m_autoResetBox);

    startTimer (33); // 30 FPS
    setView (m_view.load());
}

MasterMeterEditor::~MasterMeterEditor()
{
    stopTimer();
}

void MasterMeterEditor::setView (int viewIndex)
{
    m_view.store (viewIndex); // Thread-safe update

    for (int i = 0; i < 3; i++)
        m_viewButtons[i].setToggleState (i == viewIndex, sendNotification);

    switch (viewIndex) {
        case 0:  setSize (240, 100);  break;
        case 1:  setSize (600, 450);  break;
        case 2:  setSize (600, 550);  break;
    }
    resized(); // Trigger layout calculation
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

// ─── Layout System ──────────────────────────────────────────

void MasterMeterEditor::resized()
{
    m_layout = juce::FlexBox();
    m_layout.gap = Point<float> (10.0f, 10.0f);

    auto b = getLocalBounds();

    switch (m_view.load()) {
        case 0: { // Minimal
            m_layout.flexItemAlign = FlexBox::AlignItems::center;
            m_layout.justifyContent = FlexBox::JustifyContent::center;
            m_layout.items.add (FlexItem (m_viewButtons[0]).withWidth (70));
            m_layout.items.add (FlexItem (m_viewButtons[1]).withWidth (70));
            m_layout.items.add (FlexItem (m_viewButtons[2]).withWidth (70));
            m_layout.items.add (FlexItem (m_resetButton).withWidth (70));
            break;
        }
        case 1: { // Standard
            auto panelW = (b.getWidth() - 20) * 0.33f;
            m_layout.flexDirection = FlexBox::Direction::column;
            auto topRow = FlexBox();
            topRow.flexDirection = FlexBox::Direction::row;
            topRow.items.add (FlexItem (m_viewButtons[0]).withHeight (30));
            topRow.items.add (FlexItem (m_viewButtons[1]).withHeight (30));
            topRow.items.add (FlexItem (m_viewButtons[2]).withHeight (30));
            topRow.items.add (FlexItem (m_resetButton).withHeight (30));
            topRow.items.add (FlexItem (m_autoResetBox).withHeight (30));
            m_layout.items.add (topRow);

            // Main content row
            auto contentRow = FlexBox();
            contentRow.flexDirection = FlexBox::Direction::row;
            contentRow.items.add (FlexItem (juce::Rectangle<float> {}).withWidth (panelW)); // LUFS
            contentRow.items.add (FlexItem (juce::Rectangle<float> {}).withWidth (panelW)); // Peak
            contentRow.items.add (FlexItem (juce::Rectangle<float> {}).withWidth (panelW)); // Stereo
            m_layout.items.add (contentRow);

            m_layout.items.add (FlexItem (juce::Rectangle<float> {}).withHeight (b.getHeight() * 0.4f)); // Tonal
            break;
        }
        case 2: { // Precision
            m_layout.flexDirection = FlexBox::Direction::column;
            auto topRow = FlexBox();
            topRow.flexDirection = FlexBox::Direction::row;
            topRow.items.add (FlexItem (m_viewButtons[0]).withHeight (30));
            topRow.items.add (FlexItem (m_viewButtons[1]).withHeight (30));
            topRow.items.add (FlexItem (m_viewButtons[2]).withHeight (30));
            topRow.items.add (FlexItem (m_resetButton).withHeight (30));
            topRow.items.add (FlexItem (m_autoResetBox).withHeight (30));
            m_layout.items.add (topRow);

            auto contentRow = FlexBox();
            contentRow.flexDirection = FlexBox::Direction::row;
            contentRow.items.add (FlexItem (juce::Rectangle<float> {}).withWidth (b.getWidth() * 0.6f));
            contentRow.items.add (FlexItem (juce::Rectangle<float> {}).withWidth (b.getWidth() * 0.4f));
            m_layout.items.add (contentRow);
            
            // Spectrum at bottom
            m_layout.items.add (FlexItem (juce::Rectangle<float> {}).withHeight (120));
            break;
        }
    }

    // We apply FlexBox to a virtual rectangle and use paint helpers to draw 
    // But actually, JUCE FlexBox is best used by applying it to a container Rectangle.
    // For a direct editor, let's manually set bounds based on layout logic below for simplicity and performance.
    
    // 3. Manual Layout (More robust for simple editors):
    auto controlBar = b.removeFromBottom (35);
    auto mainArea = b.reduced (10);
    
    float btnW = mainArea.getWidth() / 5.0f; // 3 buttons, reset, autoReset
    m_viewButtons[0].setBounds (10, controlBar.getY(), btnW, controlBar.getHeight());
    m_viewButtons[1].setBounds (10 + btnW + 5, controlBar.getY(), btnW, controlBar.getHeight());
    m_viewButtons[2].setBounds (10 + btnW * 2 + 10, controlBar.getY(), btnW, controlBar.getHeight());
    m_resetButton.setBounds (10 + btnW * 3 + 15, controlBar.getY(), btnW * 0.8f, controlBar.getHeight());
    m_autoResetBox.setBounds (mainArea.getX() + mainArea.getWidth() - 130, controlBar.getY(), 120, controlBar.getHeight());

    if (m_view.load() == 0) return;

    // Panels
    float panelW = mainArea.getWidth() * 0.30f;
    float panelH = mainArea.getHeight() * 0.40f;
    float startX = mainArea.getX();
    float startY = mainArea.getY();

    // LUFS
    drawPanel (*this, Rectangle<float> (startX, startY, panelW, panelH), "LUFS"); 
    // Peak
    drawPanel (*this, Rectangle<float> (startX + panelW + 10, startY, panelW, panelH), "PEAK");
    // Stereo
    drawPanel (*this, Rectangle<float> (startX + panelW * 2 + 20, startY, panelW, panelH), "STEREO");
    
    // Tonal (Bottom left)
    drawPanel (*this, Rectangle<float> (startX, startY + panelH + 10, panelW * 1.5f, panelH * 0.8f), "TONAL");
    
    // Spectrum (Precision)
    if (m_view.load() == 2) {
        drawPanel (*this, Rectangle<float> (startX + panelW * 1.5f + 10, startY + panelH + 10, panelW * 2.5f, 100), "SPECTRUM");
    }
}

void MasterMeterEditor::drawPanel (juce::Graphics& g, juce::Rectangle<float> r, const String& title)
{
    g.setColour (Colour (0xFF2a2a3e));
    g.fillRect (r);
    g.setColour (Colour (0xFF404060));
    g.drawRect (r, 1.0f);
    
    g.setColour (Colour (0xFFaaaaaa));
    g.setFont (12.0f);
    g.drawText (title, r.removeFromTop (20), Justification::left);
}

// ─── Paint ──────────────────────────────────────────────────

void MasterMeterEditor::paint (Graphics& g)
{
    g.fillAll (Colour (0xFF1a1a2e));

    auto v = m_view.load();
    if (v == 1) { // Standard
        drawLufsBar (g, 15, 50, 160, 80); // LUFS
        drawPeakMeter (g, 190, 50, 160, 80); // Peak
        drawVectorscope (g, 365, 50, 160, 80); // Stereo
        
        drawTonalBars (g, 15, 150, 250, 180); // Tonal
    } else if (v == 2) { // Precision
        drawLufsBar (g, 15, 50, 340, 80); 
        drawPeakMeter (g, 365, 50, 200, 80);
        
        drawTonalBars (g, 15, 150, 340, 180);
        drawSpectrum (g, 365, 150, 200, 100);
    } else { // Minimal
        auto r = getLocalBounds().toFloat();
        g.setColour (Colour (0xFFcccccc));
        g.setFont (14.0f);
        g.drawText ("ST: " + String (m_shortTermLUFS.load(), 1) + " LU", r.removeFromTop (20), Justification::left);
        g.drawText ("INT: " + String (m_integratedLUFS.load(), 1) + " LU", r.removeFromTop (20), Justification::left);
        g.drawText ("TP: " + String (m_truePeak.load(), 1) + " dB", r, Justification::left);
    }
}

// ─── Helpers ────────────────────────────────────────────────

static String safeStr (float v) {
    return std::isfinite (v) ? String (v, 1) : " ---";
}

static Colour getBarColour (float val, float threshold, bool above) {
    if (!std::isfinite (val)) return Colour (0xFF555555);
    if (above && val > threshold) return Colour (0xFFff3333); // Red
    return Colour (0xFF00cc88); // Green
}

void MasterMeterEditor::drawLufsBar (Graphics& g, float x, float y, float w, float h)
{
    float st = m_shortTermLUFS.load();
    float integr = m_integratedLUFS.load();
    float target = m_targetLUFS.load();
    float tol = m_toleranceLU.load();

    // Labels
    g.setColour (Colour (0xFF888888));
    g.setFont (10.0f);
    g.drawText ("-60", x, y + h - 12, 20, 12, Justification::right);
    g.drawText ("-30", x + w * 0.5f, y + h - 12, 20, 12, Justification::centred);
    g.drawText ("0", x + w - 15, y + h - 12, 15, 12, Justification::right);

    // Markers
    g.setColour (Colour (0xFFaaaaaa));
    g.fillRect (x, y + h - 2, w, 1);

    g.setColour (Colour (0x4400cc88));
    g.fillRect (x, y, w, h * 0.5f); // Target zone background
}

void MasterMeterEditor::drawPeakMeter (Graphics& g, float x, float y, float w, float h)
{
    // Vertical bar
    g.setColour (Colour (0xFF333344));
    g.fillRect (x + 10, y + 10, w - 20, h - 20);

    g.setColour (Colour (0xFF00cc88));
    g.fillRect (x + 12, y + 12, 4, h - 24); // Peak line
}

void MasterMeterEditor::drawVectorscope (Graphics& g, float x, float y, float w, float h)
{
    g.setColour (Colour (0xFF00cc88));
    g.fillEllipse (x + w/2 - 10, y + h/2 - 10, 20, 20);
    g.setColour (Colour (0xFF555555));
    g.drawEllipse (x + w/2 - 30, y + h/2 - 30, 60, 60, 1.0f);
}

void MasterMeterEditor::drawSpectrum (Graphics& g, float x, float y, float w, float h)
{
    g.setColour (Colour (0xFF333344));
    g.fillRect (x, y, w, h);
    g.setColour (Colour (0xFF00cc88));
    g.fillRect (x + 5, y + 5, w - 10, h - 10);
}

void MasterMeterEditor::drawTonalBars (Graphics& g, float x, float y, float w, float h)
{
    for (int i = 0; i < 4; i++) {
        float db = m_tonalBalance[i].load();
        String label = "";
        switch(i) {
            case 0: label = "Low"; break;
            case 1: label = "Mid"; break;
            case 2: label = "High"; break;
            case 3: label = "Brigh"; break;
        }
        
        g.setColour (Colour (0xFF888888));
        g.setFont (10.0f);
        g.drawText (label, x, y + i * (h/4), w * 0.2f, h/4, Justification::right);
        
        g.setColour (Colour (0xFF222222));
        g.fillRect (x + w * 0.25f, y + i * (h/4) + 2, w * 0.6f, h/4 - 4);
    }
}
