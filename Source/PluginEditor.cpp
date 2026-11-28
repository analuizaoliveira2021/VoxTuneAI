#include "PluginEditor.h"
#include <cmath>

namespace
{
    const juce::Colour colBgDark   = juce::Colour::fromRGB(9, 11, 16);
    const juce::Colour colPanel    = juce::Colour::fromRGB(18, 23, 36);
    const juce::Colour colCard     = juce::Colour::fromRGB(24, 30, 46);
    const juce::Colour colBorder   = juce::Colour::fromRGBA(148, 163, 184, 48);
    const juce::Colour colCyan     = juce::Colour::fromRGB(0, 229, 255);
    const juce::Colour colViolet   = juce::Colour::fromRGB(139, 92, 246);
    const juce::Colour colAmber    = juce::Colour::fromRGB(245, 158, 11);
    const juce::Colour colEmerald  = juce::Colour::fromRGB(16, 185, 129);
    const juce::Colour colPink     = juce::Colour::fromRGB(236, 72, 153);

    juce::String midiToNoteName(float midi)
    {
        static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const int rounded = static_cast<int>(std::round(midi));
        const int pc = (rounded % 12 + 12) % 12;
        const int oct = (rounded / 12) - 1;
        return juce::String(names[pc]) + juce::String(oct);
    }
}

// =============================================================================
// CUSTOM MODERN LOOK AND FEEL
// =============================================================================
VoxTuneLookAndFeel::VoxTuneLookAndFeel()
{
    setColour(juce::ComboBox::backgroundColourId, juce::Colour::fromRGB(11, 15, 24));
    setColour(juce::ComboBox::outlineColourId, colBorder);
    setColour(juce::ComboBox::textColourId, colCyan);
    setColour(juce::PopupMenu::backgroundColourId, juce::Colour::fromRGB(14, 18, 28));
    setColour(juce::PopupMenu::textColourId, juce::Colours::white);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, colCyan.withAlpha(0.25f));
    setColour(juce::TextButton::buttonColourId, colCard);
    setColour(juce::TextButton::textColourOffId, juce::Colours::white);
}

void VoxTuneLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                                          float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                                          juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<int>(x, y, width, height).toFloat().reduced(6.0f);
    const float radius = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);
    const auto accent = slider.findColour(juce::Slider::rotarySliderFillColourId);

    // Arco de fundo
    juce::Path bgArc;
    bgArc.addCentredArc(centre.x, centre.y, radius, radius, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
    g.setColour(juce::Colour::fromRGB(30, 41, 59));
    g.strokePath(bgArc, juce::PathStrokeType(4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Arco de valor ativo
    juce::Path valArc;
    valArc.addCentredArc(centre.x, centre.y, radius, radius, 0.0f, rotaryStartAngle, angle, true);
    g.setColour(accent);
    g.strokePath(valArc, juce::PathStrokeType(4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Corpo metálico escuro do knob
    const float innerR = radius * 0.74f;
    juce::ColourGradient grad(juce::Colour::fromRGB(48, 58, 82), centre.x - innerR * 0.4f, centre.y - innerR * 0.4f,
                              juce::Colour::fromRGB(11, 15, 24), centre.x + innerR, centre.y + innerR, true);
    g.setGradientFill(grad);
    g.fillEllipse(centre.x - innerR, centre.y - innerR, innerR * 2.0f, innerR * 2.0f);

    g.setColour(juce::Colours::white.withAlpha(0.12f));
    g.drawEllipse(centre.x - innerR, centre.y - innerR, innerR * 2.0f, innerR * 2.0f, 1.0f);

    // Ponteiro indicador
    juce::Path pointer;
    pointer.addRoundedRectangle(-1.8f, -innerR * 0.85f, 3.6f, innerR * 0.58f, 1.5f);
    pointer.applyTransform(juce::AffineTransform::rotation(angle).translated(centre.x, centre.y));
    g.setColour(accent);
    g.fillPath(pointer);
}

void VoxTuneLookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& button,
                                          bool, bool)
{
    const auto bounds = button.getLocalBounds().toFloat().reduced(2.0f);
    const bool on = button.getToggleState();
    const auto accent = button.findColour(juce::ToggleButton::tickColourId);

    g.setColour(on ? accent.withAlpha(0.22f) : juce::Colour::fromRGB(14, 18, 28));
    g.fillRoundedRectangle(bounds, 6.0f);

    g.setColour(on ? accent : colBorder);
    g.drawRoundedRectangle(bounds, 6.0f, on ? 1.6f : 1.0f);

    g.setColour(on ? accent : juce::Colour::fromRGB(148, 163, 184));
    g.setFont(juce::FontOptions(11.5f, juce::Font::bold));
    g.drawFittedText(button.getButtonText(), button.getLocalBounds(), juce::Justification::centred, 1);
}

// =============================================================================
// PLUGIN EDITOR
// =============================================================================
VoxTuneAudioProcessorEditor::VoxTuneAudioProcessorEditor(VoxTuneAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    setLookAndFeel(&lnf);
    setSize(980, 620);

    pitchInHist.fill(69.0f);
    pitchOutHist.fill(69.0f);

    // Combos de Tom e Escala
    keyBox.addItemList({ "C (Do)", "C# / Db", "D (Re)", "D# / Eb", "E (Mi)", "F (Fa)",
                         "F# / Gb", "G (Sol)", "G# / Ab", "A (La)", "A# / Bb", "B (Si)" }, 1);
    scaleBox.addItemList({ "Maior", "Menor", "Cromatica", "Pent. Maior", "Pent. Menor" }, 1);
    addAndMakeVisible(keyBox);
    addAndMakeVisible(scaleBox);
    keyAttach   = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(p.apvts, "key", keyBox);
    scaleAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(p.apvts, "scale", scaleBox);

    autoKeyBtn.setColour(juce::TextButton::buttonColourId, colViolet.withAlpha(0.30f));
    autoKeyBtn.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
    autoKeyBtn.onClick = [this] { audioProcessor.runAutoKeyDetection(); };
    addAndMakeVisible(autoKeyBtn);

    bypassBtn.setColour(juce::ToggleButton::tickColourId, colAmber);
    addAndMakeVisible(bypassBtn);
    bypassAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.apvts, "bypass", bypassBtn);

    // 4 Knobs principais + Saída
    setupRotaryKnob(retuneSlider,     retuneLabel,     "Retune Speed", " ms", colCyan);
    setupRotaryKnob(humanizeSlider,   humanizeLabel,   "Humanize",     "%",   colViolet);
    setupRotaryKnob(formantSlider,    formantLabel,    "Formant",      " st", colAmber);
    setupRotaryKnob(mixSlider,        mixLabel,        "Dry / Wet",    "%",   colEmerald);
    setupRotaryKnob(outputGainSlider, outputGainLabel, "Saida",        " dB", colEmerald);

    retuneAttach   = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts, "retuneSpeed", retuneSlider);
    humanizeAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts, "humanize", humanizeSlider);
    formantAttach  = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts, "formant", formantSlider);
    mixAttach      = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts, "mix", mixSlider);
    outGainAttach  = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts, "outputGain", outputGainSlider);

    // Botões de Finalização 1-Clique
    auto setupMacro = [&](juce::TextButton& btn, juce::Colour c, int idx)
    {
        btn.setColour(juce::TextButton::buttonColourId, c.withAlpha(0.22f));
        btn.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
        btn.onClick = [this, idx] { audioProcessor.applyQuickMacro(idx); };
        addAndMakeVisible(btn);
    };
    setupMacro(macroPopBtn,      colCyan,    0);
    setupMacro(macroTrapBtn,     colViolet,  1);
    setupMacro(macroAcousticBtn, colAmber,   2);
    setupMacro(macroClearBtn,    juce::Colour::fromRGB(71, 85, 105), 3);

    // 7 Módulos do Rack de Finalização Vocal
    struct ModDef { const char* id; const char* name; juce::Colour col; };
    const std::array<ModDef, 7> defs {{
        { "comp",    "Compressor",   colCyan },
        { "deesser", "De-Esser",     juce::Colour::fromRGB(56, 189, 248) },
        { "air",     "Air / Brilho", juce::Colour::fromRGB(167, 139, 250) },
        { "warmth",  "Warmth",       colAmber },
        { "doubler", "Doubler",      colPink },
        { "delay",   "Delay",        colEmerald },
        { "reverb",  "Reverb",       juce::Colour::fromRGB(99, 102, 241) }
    }};

    for (size_t i = 0; i < defs.size(); ++i)
    {
        auto& ui = fxModules[i];
        ui.accent = defs[i].col;

        ui.title.setText(defs[i].name, juce::dontSendNotification);
        ui.title.setJustificationType(juce::Justification::centred);
        ui.title.setColour(juce::Label::textColourId, juce::Colours::white);
        ui.title.setFont(juce::FontOptions(12.5f, juce::Font::bold));
        addAndMakeVisible(ui.title);

        ui.toggle.setButtonText("ON / OFF");
        ui.toggle.setColour(juce::ToggleButton::tickColourId, defs[i].col);
        addAndMakeVisible(ui.toggle);

        ui.amount.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        ui.amount.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 56, 18);
        ui.amount.setTextValueSuffix("%");
        ui.amount.setColour(juce::Slider::rotarySliderFillColourId, defs[i].col);
        ui.amount.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        addAndMakeVisible(ui.amount);

        ui.toggleAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            p.apvts, juce::String(defs[i].id) + "On", ui.toggle);
        ui.amountAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
            p.apvts, juce::String(defs[i].id) + "Amt", ui.amount);
    }

    startTimerHz(30);
}

VoxTuneAudioProcessorEditor::~VoxTuneAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void VoxTuneAudioProcessorEditor::setupRotaryKnob(juce::Slider& slider, juce::Label& label,
                                                  const juce::String& name, const juce::String& suffix,
                                                  juce::Colour accent)
{
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 68, 18);
    slider.setTextValueSuffix(suffix);
    slider.setColour(juce::Slider::rotarySliderFillColourId, accent);
    slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    addAndMakeVisible(slider);

    label.setText(name, juce::dontSendNotification);
    label.setJustificationType(juce::Justification::centred);
    label.setColour(juce::Label::textColourId, juce::Colour::fromRGB(203, 213, 225));
    label.setFont(juce::FontOptions(12.0f, juce::Font::bold));
    addAndMakeVisible(label);
}

void VoxTuneAudioProcessorEditor::timerCallback()
{
    const float mIn  = audioProcessor.telemetryMidiIn.load();
    const float mOut = audioProcessor.telemetryMidiOut.load();

    pitchInHist[static_cast<size_t>(histIndex)]  = mIn;
    pitchOutHist[static_cast<size_t>(histIndex)] = mOut;
    histIndex = (histIndex + 1) % historyLen;

    smoothedInL  = smoothedInL  * 0.75f + audioProcessor.telemetryInL.load()  * 0.25f;
    smoothedInR  = smoothedInR  * 0.75f + audioProcessor.telemetryInR.load()  * 0.25f;
    smoothedOutL = smoothedOutL * 0.75f + audioProcessor.telemetryOutL.load() * 0.25f;
    smoothedOutR = smoothedOutR * 0.75f + audioProcessor.telemetryOutR.load() * 0.25f;

    repaint();
}

void VoxTuneAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(colBgDark);

    // Cabeçalho
    g.setColour(colPanel);
    g.fillRoundedRectangle(12.0f, 12.0f, static_cast<float>(getWidth() - 24), 52.0f, 10.0f);
    g.setColour(colBorder);
    g.drawRoundedRectangle(12.0f, 12.0f, static_cast<float>(getWidth() - 24), 52.0f, 10.0f, 1.0f);

    g.setColour(juce::Colours::white);
    g.setFont(juce::FontOptions(20.0f, juce::Font::bold));
    g.drawText("VOXTUNE", 26, 18, 100, 26, juce::Justification::centredLeft);
    g.setColour(colCyan);
    g.drawText("AI", 122, 18, 34, 26, juce::Justification::centredLeft);

    g.setColour(juce::Colour::fromRGB(148, 163, 184));
    g.setFont(juce::FontOptions(11.0f));
    g.drawText("Afinacao Inteligente & Finalizacao Vocal VST3", 26, 42, 300, 16, juce::Justification::centredLeft);

    // Painel Esquerdo (Tom & Escala), Central (Monitor) e Direito (Macros)
    auto drawPanel = [&](juce::Rectangle<float> r, const juce::String& title)
    {
        g.setColour(colPanel);
        g.fillRoundedRectangle(r, 12.0f);
        g.setColour(colBorder);
        g.drawRoundedRectangle(r, 12.0f, 1.0f);
        g.setColour(juce::Colour::fromRGB(148, 163, 184));
        g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
        g.drawText(title, r.toNearestInt().reduced(12, 8).removeFromTop(18), juce::Justification::centredLeft);
    };

    drawPanel({ 12.0f, 76.0f, 210.0f, 336.0f }, "TOM & ESCALA");
    drawPanel({ 234.0f, 76.0f, 504.0f, 336.0f }, "MONITOR DE AFINACAO IA");
    drawPanel({ 750.0f, 76.0f, 218.0f, 336.0f }, "FINALIZACAO 1-CLIQUE");
    drawPanel({ 12.0f, 424.0f, 956.0f, 184.0f }, "RACK DE FINALIZACAO VOCAL (BOTOES RAPIDOS)");

    // Anel de Nota Alvo
    {
        const auto r = pitchRingArea.toFloat();
        g.setColour(juce::Colour::fromRGB(10, 14, 22));
        g.fillRoundedRectangle(r, 10.0f);
        g.setColour(colBorder);
        g.drawRoundedRectangle(r, 10.0f, 1.0f);

        const float rad = juce::jmin(r.getWidth(), r.getHeight()) * 0.36f;
        const auto c = r.getCentre();
        g.setColour(juce::Colour::fromRGB(30, 41, 59));
        g.drawEllipse(c.x - rad, c.y - rad, rad * 2.0f, rad * 2.0f, 6.0f);

        const float curIn = audioProcessor.telemetryMidiIn.load();
        const float curOut = audioProcessor.telemetryMidiOut.load();
        const float cents = (curIn - std::round(curOut)) * 100.0f;

        juce::Path arc;
        const float span = juce::jlimit(0.4f, juce::MathConstants<float>::twoPi,
                                        std::abs(curIn - curOut) * 4.5f + 0.8f);
        arc.addCentredArc(c.x, c.y, rad, rad, 0.0f, -juce::MathConstants<float>::halfPi,
                          -juce::MathConstants<float>::halfPi + span, true);
        g.setColour(colCyan);
        g.strokePath(arc, juce::PathStrokeType(6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.setColour(juce::Colours::white);
        g.setFont(juce::FontOptions(26.0f, juce::Font::bold));
        g.drawText(midiToNoteName(curOut), pitchRingArea.translated(0, -6), juce::Justification::centred);

        g.setColour(colCyan);
        g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
        const juce::String centsStr = (cents >= 0.0f ? "+" : "") + juce::String(static_cast<int>(cents)) + " c";
        g.drawText(centsStr, pitchRingArea.translated(0, 20), juce::Justification::centred);
    }

    // Gráfico de Pitch ao Vivo
    {
        const auto r = pitchGraphArea.toFloat();
        g.setColour(juce::Colour::fromRGB(10, 14, 22));
        g.fillRoundedRectangle(r, 10.0f);
        g.setColour(colBorder);
        g.drawRoundedRectangle(r, 10.0f, 1.0f);

        constexpr float minMidi = 48.0f;
        constexpr float maxMidi = 84.0f;
        auto midiToY = [&](float m)
        {
            const float norm = juce::jlimit(0.0f, 1.0f, (m - minMidi) / (maxMidi - minMidi));
            return r.getBottom() - 8.0f - norm * (r.getHeight() - 16.0f);
        };

        // Grade horizontal
        g.setColour(colCyan.withAlpha(0.10f));
        for (int i = 1; i < 6; ++i)
        {
            const float y = r.getY() + (r.getHeight() / 6.0f) * static_cast<float>(i);
            g.drawHorizontalLine(static_cast<int>(y), r.getX() + 4.0f, r.getRight() - 4.0f);
        }

        juce::Path pathIn, pathOut;
        for (int i = 0; i < historyLen; ++i)
        {
            const int idx = (histIndex + i) % historyLen;
            const float x = r.getX() + 6.0f + (static_cast<float>(i) / static_cast<float>(historyLen - 1)) * (r.getWidth() - 12.0f);
            const float yIn  = midiToY(pitchInHist[static_cast<size_t>(idx)]);
            const float yOut = midiToY(pitchOutHist[static_cast<size_t>(idx)]);
            if (i == 0) { pathIn.startNewSubPath(x, yIn); pathOut.startNewSubPath(x, yOut); }
            else        { pathIn.lineTo(x, yIn);          pathOut.lineTo(x, yOut); }
        }

        g.setColour(colAmber.withAlpha(0.75f));
        g.strokePath(pathIn, juce::PathStrokeType(1.8f));
        g.setColour(colCyan);
        g.strokePath(pathOut, juce::PathStrokeType(2.4f));
    }

    // Medidores VU Estéreo (IN / OUT)
    {
        const auto r = meterArea.toFloat();
        g.setColour(juce::Colour::fromRGB(10, 14, 22));
        g.fillRoundedRectangle(r, 8.0f);
        g.setColour(colBorder);
        g.drawRoundedRectangle(r, 8.0f, 1.0f);

        const float vals[4] = { smoothedInL, smoothedInR, smoothedOutL, smoothedOutR };
        const float barW = (r.getWidth() - 28.0f) / 4.0f;
        for (int i = 0; i < 4; ++i)
        {
            const float bx = r.getX() + 8.0f + i * (barW + 4.0f);
            const float maxH = r.getHeight() - 16.0f;
            const float h = juce::jlimit(2.0f, maxH, vals[i] * maxH * 1.4f);
            g.setColour(juce::Colour::fromRGB(24, 32, 48));
            g.fillRoundedRectangle(bx, r.getY() + 8.0f, barW, maxH, 3.0f);
            g.setColour(i < 2 ? colEmerald : colCyan);
            g.fillRoundedRectangle(bx, r.getBottom() - 8.0f - h, barW, h, 3.0f);
        }
    }
}

void VoxTuneAudioProcessorEditor::resized()
{
    // Cabeçalho
    bypassBtn.setBounds(getWidth() - 104, 23, 80, 30);

    // Painel Esquerdo: Tom, Escala, Auto-Key e Saída
    keyBox.setBounds(24, 112, 186, 30);
    scaleBox.setBounds(24, 152, 186, 30);
    autoKeyBtn.setBounds(24, 194, 186, 34);
    outputGainLabel.setBounds(24, 250, 186, 18);
    outputGainSlider.setBounds(67, 270, 100, 118);

    // Painel Central: Anel + Gráfico + 4 Knobs Principais
    pitchRingArea  = { 246, 106, 152, 148 };
    pitchGraphArea = { 408, 106, 318, 148 };

    const int knobW = 114;
    const int knobY = 278;
    const int startX = 248;
    auto placeKnob = [&](int idx, juce::Slider& s, juce::Label& l)
    {
        const int x = startX + idx * (knobW + 8);
        l.setBounds(x, knobY - 18, knobW, 18);
        s.setBounds(x + 8, knobY, knobW - 16, 116);
    };
    placeKnob(0, retuneSlider,   retuneLabel);
    placeKnob(1, humanizeSlider, humanizeLabel);
    placeKnob(2, formantSlider,  formantLabel);
    placeKnob(3, mixSlider,      mixLabel);

    // Painel Direito: Macros 1-Clique + VU Meters
    macroPopBtn.setBounds(762, 108, 194, 34);
    macroTrapBtn.setBounds(762, 150, 194, 34);
    macroAcousticBtn.setBounds(762, 192, 194, 34);
    macroClearBtn.setBounds(762, 234, 194, 30);
    meterArea = { 762, 278, 194, 120 };

    // Rack Inferior: 7 Módulos de Finalização Vocal
    const int modW = 128;
    const int gap = 7;
    const int rackX = 22;
    const int rackY = 454;
    for (int i = 0; i < 7; ++i)
    {
        auto& ui = fxModules[static_cast<size_t>(i)];
        const int x = rackX + i * (modW + gap);
        ui.title.setBounds(x, rackY, modW, 20);
        ui.toggle.setBounds(x + 20, rackY + 24, modW - 40, 24);
        ui.amount.setBounds(x + 18, rackY + 54, modW - 36, 90);
    }
}
