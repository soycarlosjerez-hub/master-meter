# MasterMeter

**Plugin de medición LUFS Pico / True Peak** para FL Studio, Reaper, Ableton y cualquier DAW que soporte VST3.

Mide LUFS (ITU-R BS.1770-4 / EBU R128), pico de muestra, true peak, campo estéreo y balance tonal. El audio pasa intacto — nunca se modifica. Va al final de la cadena, después del limitador final.

---

## Funciones

- **LUFS**: corto plazo (3 s), momentáneo (400 ms), integrado — estándar ITU-R BS.1770-4 con doble compuerta EBU R128.
- **Pico**: de muestra y true peak (sobremuestreo ×4, FIR 48 taps).
- **Campo estéreo**: vectorscopio M/S, correlación (−1..+1) y anchura (0..1).
- **Balance tonal**: Graves (<250 Hz), Medios (250 Hz–2 kHz), Medios altos (2–6 kHz), Brillo (>6 kHz).
- **Objetivo / tolerancia / límite TP** con presets: Personalizado, YouTube/Spotify, Apple Music, Club, EBU R128.
- **Colores de estado**: verde, amarillo, rojo según desviación del objetivo.
- **3 vistas conmutables**: Minimal, Estándar, Precisión (con espectro en vivo).
- **Reinicio automático** al dar Play (AudioPlayHead).

---

## Instalación

### Windows (FL Studio, Reaper, Ableton…)

1. Compila el plugin (ver abajo).
2. Copia el archivo `MasterMeter.vst3` a:
   ```
   C:\Program Files\Common Files\VST3\
   ```
3. Abre tu DAW y busca el plugin por nombre.

### Linux

1. Compila el plugin (ver abajo).
2. Copia `MasterMeter.vst3` a `~/.vst3/` o `/usr/lib/vst3/`.
3. Escanea plugins en tu DAW.

---

## Construcción local (Windows)

### Requisitos

- **Visual Studio 2022** (MSVC 14.x)
- **CMake 3.22+**

### Pasos

```powershell
# Clonar el repositorio
git clone <repo-url>
cd MasterMeter

# Crear y compilar
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

El archivo `.vst3` se generará en:
```
build\MasterMeter_artefacts\Release\VST3\MasterMeter.vst3
```

---

## Construcción con GitHub Actions (recomendado)

1. Sube este proyecto a un repositorio de **GitHub**.
2. Ve a la pestaña **Actions** → selecciona **Build MasterMeter VST3**.
3. El flujo compila automáticamente y genera un `.vst3` como artefacto descargable.

El archivo `.vst3` se obtiene en el artefacto `MasterMeter_VST3` → `build/MasterMeter_artefacts/Release/VST3/MasterMeter.vst3`.

---

## Tests DSP

Compila los tests numéricos con `g++` (Linux) para validar las mediciones LUFS:

```bash
cd MasterMeter
mkdir tests_build && cd tests_build
cmake -DCMAKE_BUILD_TYPE=Debug ..
cmake --build . --target MasterMeter_tests
./MasterMeter_tests
```

### Casos de prueba

| Prueba | Resultado esperado |
|--------|-------------------|
| Seno 997 Hz a -23.01 dBFS | LUFS ≈ -23.01 (momentáneo, corto plazo, integrado) |
| 10 s a -23 LUFS + 10 s a -53 LUFS | Integrado ≈ -23 (compuerta activa) |
| Canal único (solo L) | LUFS ≈ -26.02 (−3.01 dB menos) |
| Silencio | LUFS ≤ -100 |
| Seno a fs/4, fase 45°, amplitud 1.0 | Sample peak ≈ -3.01 dB, true peak ≈ 0 dBTP |
| Mono (L = R) | Correlación > 0.99, anchura < 0.01 |
| L = -R | Correlación < -0.99 |
| Senos 100/800/4000/10000 Hz | Energía en bandas 0/1/2/3 respectivamente |

---

## Arquitectura del código

```
MasterMeter/
├── CMakeLists.txt              # Builds VST3 + Standalone + tests
├── Source/
│   ├── PluginProcessor.h/.cpp  # Procesador JUCE, publish de mediciones
│   ├── PluginEditor.h/.cpp     # UI con 3 vistas (minimal/standard/precision)
│   └── Dsp/
│       ├── Biquad.h            # Filtros biquad (DFII transposed)
│       ├── LoudnessMeter.h     # LUFS ITU-R BS.1770-4 / EBU R128
│       ├── PeakMeter.h         # Pico de muestra + true peak (×4 oversampling)
│       └── StereoAndTonal.h    # Correlación, anchura, balance tonal (FFT 1024)
├── Tests/
│   └── dsp_test.cpp            # Tests numéricos sin JUCE
└── .github/workflows/
    └── build.yml               # GitHub Actions (Windows VST3 + Linux tests)
```

---

## Licencia

MIT — libre para uso personal y comercial.

---

**Desarrollado por Alfredo Pro LLC** · me@alfredo.pro
