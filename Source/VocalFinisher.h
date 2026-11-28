#pragma once

#include <JuceHeader.h>
#include <cmath>

namespace voxtune
{

/**
 * Rack completo de Finalização Vocal (7 módulos independentes):
 * 1. De-Esser (6.5 kHz)
 * 2. Compressor Vocal
 * 3. Air / Brilho (10 kHz High Shelf)
 * 4. Warmth (Saturação Valvulada Suave)
 * 5. Doubler (Dobra Estéreo)
 * 6. Delay (Eco Estéreo Filtrado)
 * 7. Reverb (Studio Plate)
 */
class VocalFinisher
{
public:
    struct Params
    {
        bool compOn = true;     float compAmt = 45.0f;
        bool deesserOn = true;  float deesserAmt = 38.0f;
        bool airOn = true;      float airAmt = 52.0f;
        bool warmthOn = false;  float warmthAmt = 30.0f;
        bool doublerOn = false; float doublerAmt = 35.0f;
        bool delayOn = false;   float delayAmt = 28.0f;
        bool reverbOn = true;   float reverbAmt = 32.0f;
        float outputGainDb = 0.0f;
        bool bypass = false;
    };

    void prepare(const juce::dsp::ProcessSpec& spec)
    {
        sampleRate = spec.sampleRate;
        deesserFilter.prepare(spec);
        airFilter.prepare(spec);
        compressor.prepare(spec);
        reverb.prepare(spec);

        doublerL.prepare(spec);
        doublerR.prepare(spec);
        doublerL.setMaximumDelayInSamples(static_cast<int>(sampleRate * 0.08));
        doublerR.setMaximumDelayInSamples(static_cast<int>(sampleRate * 0.08));

        delayL.prepare(spec);
        delayR.prepare(spec);
        delayL.setMaximumDelayInSamples(static_cast<int>(sampleRate * 1.2));
        delayR.setMaximumDelayInSamples(static_cast<int>(sampleRate * 1.2));

        compressor.setAttack(8.0f);
        compressor.setRelease(140.0f);
        lfoPhase = 0.0f;
        delayStateL = 0.0f;
        delayStateR = 0.0f;
    }

    void process(juce::AudioBuffer<float>& buffer, const Params& p)
    {
        if (p.bypass)
            return;

        const int numChannels = buffer.getNumChannels();
        const int numSamples = buffer.getNumSamples();
        if (numChannels == 0 || numSamples == 0)
            return;

        // 1. De-Esser (Corte cirúrgico em 6.5 kHz)
        if (p.deesserOn && p.deesserAmt > 0.5f)
        {
            const float cutDb = -(p.deesserAmt * 0.09f);
            *deesserFilter.state = *juce::dsp::IIR::Coefficients<float>::makePeakFilter(
                sampleRate, 6500.0, 2.4, juce::Decibels::decibelsToGain(cutDb));
            juce::dsp::AudioBlock<float> block(buffer);
            juce::dsp::ProcessContextReplacing<float> ctx(block);
            deesserFilter.process(ctx);
        }

        // 2. Compressor Vocal com makeup gain automático
        if (p.compOn && p.compAmt > 0.5f)
        {
            const float norm = p.compAmt * 0.01f;
            compressor.setThreshold(-8.0f - norm * 26.0f);
            compressor.setRatio(2.0f + norm * 7.0f);
            juce::dsp::AudioBlock<float> block(buffer);
            juce::dsp::ProcessContextReplacing<float> ctx(block);
            compressor.process(ctx);

            const float makeup = juce::Decibels::decibelsToGain(norm * 5.5f);
            buffer.applyGain(makeup);
        }

        // 3. Air / Brilho (High-shelf em 9.5 kHz)
        if (p.airOn && p.airAmt > 0.5f)
        {
            const float boostDb = p.airAmt * 0.09f;
            *airFilter.state = *juce::dsp::IIR::Coefficients<float>::makeHighShelf(
                sampleRate, 9500.0, 0.707f, juce::Decibels::decibelsToGain(boostDb));
            juce::dsp::AudioBlock<float> block(buffer);
            juce::dsp::ProcessContextReplacing<float> ctx(block);
            airFilter.process(ctx);
        }

        // 4. Warmth (Saturação analógica valvulada)
        if (p.warmthOn && p.warmthAmt > 0.5f)
        {
            const float drive = 1.0f + (p.warmthAmt * 0.055f);
            const float normGain = 1.0f / std::tanh(drive);
            for (int ch = 0; ch < numChannels; ++ch)
            {
                auto* data = buffer.getWritePointer(ch);
                for (int i = 0; i < numSamples; ++i)
                    data[i] = std::tanh(data[i] * drive) * normGain;
            }
        }

        // 5 & 6. Doubler Estéreo + Delay Espacial
        const bool useDoubler = p.doublerOn && p.doublerAmt > 0.5f;
        const bool useDelay = p.delayOn && p.delayAmt > 0.5f;
        if (useDoubler || useDelay)
        {
            const float dblMix = useDoubler ? (p.doublerAmt * 0.0045f) : 0.0f;
            const float dlyMix = useDelay ? (p.delayAmt * 0.0040f) : 0.0f;
            const float dlyFb  = useDelay ? (0.22f + p.delayAmt * 0.0032f) : 0.0f;

            const float dlySamplesL = static_cast<float>(sampleRate * 0.28);
            const float dlySamplesR = static_cast<float>(sampleRate * 0.36);
            const float lfoInc = static_cast<float>(juce::MathConstants<double>::twoPi * 1.4 / sampleRate);

            auto* left = buffer.getWritePointer(0);
            auto* right = (numChannels > 1) ? buffer.getWritePointer(1) : nullptr;

            for (int i = 0; i < numSamples; ++i)
            {
                const float inL = left[i];
                const float inR = right ? right[i] : inL;

                float addL = 0.0f;
                float addR = 0.0f;

                if (useDoubler)
                {
                    lfoPhase += lfoInc;
                    if (lfoPhase >= juce::MathConstants<float>::twoPi)
                        lfoPhase -= juce::MathConstants<float>::twoPi;

                    const float mod = std::sin(lfoPhase) * static_cast<float>(sampleRate * 0.0025);
                    doublerL.pushSample(0, inL);
                    doublerR.pushSample(0, inR);
                    const float dL = doublerL.popSample(0, static_cast<float>(sampleRate * 0.017) + mod);
                    const float dR = doublerR.popSample(0, static_cast<float>(sampleRate * 0.025) - mod);
                    addL += dL * dblMix;
                    addR += dR * dblMix;
                }

                if (useDelay)
                {
                    const float tapL = delayL.popSample(0, dlySamplesL);
                    const float tapR = delayR.popSample(0, dlySamplesR);
                    // Filtro passa-baixa suave no feedback para timbre analógico
                    delayStateL = delayStateL * 0.55f + tapL * 0.45f;
                    delayStateR = delayStateR * 0.55f + tapR * 0.45f;
                    delayL.pushSample(0, inL + delayStateR * dlyFb);
                    delayR.pushSample(0, inR + delayStateL * dlyFb);
                    addL += delayStateL * dlyMix;
                    addR += delayStateR * dlyMix;
                }

                left[i] = inL + addL;
                if (right) right[i] = inR + addR;
            }
        }

        // 7. Studio Plate Reverb
        if (p.reverbOn && p.reverbAmt > 0.5f)
        {
            juce::dsp::Reverb::Parameters rp;
            const float norm = p.reverbAmt * 0.01f;
            rp.roomSize = 0.42f + norm * 0.35f;
            rp.damping = 0.45f;
            rp.wetLevel = norm * 0.42f;
            rp.dryLevel = 1.0f;
            rp.width = 0.85f;
            reverb.setParameters(rp);

            juce::dsp::AudioBlock<float> block(buffer);
            juce::dsp::ProcessContextReplacing<float> ctx(block);
            reverb.process(ctx);
        }

        // Ganho de Saída + Soft Limiter de proteção
        const float outGain = juce::Decibels::decibelsToGain(p.outputGainDb);
        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* data = buffer.getWritePointer(ch);
            for (int i = 0; i < numSamples; ++i)
                data[i] = juce::jlimit(-0.99f, 0.99f, data[i] * outGain);
        }
    }

private:
    double sampleRate = 44100.0;
    using FilterDup = juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>, juce::dsp::IIR::Coefficients<float>>;
    FilterDup deesserFilter;
    FilterDup airFilter;
    juce::dsp::Compressor<float> compressor;
    juce::dsp::Reverb reverb;

    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> doublerL { 8192 };
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> doublerR { 8192 };
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> delayL   { 96000 };
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> delayR   { 96000 };

    float lfoPhase = 0.0f;
    float delayStateL = 0.0f;
    float delayStateR = 0.0f;
};

} // namespace voxtune
