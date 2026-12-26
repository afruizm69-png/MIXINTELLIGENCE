# MIX INTELLIGENCE

**Plugin VST3 (Windows x64 / macOS Universal, + AU en macOS) de comparación con referencias que no solo mide la diferencia:
te dice qué ajustar y puede aplicarlo.**

![Interfaz](docs/screenshot.png)

- Motor DSP propio: FFT estéreo, Mid/Side, correlación y balance por banda, LUFS (BS.1770-4), True Peak, RMS, PSR, PLR, LRA.
- Comparación **compensada en sonoridad**: subir el volumen no se confunde con tener “más graves”.
- **Recomendaciones cuantificadas** (dB, Hz, % de anchura) y **aplicables** con un EQ M/S de 10 bandas + bass mono integrado.
- **Perfiles de género**: Hardstyle, Rawstyle, Hardcore, Uptempo, Trance y Comercial.
- **Modo “Solo drops”**: compara drop contra drop (detección automática del tramo más fuerte de la referencia).
- **100 % local**: ningún audio ni medida sale del ordenador. IA opcional solo contra un modelo local (Ollama / LM Studio).

---

## 1. Compilar

Requisitos: **CMake ≥ 3.22** y un compilador C++17. JUCE 8 se descarga automáticamente la primera vez (o usa tu copia con `-DJUCE_DIR=...`).

### Windows (x64)
Requiere Visual Studio 2022 con el componente “Desarrollo para el escritorio con C++”.
```bat
cmake -B build -A x64
cmake --build build --config Release --target MixIntelligence_VST3
```
Resultado: `build\MixIntelligence_artefacts\Release\VST3\MIX INTELLIGENCE.vst3`
Cópialo a `C:\Program Files\Common Files\VST3\` (o configura con `-DMI_COPY_PLUGIN=ON` para que se copie solo).

### macOS (Apple Silicon + Intel, binario universal)
Requiere Xcode (o Command Line Tools).
```bash
cmake -B build -G Xcode
cmake --build build --config Release --target MixIntelligence_VST3 MixIntelligence_AU
```
Copia `MIX INTELLIGENCE.vst3` a `~/Library/Audio/Plug-Ins/VST3/` y `MIX INTELLIGENCE.component` a `~/Library/Audio/Plug-Ins/Components/`.
Si macOS bloquea un build sin firmar: `xattr -cr ~/Library/Audio/Plug-Ins/VST3/MIX\ INTELLIGENCE.vst3`.
Para distribuir: firma con tu Developer ID y notariza.

### Sin instalar nada: GitHub Actions
Sube la carpeta a un repositorio de GitHub. El workflow `.github/workflows/build.yml` compila Windows y macOS,
pasa los tests y deja el VST3/AU como artefactos descargables.

### Tests
```bash
cmake -B build-tests -DMI_CORE_ONLY=ON && cmake --build build-tests && ./build-tests/mi_core_tests
```
49 tests del núcleo: casos EBU Tech 3341 (LUFS a 44.1/48/96 kHz, gating), true peak, M/S, correlación,
compensación de sonoridad, inspector de anchura, bucle cerrado “recomendar → aplicar → re-medir”, bass mono, detección de drop.
Con `-DMI_BUILD_PLUGIN_TESTS=ON` se compila además un test de integración del plugin completo (sin interfaz).

---

## 2. Flujo de trabajo

1. Inserta MIX INTELLIGENCE **al final del bus master** (después de tu limitador).
2. **Arrastra** una o varias referencias (WAV, AIFF, FLAC, OGG, MP3; hasta 8 slots).
3. Elige **Género** y **Comparar: Solo drops** (recomendado en hard dance) o *Canción completa*.
4. Reproduce el **drop de tu mezcla** 15–30 s. La puntuación de similitud y las recomendaciones aparecen solas.
5. **A / B** para escuchar. Con *Level Match* la referencia suena a la misma sonoridad que tu mezcla.
   *Reproducción ref*: **Bucle drop** repite el drop de la referencia; **Sync host** la sigue con la línea de tiempo.
6. **Aplicar marcadas / Aplicar todo**. El análisis de la mezcla se reinicia solo: reproduce otra vez el mismo
   tramo y repite hasta que la similitud deje de subir. **Deshacer** revierte el último paso.
7. **Clic en el espectro** = inspector de banda (1/3 de octava) en cualquier frecuencia:
   diferencias Mid/Side, correlación, y el valor exacto del control de anchura para igualar la referencia.

> Las correcciones del plugin son un punto de partida rápido. La mejor práctica es trasladarlas a las pistas
> (EQ del kick, anchura de los leads…). Las recomendaciones de dinámica (PSR, clipper, true peak) son consejos:
> el plugin no incluye limitador a propósito.

---

## 3. Cómo funciona el motor

| Medida | Implementación |
|---|---|
| Espectro | STFT Welch, Hann, 8192 puntos (≈5,9 Hz a 48 kHz), 50 % solape. Una FFT compleja por trama: `z = L + jR`. |
| Mid / Side | Por bin: `M = (L+R)/2`, `S = (L−R)/2`, obtenidos de \|L\|², \|R\|² y Re(L·R*). |
| Correlación por banda | `Σ Re(L·R*) / √(ΣL² · ΣR²)` dentro de la banda (equivale a la correlación temporal de la señal filtrada). |
| Balance L/R | `10·log10(ΣR² / ΣL²)` por banda. |
| Sonoridad | ITU-R BS.1770-4: K-weighting analítico para cualquier fs, momentary / short-term / integrated con gating, LRA (EBU 3342). |
| True Peak | Sobremuestreo polifásico x4 (x2 a 88,2/96 kHz), FIR Kaiser de 48 taps. |
| PSR / PLR | Pico true-peak de los últimos 3 s − short-term (promediado en el foco); TP − integrada. |
| Punch low-end | Factor de cresta de 40–150 Hz (Mid) cada 100 ms: mide cuánto transitorio conserva el kick. |
| Compensación | Ambos espectros se normalizan a su sonoridad ponderada K y se ancla la mediana de diferencias: así sale la corrección mínima. |
| Anchura | `w = √(r_ref / r_mix)`, con `r = S/M` en potencia: es el valor exacto de un control de anchura M/S (S' = w·S). |
| Corrección | EQ independiente en Mid y en Side (10 bandas). Las ganancias se ajustan iterativamente para que la respuesta combinada clave el objetivo en cada banda. Bass mono = HPF Linkwitz-Riley 24 dB/oct en el Side. |

**Ejemplo a 500 Hz:** se mide la banda 445–561 Hz (1/3 de octava). Si tu S/M es −12 dB y el de la referencia −6 dB,
`w = √(10^(−0,6) / 10^(−1,2)) = 2,0`: el control de anchura debe ir al **200 %** (o +6 dB en Side). Si la correlación de
tu mezcla en esa banda es baja y la de la referencia no, el plugin **no recomienda ensanchar** y avisa de un posible problema de fase.

### Perfiles de género
Cada perfil define etiquetas de banda propias (p. ej. *Fundamental kick*, *Tail*, *Screech*), tolerancias por banda,
pesos para la puntuación, frecuencia de mono en graves (Hardstyle 150 Hz, Rawstyle/Uptempo 180 Hz, Trance 120 Hz…),
rangos típicos de LUFS/PSR y techo de true peak. La frecuencia de bass mono se **aprende de la referencia**
(hasta dónde es realmente mono), limitada por el criterio del género. Los valores están en
`Source/Core/GenreProfiles.cpp` y son orientativos: la referencia manda.

---

## 4. IA local (opcional)

Desactivada por defecto. El motor DSP genera las recomendaciones y el **Informe** sin IA.
Para explicaciones en lenguaje natural más ricas:

1. Instala [Ollama](https://ollama.com) y ejecuta `ollama pull llama3.1:8b` (o usa LM Studio / llama.cpp server).
2. En el plugin: **IA…** → *Activar IA local* → elige el tipo de API.
3. Pulsa **Explicar con IA local**.

Garantías de privacidad (en `LocalAIClient.cpp`): solo se aceptan `localhost`, `127.0.0.1` o `::1`; cualquier otra
dirección se rechaza antes de conectar. Solo se envía un resumen numérico (LUFS, dB por banda, correlaciones), nunca audio.

---

## 5. Estructura

```
Source/Core/        Núcleo DSP y motor de recomendaciones (C++17 puro, sin JUCE, testeado)
  Analyzer, SpectralAnalyzer, LoudnessMeter, TruePeakMeter, OfflineAnalysis
  ComparisonEngine, RecommendationEngine, GenreProfiles, CorrectionProcessor, ExplanationBuilder
Source/Plugin/      Capa JUCE: procesador, referencias, análisis en hilo de fondo, IA local, interfaz
Tests/              Tests del núcleo, test de integración del plugin y renderizador de la interfaz
```

Seguridad en tiempo real: el hilo de audio solo copia muestras a un FIFO sin bloqueo y aplica el EQ
(≈0,2 % de un núcleo). Todo el análisis corre en segundo plano; las referencias se analizan offline (~40× tiempo real).

## 6. Limitaciones conocidas / siguientes pasos

- Las referencias se cargan en memoria (≈140 MB por 6 min a 48 kHz). Límite: 15 min por referencia.
- Los perfiles de género son un punto de partida razonable; afinarlos con un corpus de referencias reales de cada estilo
  (p. ej. 20 tracks por género) es la mejora de mayor impacto.
- Sin limitador/clipper integrado (decisión de diseño); las recomendaciones de dinámica son orientativas.
- Comparación por secciones (intro / break / drop) más allá del modo “Solo drops”.
- Antes de vender el plugin, revisa las licencias de JUCE 8 (gratuita por debajo de cierto umbral de ingresos, comercial por encima)
  y del SDK VST3 de Steinberg (incluido en JUCE).
