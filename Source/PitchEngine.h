#pragma once

#include <JuceHeader.h>
#include <array>
#include <cmath>
#include <vector>

namespace voxtune
{

/**
 * Motor de Detecção de Pitch (YIN), Quantização por Escala,
 * Auto-Key IA (correlação tonal) e Pitch Shifter de baixa latência (overlap-add).
 */
class PitchEngine
{
public:
    enum ScaleType
    {
        Major = 0,
        Minor = 1,
        Chromatic = 2,
        PentatonicMajor = 3,
        PentatonicMinor = 4
    };

    void prepare(double newSampleRate, int /*maxBlockSize*/)
    {
        sampleRate = (newSampleRate > 0.0) ? newSampleRate : 44100.0;
        analysisSize = 1024;
        analysisBuffer.assign(static_cast<size_t>(analysisSize), 0.0f);
        yinBuffer.assign(static_cast<size_t>(analysisSize / 2), 0.0f);
        analysisWritePos = 0;

        delayBufferSize = 8192;
        delayBuffer.assign(static_cast<size_t>(delayBufferSize), 0.0f);
        delayWritePos = 0;
        grainPhase = 0.0f;

        smoothedMidi = 69.0f;
        lastDetectedMidi = 69.0f;
        lastCorrectedMidi = 69.0f;
        pitchConfidence = 0.0f;
        pitchHistogram.fill(0.0f);
    }

    void resetAutoKeyHistogram()
    {
        pitchHistogram.fill(0.0f);
    }

    /**
     * Analisa o histograma acumulado de notas cantadas e estima
     * automaticamente a Tonalidade (0..11) e Escala (Major/Minor).
     */
    std::pair<int, int> estimateBestKeyAndScale() const
    {
        // Perfis tonais clássicos (Krumhansl-Schmuckler simplificados)
        static constexpr std::array<float, 12> majorProfile = {
            6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f,
            2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f
        };
        static constexpr std::array<float, 12> minorProfile = {
            6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f,
            2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f
        };

        float totalEnergy = 0.0f;
        for (float v : pitchHistogram) totalEnergy += v;
        if (totalEnergy < 1.0f)
            return { 9, Minor }; // Padrão seguro (A Minor) caso não haja áudio suficiente

        int bestKey = 0;
        int bestScale = Major;
        float bestScore = -1.0f;

        for (int root = 0; root < 12; ++root)
        {
            float scoreMaj = 0.0f;
            float scoreMin = 0.0f;
            for (int i = 0; i < 12; ++i)
            {
                const float h = pitchHistogram[static_cast<size_t>((root + i) % 12)];
                scoreMaj += h * majorProfile[static_cast<size_t>(i)];
                scoreMin += h * minorProfile[static_cast<size_t>(i)];
            }
            if (scoreMaj > bestScore) { bestScore = scoreMaj; bestKey = root; bestScale = Major; }
            if (scoreMin > bestScore) { bestScore = scoreMin; bestKey = root; bestScale = Minor; }
        }
        return { bestKey, bestScale };
    }

    float processSample(float input,
                        int rootKey,
                        int scaleType,
                        float retuneSpeedMs,
                        float humanizePct,
                        float formantSemitones,
                        float mixPct,
                        bool bypass)
    {
        // 1. Grava amostra no buffer de análise YIN
        analysisBuffer[static_cast<size_t>(analysisWritePos)] = input;
        analysisWritePos = (analysisWritePos + 1) % analysisSize;

        // Executa detecção de pitch a cada 128 amostras (~2.6 ms em 48 kHz)
        if (++hopCounter >= 128)
        {
            hopCounter = 0;
            const float freq = detectPitchYIN();
            if (freq > 75.0f && freq < 1050.0f)
            {
                const float rawMidi = 69.0f + 12.0f * std::log2(freq / 440.0f);
                lastDetectedMidi = rawMidi;

                // Alimenta o histograma do Auto-Key IA
                const int pc = (static_cast<int>(std::round(rawMidi)) % 12 + 12) % 12;
                pitchHistogram[static_cast<size_t>(pc)] = pitchHistogram[static_cast<size_t>(pc)] * 0.998f + 1.0f;

                const float targetMidi = quantizeToScale(rawMidi, rootKey, scaleType);

                // Suavização baseada em Retune Speed (ms) e Humanize (%)
                const float speedMs = juce::jlimit(0.5f, 400.0f, retuneSpeedMs);
                const float hopSeconds = 128.0f / static_cast<float>(sampleRate);
                const float coeff = 1.0f - std::exp(-hopSeconds / (speedMs * 0.001f));
                const float humanizeScale = 1.0f - (juce::jlimit(0.0f, 100.0f, humanizePct) * 0.0045f);
                const float effectiveTarget = rawMidi + (targetMidi - rawMidi) * humanizeScale;

                smoothedMidi += (effectiveTarget - smoothedMidi) * coeff;
                lastCorrectedMidi = smoothedMidi;
            }
        }

        // 2. Grava amostra no buffer circular do Pitch Shifter
        delayBuffer[static_cast<size_t>(delayWritePos)] = input;
        delayWritePos = (delayWritePos + 1) % delayBufferSize;

        if (bypass)
            return input;

        // Razão de transposição (pitch corrigido + leve compensação de formante)
        const float semitoneShift = juce::jlimit(-12.0f, 12.0f,
            (lastCorrectedMidi - lastDetectedMidi) + (formantSemitones * 0.15f));
        const float pitchRatio = std::pow(2.0f, semitoneShift / 12.0f);

        // 3. Dual-grain overlap-add pitch shifter com janela Hann (baixa latência)
        constexpr float windowSamples = 1024.0f;
        const float phaseInc = (1.0f - pitchRatio) / windowSamples;
        grainPhase += phaseInc;
        if (grainPhase >= 1.0f) grainPhase -= 1.0f;
        if (grainPhase < 0.0f)  grainPhase += 1.0f;

        const float phaseA = grainPhase;
        float phaseB = grainPhase + 0.5f;
        if (phaseB >= 1.0f) phaseB -= 1.0f;

        const float winA = 0.5f * (1.0f - std::cos(juce::MathConstants<float>::twoPi * phaseA));
        const float winB = 0.5f * (1.0f - std::cos(juce::MathConstants<float>::twoPi * phaseB));

        const float delayA = phaseA * windowSamples + 16.0f;
        const float delayB = phaseB * windowSamples + 16.0f;

        const float wetSample = readDelayLinear(delayA) * winA + readDelayLinear(delayB) * winB;
        const float mix = juce::jlimit(0.0f, 1.0f, mixPct * 0.01f);

        return input * (1.0f - mix) + wetSample * mix;
    }

    float getDetectedMidi() const noexcept { return lastDetectedMidi; }
    float getCorrectedMidi() const noexcept { return lastCorrectedMidi; }

private:
    float readDelayLinear(float delayInSamples) const
    {
        float readPos = static_cast<float>(delayWritePos) - delayInSamples;
        while (readPos < 0.0f) readPos += static_cast<float>(delayBufferSize);
        while (readPos >= static_cast<float>(delayBufferSize)) readPos -= static_cast<float>(delayBufferSize);

        const int idx0 = static_cast<int>(readPos);
        const int idx1 = (idx0 + 1) % delayBufferSize;
        const float frac = readPos - static_cast<float>(idx0);

        return delayBuffer[static_cast<size_t>(idx0)] * (1.0f - frac)
             + delayBuffer[static_cast<size_t>(idx1)] * frac;
    }

    float detectPitchYIN()
    {
        const int halfSize = analysisSize / 2;
        const int minTau = juce::jmax(16, static_cast<int>(sampleRate / 1000.0));
        const int maxTau = juce::jmin(halfSize - 2, static_cast<int>(sampleRate / 75.0));

        // Checa energia mínima (noise gate de detecção)
        float rms = 0.0f;
        for (int i = 0; i < halfSize; ++i)
        {
            const float s = analysisBuffer[static_cast<size_t>((analysisWritePos + i) % analysisSize)];
            rms += s * s;
        }
        rms = std::sqrt(rms / static_cast<float>(halfSize));
        if (rms < 0.008f)
        {
            pitchConfidence = 0.0f;
            return -1.0f;
        }

        // Função de diferença YIN + CMNDF
        yinBuffer[0] = 1.0f;
        float runningSum = 0.0f;
        int bestTau = -1;
        constexpr float threshold = 0.16f;

        for (int tau = 1; tau <= maxTau; ++tau)
        {
            float diff = 0.0f;
            for (int j = 0; j < halfSize; ++j)
            {
                const float x0 = analysisBuffer[static_cast<size_t>((analysisWritePos + j) % analysisSize)];
                const float x1 = analysisBuffer[static_cast<size_t>((analysisWritePos + j + tau) % analysisSize)];
                const float d = x0 - x1;
                diff += d * d;
            }
            runningSum += diff;
            yinBuffer[static_cast<size_t>(tau)] = (runningSum > 1e-9f) ? (diff * static_cast<float>(tau) / runningSum) : 1.0f;

            if (tau >= minTau && bestTau < 0 && yinBuffer[static_cast<size_t>(tau)] < threshold)
            {
                while (tau + 1 <= maxTau && yinBuffer[static_cast<size_t>(tau + 1)] < yinBuffer[static_cast<size_t>(tau)])
                    ++tau;
                bestTau = tau;
                break;
            }
        }

        if (bestTau < minTau)
        {
            pitchConfidence = 0.0f;
            return -1.0f;
        }

        // Interpolação parabólica para precisão sub-amostra
        const float s0 = yinBuffer[static_cast<size_t>(bestTau - 1)];
        const float s1 = yinBuffer[static_cast<size_t>(bestTau)];
        const float s2 = yinBuffer[static_cast<size_t>(bestTau + 1)];
        const float denom = 2.0f * (2.0f * s1 - s2 - s0);
        const float refinedTau = (std::abs(denom) > 1e-6f)
            ? static_cast<float>(bestTau) + (s2 - s0) / denom
            : static_cast<float>(bestTau);

        pitchConfidence = 1.0f - s1;
        return static_cast<float>(sampleRate) / refinedTau;
    }

    static bool isNoteInScale(int pitchClass, int rootKey, int scaleType)
    {
        const int rel = ((pitchClass - rootKey) % 12 + 12) % 12;
        switch (scaleType)
        {
            case Major:
                return rel == 0 || rel == 2 || rel == 4 || rel == 5 || rel == 7 || rel == 9 || rel == 11;
            case Minor:
                return rel == 0 || rel == 2 || rel == 3 || rel == 5 || rel == 7 || rel == 8 || rel == 10;
            case PentatonicMajor:
                return rel == 0 || rel == 2 || rel == 4 || rel == 7 || rel == 9;
            case PentatonicMinor:
                return rel == 0 || rel == 3 || rel == 5 || rel == 7 || rel == 10;
            case Chromatic:
            default:
                return true;
        }
    }

    static float quantizeToScale(float rawMidi, int rootKey, int scaleType)
    {
        const int baseNote = static_cast<int>(std::floor(rawMidi));
        int bestNote = baseNote;
        float bestDist = 100.0f;

        for (int offset = -6; offset <= 6; ++offset)
        {
            const int cand = baseNote + offset;
            const int pc = (cand % 12 + 12) % 12;
            if (isNoteInScale(pc, rootKey, scaleType))
            {
                const float d = std::abs(static_cast<float>(cand) - rawMidi);
                if (d < bestDist)
                {
                    bestDist = d;
                    bestNote = cand;
                }
            }
        }
        return static_cast<float>(bestNote);
    }

    double sampleRate = 44100.0;
    int analysisSize = 1024;
    int analysisWritePos = 0;
    int hopCounter = 0;
    std::vector<float> analysisBuffer;
    std::vector<float> yinBuffer;

    int delayBufferSize = 8192;
    int delayWritePos = 0;
    std::vector<float> delayBuffer;
    float grainPhase = 0.0f;

    float smoothedMidi = 69.0f;
    float lastDetectedMidi = 69.0f;
    float lastCorrectedMidi = 69.0f;
    float pitchConfidence = 0.0f;
    std::array<float, 12> pitchHistogram {};
};

} // namespace voxtune
