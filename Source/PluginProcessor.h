#pragma once

#include <JuceHeader.h>
#include "PitchEngine.h"
#include "VocalFinisher.h"
#include <atomic>

class VoxTuneAudioProcessor : public juce::AudioProcessor
{
public:
    VoxTuneAudioProcessor();
    ~VoxTuneAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
   #endif

    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.5; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    juce::AudioProcessorValueTreeState apvts;

    // Ações inteligentes disparadas pela UI
    void runAutoKeyDetection();
    void applyQuickMacro(int macroIndex);

    // Telemetria lock-free para a interface gráfica (60 FPS)
    std::atomic<float> telemetryMidiIn  { 69.0f };
    std::atomic<float> telemetryMidiOut { 69.0f };
    std::atomic<float> telemetryInL     { 0.0f };
    std::atomic<float> telemetryInR     { 0.0f };
    std::atomic<float> telemetryOutL    { 0.0f };
    std::atomic<float> telemetryOutR    { 0.0f };

private:
    voxtune::PitchEngine pitchEngineL;
    voxtune::PitchEngine pitchEngineR;
    voxtune::VocalFinisher vocalFinisher;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VoxTuneAudioProcessor)
};
