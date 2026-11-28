#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <array>

class VoxTuneLookAndFeel : public juce::LookAndFeel_V4
{
public:
    VoxTuneLookAndFeel();

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                          juce::Slider& slider) override;

    void drawToggleButton(juce::Graphics& g, juce::ToggleButton& button,
                          bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;
};

class VoxTuneAudioProcessorEditor : public juce::AudioProcessorEditor,
                                    private juce::Timer
{
public:
    explicit VoxTuneAudioProcessorEditor(VoxTuneAudioProcessor&);
    ~VoxTuneAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void setupRotaryKnob(juce::Slider& slider, juce::Label& label, const juce::String& name,
                         const juce::String& suffix, juce::Colour accent);

    VoxTuneAudioProcessor& audioProcessor;
    VoxTuneLookAndFeel lnf;

    // Cabeçalho e Escala
    juce::ComboBox keyBox, scaleBox;
    juce::TextButton autoKeyBtn { "AUTO-KEY IA" };
    juce::ToggleButton bypassBtn { "BYPASS" };

    // 4 Knobs Principais de Afinação + Saída
    juce::Slider retuneSlider, humanizeSlider, formantSlider, mixSlider, outputGainSlider;
    juce::Label  retuneLabel,  humanizeLabel,  formantLabel,  mixLabel,  outputGainLabel;

    // Botões Rápidos de Finalização (1-Clique)
    juce::TextButton macroPopBtn      { "Voz Pronta (Pop)" };
    juce::TextButton macroTrapBtn     { "Trap Brilhante" };
    juce::TextButton macroAcousticBtn { "Acustico Quente" };
    juce::TextButton macroClearBtn    { "Limpar Efeitos" };

    // 7 Módulos do Rack de Finalização Vocal
    struct FxModuleUI
    {
        juce::ToggleButton toggle;
        juce::Slider amount;
        juce::Label title;
        juce::Colour accent;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> toggleAttach;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> amountAttach;
    };
    std::array<FxModuleUI, 7> fxModules;

    // Attachments principais
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> keyAttach, scaleAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>
        retuneAttach, humanizeAttach, formantAttach, mixAttach, outGainAttach;

    // Histórico visual para o gráfico de pitch em tempo real
    static constexpr int historyLen = 120;
    std::array<float, historyLen> pitchInHist {};
    std::array<float, historyLen> pitchOutHist {};
    int histIndex = 0;

    float smoothedInL = 0.0f, smoothedInR = 0.0f;
    float smoothedOutL = 0.0f, smoothedOutR = 0.0f;

    juce::Rectangle<int> pitchRingArea, pitchGraphArea, meterArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VoxTuneAudioProcessorEditor)
};
