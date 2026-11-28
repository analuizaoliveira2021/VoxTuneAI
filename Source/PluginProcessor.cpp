#include "PluginProcessor.h"
#include "PluginEditor.h"

VoxTuneAudioProcessor::VoxTuneAudioProcessor()
   #ifndef JucePlugin_PreferredChannelConfigurations
    : AudioProcessor(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
   #else
    :
   #endif
      apvts(*this, nullptr, "PARAMETERS", createParameterLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout VoxTuneAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    // Controles de Afinação
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID("key", 1), "Tonalidade",
        juce::StringArray{ "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 9));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID("scale", 1), "Escala",
        juce::StringArray{ "Maior", "Menor", "Cromatica", "Pent. Maior", "Pent. Menor" }, 1));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("retuneSpeed", 1), "Retune Speed",
        juce::NormalisableRange<float>(0.0f, 400.0f, 1.0f, 0.55f), 18.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("humanize", 1), "Humanize",
        juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f), 32.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("formant", 1), "Formant",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("mix", 1), "Dry/Wet Mix",
        juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f), 100.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("outputGain", 1), "Saida (dB)",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID("bypass", 1), "Bypass", false));

    // Rack de Finalização Vocal (7 módulos: Liga/Desliga + Intensidade)
    auto addModule = [&](const juce::String& id, const juce::String& label, bool defOn, float defAmt)
    {
        params.push_back(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID(id + "On", 1), label + " On", defOn));
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID(id + "Amt", 1), label + " Nivel",
            juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f), defAmt));
    };

    addModule("comp",    "Compressor", true,  45.0f);
    addModule("deesser", "De-Esser",   true,  38.0f);
    addModule("air",     "Air Brilho", true,  52.0f);
    addModule("warmth",  "Warmth",     false, 30.0f);
    addModule("doubler", "Doubler",    false, 35.0f);
    addModule("delay",   "Delay",      false, 28.0f);
    addModule("reverb",  "Reverb",     true,  32.0f);

    return { params.begin(), params.end() };
}

void VoxTuneAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    pitchEngineL.prepare(sampleRate, samplesPerBlock);
    pitchEngineR.prepare(sampleRate, samplesPerBlock);

    juce::dsp::ProcessSpec spec;
    spec.sampleRate = sampleRate;
    spec.maximumBlockSize = static_cast<juce::uint32>(samplesPerBlock);
    spec.numChannels = static_cast<juce::uint32>(juce::jmax(1, getTotalNumOutputChannels()));
    vocalFinisher.prepare(spec);
}

void VoxTuneAudioProcessor::releaseResources() {}

#ifndef JucePlugin_PreferredChannelConfigurations
bool VoxTuneAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto outSet = layouts.getMainOutputChannelSet();
    if (outSet != juce::AudioChannelSet::mono() && outSet != juce::AudioChannelSet::stereo())
        return false;
    if (layouts.getMainInputChannelSet() != outSet)
        return false;
    return true;
}
#endif

void VoxTuneAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numChannels = buffer.getNumChannels();
    const int numSamples = buffer.getNumSamples();
    if (numChannels == 0 || numSamples == 0)
        return;

    // Medidores de entrada
    telemetryInL.store(buffer.getMagnitude(0, 0, numSamples));
    telemetryInR.store(numChannels > 1 ? buffer.getMagnitude(1, 0, numSamples) : telemetryInL.load());

    const int rootKey   = static_cast<int>(apvts.getRawParameterValue("key")->load());
    const int scaleType = static_cast<int>(apvts.getRawParameterValue("scale")->load());
    const float retune  = apvts.getRawParameterValue("retuneSpeed")->load();
    const float human   = apvts.getRawParameterValue("humanize")->load();
    const float formant = apvts.getRawParameterValue("formant")->load();
    const float mix     = apvts.getRawParameterValue("mix")->load();
    const bool bypass   = apvts.getRawParameterValue("bypass")->load() > 0.5f;

    // 1. Estágio de Afinação Vocal (PitchEngine)
    auto* chL = buffer.getWritePointer(0);
    auto* chR = (numChannels > 1) ? buffer.getWritePointer(1) : nullptr;

    for (int i = 0; i < numSamples; ++i)
    {
        chL[i] = pitchEngineL.processSample(chL[i], rootKey, scaleType, retune, human, formant, mix, bypass);
        if (chR != nullptr)
            chR[i] = pitchEngineR.processSample(chR[i], rootKey, scaleType, retune, human, formant, mix, bypass);
    }

    telemetryMidiIn.store(pitchEngineL.getDetectedMidi());
    telemetryMidiOut.store(pitchEngineL.getCorrectedMidi());

    // 2. Estágio de Finalização Vocal (7 módulos)
    voxtune::VocalFinisher::Params fp;
    fp.compOn     = apvts.getRawParameterValue("compOn")->load() > 0.5f;
    fp.compAmt    = apvts.getRawParameterValue("compAmt")->load();
    fp.deesserOn  = apvts.getRawParameterValue("deesserOn")->load() > 0.5f;
    fp.deesserAmt = apvts.getRawParameterValue("deesserAmt")->load();
    fp.airOn      = apvts.getRawParameterValue("airOn")->load() > 0.5f;
    fp.airAmt     = apvts.getRawParameterValue("airAmt")->load();
    fp.warmthOn   = apvts.getRawParameterValue("warmthOn")->load() > 0.5f;
    fp.warmthAmt  = apvts.getRawParameterValue("warmthAmt")->load();
    fp.doublerOn  = apvts.getRawParameterValue("doublerOn")->load() > 0.5f;
    fp.doublerAmt = apvts.getRawParameterValue("doublerAmt")->load();
    fp.delayOn    = apvts.getRawParameterValue("delayOn")->load() > 0.5f;
    fp.delayAmt   = apvts.getRawParameterValue("delayAmt")->load();
    fp.reverbOn   = apvts.getRawParameterValue("reverbOn")->load() > 0.5f;
    fp.reverbAmt  = apvts.getRawParameterValue("reverbAmt")->load();
    fp.outputGainDb = apvts.getRawParameterValue("outputGain")->load();
    fp.bypass     = bypass;

    vocalFinisher.process(buffer, fp);

    // Medidores de saída
    telemetryOutL.store(buffer.getMagnitude(0, 0, numSamples));
    telemetryOutR.store(numChannels > 1 ? buffer.getMagnitude(1, 0, numSamples) : telemetryOutL.load());
}

void VoxTuneAudioProcessor::runAutoKeyDetection()
{
    auto [bestKey, bestScale] = pitchEngineL.estimateBestKeyAndScale();
    if (auto* keyParam = apvts.getParameter("key"))
        keyParam->setValueNotifyingHost(keyParam->convertTo0to1(static_cast<float>(bestKey)));
    if (auto* scaleParam = apvts.getParameter("scale"))
        scaleParam->setValueNotifyingHost(scaleParam->convertTo0to1(static_cast<float>(bestScale)));
}

void VoxTuneAudioProcessor::applyQuickMacro(int macroIndex)
{
    auto setParam = [&](const juce::String& id, float rawValue)
    {
        if (auto* p = apvts.getParameter(id))
            p->setValueNotifyingHost(p->convertTo0to1(rawValue));
    };

    if (macroIndex == 0) // Voz Pronta (Pop)
    {
        setParam("retuneSpeed", 18.0f); setParam("humanize", 32.0f); setParam("formant", 0.0f); setParam("mix", 100.0f);
        setParam("compOn", 1.0f);    setParam("compAmt", 45.0f);
        setParam("deesserOn", 1.0f); setParam("deesserAmt", 38.0f);
        setParam("airOn", 1.0f);     setParam("airAmt", 52.0f);
        setParam("warmthOn", 0.0f);
        setParam("doublerOn", 0.0f);
        setParam("delayOn", 0.0f);
        setParam("reverbOn", 1.0f);  setParam("reverbAmt", 32.0f);
    }
    else if (macroIndex == 1) // Trap Brilhante (Hard Tune 0ms)
    {
        setParam("retuneSpeed", 0.0f); setParam("humanize", 5.0f); setParam("formant", 1.0f); setParam("mix", 100.0f);
        setParam("compOn", 1.0f);    setParam("compAmt", 68.0f);
        setParam("deesserOn", 1.0f); setParam("deesserAmt", 50.0f);
        setParam("airOn", 1.0f);     setParam("airAmt", 65.0f);
        setParam("warmthOn", 1.0f);  setParam("warmthAmt", 35.0f);
        setParam("doublerOn", 1.0f); setParam("doublerAmt", 45.0f);
        setParam("delayOn", 1.0f);   setParam("delayAmt", 42.0f);
        setParam("reverbOn", 1.0f);  setParam("reverbAmt", 40.0f);
    }
    else if (macroIndex == 2) // Acústico / Sertanejo Natural
    {
        setParam("retuneSpeed", 55.0f); setParam("humanize", 65.0f); setParam("formant", 0.0f); setParam("mix", 92.0f);
        setParam("compOn", 1.0f);    setParam("compAmt", 40.0f);
        setParam("deesserOn", 1.0f); setParam("deesserAmt", 35.0f);
        setParam("airOn", 1.0f);     setParam("airAmt", 36.0f);
        setParam("warmthOn", 1.0f);  setParam("warmthAmt", 42.0f);
        setParam("doublerOn", 0.0f);
        setParam("delayOn", 1.0f);   setParam("delayAmt", 22.0f);
        setParam("reverbOn", 1.0f);  setParam("reverbAmt", 36.0f);
    }
    else // Limpar Efeitos (Só Afinação)
    {
        setParam("compOn", 0.0f); setParam("deesserOn", 0.0f); setParam("airOn", 0.0f);
        setParam("warmthOn", 0.0f); setParam("doublerOn", 0.0f); setParam("delayOn", 0.0f); setParam("reverbOn", 0.0f);
    }
}

void VoxTuneAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void VoxTuneAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName(apvts.state.getType()))
        apvts.replaceState(juce::ValueTree::fromXml(*xmlState));
}

juce::AudioProcessorEditor* VoxTuneAudioProcessor::createEditor()
{
    return new VoxTuneAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VoxTuneAudioProcessor();
}
