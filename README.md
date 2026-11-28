# VoxTune AI — Plugin VST3 de Afinação e Finalização Vocal (Windows x64)

O **VoxTune AI** é um plugin VST3 em C++ / JUCE 8 projetado para **Reaper**, FL Studio, Ableton Live, Cubase e Studio One no Windows (e utilizável no Pro Tools via wrapper VST3 como Blue Cat's PatchWork ou DDMF Metaplugin).

## Recursos Inclusos
- **Afinação Vocal em Tempo Real (`Source/PitchEngine.h`)**: Detecção de pitch YIN com interpolação parabólica, quantização por tonalidade/escala (Maior, Menor, Cromática, Pentatônicas), `Retune Speed` (0 ms Hard Tune até 400 ms Natural), `Humanize`, `Formant` e `Dry/Wet`.
- **Auto-Key IA**: Analisa o histograma harmônico da voz cantada e detecta automaticamente o tom e a escala.
- **Rack de Finalização Vocal (`Source/VocalFinisher.h`)**: 7 módulos com liga/desliga rápido e controle de nível (**Compressor**, **De-Esser**, **Air/Brilho**, **Warmth**, **Doubler**, **Delay** e **Reverb**).
- **Botões de Finalização 1-Clique**: *Voz Pronta (Pop)*, *Trap Brilhante*, *Acústico Quente* e *Limpar Efeitos*.

---

## Como gerar o arquivo `.vst3` para Windows (Sem instalar nada no PC — Recomendado)

O projeto já vem com compilação automática na nuvem via **GitHub Actions**:

1. Crie uma conta gratuita em [github.com](https://github.com) e crie um novo repositório (ex.: `VoxTuneAI`).
2. Extraia este ZIP e envie **todos os arquivos e pastas** (inclusive a pasta oculta `.github/workflows/build-vst3.yml`) para o repositório.
3. No GitHub, clique na aba **Actions** → selecione **Build VoxTune AI VST3 (Windows x64)** → clique em **Run workflow**.
4. Aguarde ~3 a 5 minutos. Quando ficar verde, clique no build concluído e baixe o arquivo **`VoxTuneAI-Windows-x64-VST3`** na seção **Artifacts**.

## Como instalar no Reaper (Windows)

1. Extraia o arquivo baixado do GitHub Actions.
2. Copie a pasta **`VoxTune AI.vst3`** para:
   ```text
   C:\Program Files\Common Files\VST3\
   ```
3. Abra o **Reaper** → vá em **Options → Preferences → Plug-ins → VST** → clique em **Re-scan**.
4. Insira **VoxTune AI** na trilha de voz.

---

## Opção 2: Compilar localmente no seu PC (Windows)

Caso já tenha **Visual Studio 2022** (com *Desktop development with C++*), **CMake 3.22+** e **Git** instalados:

```powershell
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target VoxTuneAI_VST3 --parallel
```

O plugin compilado será gerado em:
`build\VoxTuneAI_artefacts\Release\VST3\VoxTune AI.vst3`
