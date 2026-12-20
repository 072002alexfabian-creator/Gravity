# Gravity (VST3 para Windows) — Fase 1

Plugin que lee una canción (MP3, FLAC o WAV), detecta tempo y escala, y clona **un one-shot** de KICK, SNARE, CLAP, HI-HAT o BAJO con su patrón MIDI. Los dos se arrastran al Channel Rack o a la playlist de FL Studio (o a cualquier DAW).

> **Estado honesto.** El motor de análisis y clonado (`engine/`) se compiló y probó en Linux con una canción sintética. La parte JUCE (`src/`: procesador, interfaz, arrastrar y soltar) **no se ha compilado todavía**: en el entorno donde se escribió no hay JUCE ni Windows. Es normal que el primer build de GitHub Actions pida arreglos pequeños. Nada de esto se ha probado dentro de un DAW real.

## Cómo compilar (sin instalar nada en tu PC)
1. Crea un repositorio en GitHub y sube esta carpeta.
2. Pestaña **Actions** → workflow `build` → espera a que termine.
3. Descarga el artefacto `Gravity-VST3-Windows` y copia `Gravity.vst3` a `C:\Program Files\Common Files\VST3\`.
4. En FL Studio: Options → Manage plugins → Find plugins.

Para compilar en local: Visual Studio 2022 + CMake, `cmake -S . -B build && cmake --build build --config Release --target Gravity_VST3`. JUCE se descarga solo (versión `8.0.8`; se cambia con `-DGRAVITY_JUCE_TAG=...`).

Fuentes graffiti (Titan One, Lilita One): el workflow las descarga de `google/fonts`. Si no están en `assets/fonts/TitanOne.ttf` y `LilitaOne.ttf`, el plugin usa una fuente del sistema.

## Uso
1. Suelta la canción sobre la onda (o haz clic en la onda para elegir el archivo). Se analiza una región de 45 s (RÁPIDA) o 120 s (MAX) con más actividad.
2. Elige el tipo de sonido y pulsa **CLONAR**.
3. En ONE-SHOT aparece `‹ 01/20 ›`: hasta 20 **candidatos**. Los primeros son promedios de varios golpes; el resto son **golpes reales sueltos** de la canción (el pie dice en qué minuto está), los más aislados primero. Usa las flechas para recorrerlos.
   - **Clic en la onda del one-shot = suena.** Arrastrarla = exportar el WAV.
   - El botón `LIMPIO`/`ORIG` aparece en todos los sonidos. LIMPIO reconstruye el sonido sin melodía ni ruido de fondo: el **kick** como tono con barrido + caída + click; **snare, clap y hi-hat** como ruido regenerado con el mismo espectro y envolvente (se les resta el fondo constante y se corta el golpe siguiente que arrastraba la grabación); el **bajo** como suma de armónicos de su nota. ORIG deja la grabación tal cual.
4. Ajusta CLEAN, PAN, ATTACK, fades (puntos lima sobre la onda) y el EQ de 8 bandas (flecha bajo PAN). Clic en el número de una perilla para escribir el valor; doble clic restablece.
5. Arrastra el **one-shot** (la onda) o el **patrón** (la pastilla MIDI) al DAW. Los archivos quedan en `%TEMP%\Gravity\` (WAV 24-bit, MIDI).
6. El plugin también suena: toca cualquier nota MIDI (el bajo se transpone respecto a su nota raíz; la batería no cambia de tono).

## Convenciones del MIDI
- Batería: todo en la nota 60 (C5 en FL Studio), que dispara el sample sin cambiar el tono.
- Bajo: la nota 60 es el tono original del one-shot; el resto se escribe relativo a esa raíz (el nombre del archivo incluye la nota raíz).
- Formato MIDI 0, 480 ppq, con tempo y compás. El patrón dura 1, 2 o 4 compases según lo que se repita.

## Cómo funciona el motor (clásico, sin IA)
HPSS (Fitzgerald) en trozos de 12 s → tempo por flujo espectral + autocorrelación + peine → tonalidad (cromagrama + perfiles de Krumhansl-Kessler) sobre la parte armónica → detección de golpes por banda → agrupación por parecido espectral → alineado a nivel de muestra → **apilado con media recortada** (cancela lo que no se repite en cada golpe) → recorte de cola, filtro pasa-altos de fase cero, fades → normalizado a −0,5 dBFS. El bajo usa YIN sobre la parte armónica.

## Limitaciones conocidas
- **No hay garantía de “idéntico”** en mezclas completas: lo que suena a la vez que el golpe (voces, sintetizadores, otro bombo en capa) no se puede separar perfectamente sin modelos neuronales.
- En la prueba sintética (128 BPM, 16 compases, con acorde y melodía de fondo): tempo exacto (127,99) y escala correcta. **Bombo** (candidato 2), **aplauso** (candidato 1) y **hi-hat** (candidato 2) aparecen con correlación >0,9; **snare y bajo no** (el snare se confunde con el aplauso y con restos del bombo; el bajo da el tono raíz correcto pero la forma de onda no coincide). Con música real no hay números todavía: puede que el mejor candidato no sea el primero.
- La reconstrucción LIMPIO está probada solo con sonidos sintéticos: acerca el espectro del snare y del clap al original (error en bandas 7,7→5,3 dB y 9,3→7,4 dB); el hi-hat queda igual (ya salía bien); el bajo mejora poco (correlación 0,68→0,73). Con música real no hay números. No usa IA todavía.
- **Resta por compás donante (nuevo):** si el fondo (acordes, melodía, bajo) se repite igual cada compás, el motor busca otro compás donde ese golpe no suena y lo resta. Sirve para kick y clap; no para un snare que suena en todos los compases, porque no hay compás sin golpe. En la prueba mejoró un poco el kick (correlación 0,94→0,96).
- **Prueba con mp3 de 96 kbps:** tempo, tonalidad, kick (corr 0,96 tras LIMPIO), clap y hi-hat siguen saliendo bien. El snare sigue siendo el punto débil.
- **Patrón MIDI:** los golpes se validan comparándolos con el propio one-shot. En la prueba el patrón de snare y clap salió exacto; el del bombo y el hi-hat solo en parte, y el del bajo es aproximado.
- El inicio de compás es ambiguo entre pulso 1 y 3 en muchas canciones; el patrón puede salir desplazado.
- Sin cola de reverb ni capas largas: el one-shot es el golpe, no el “sample de librería” limpio de una producción.
- Los controles no están expuestos como parámetros automatizables del DAW. Se guardan en el proyecto (tipo, skin, CLEAN/PAN/ATTACK, fades, EQ) pero **no** la canción: hay que volver a soltarla.
- No es un conversor de formatos: .m4a/.aac no están soportados.

## Fase 2 (separación con IA, no incluida)
Para acercarse a “idéntico” en mezclas densas, el siguiente paso es separar con modelos ONNX antes de apilar:
- Stems: BS-RoFormer o HTDemucs (estado del arte). Ojo con las licencias de los **pesos** (algunos son CC-BY-NC-SA: no sirven para vender el plugin).
- Batería: DrumSep (MIT, ~335 MB) o LarsNet (código MIT, pesos con licencia restrictiva).
- Tempo/pulsos: Beat This! (ONNX ~80 MB). Bajo/notas: Basic Pitch (Apache-2.0).
- Ejecución: ONNX Runtime en un hilo aparte; el resto del flujo (clustering, apilado, render) no cambia: solo se sustituye `separateHPSS` por los stems del modelo.
Revisa la licencia de cada peso antes de distribuirlo.

## Estructura
`engine/` motor C++17 sin dependencias (`synth.cpp` = bombo limpio) · `tests/engine_test.cpp` canción sintética y comprobaciones · `src/` procesador e interfaz JUCE · `CMakeLists.txt` · `.github/workflows/build.yml`.


## Fase 7: MIDI de toda la cancion y 50 candidatos

- **50 candidatos** por tipo (antes 20): los apilados mas probables y despues golpes reales sueltos de la cancion.
- **MIDI de toda la cancion**: al elegir un candidato, el motor busca ese sonido en la cancion COMPLETA (no solo en la region
  analizada) con correlacion cruzada por FFT, muestra a muestra. El MIDI que arrastras al Channel Rack es ese archivo
  (`Gravity_<TIPO>_<bpm>bpm_cancion.mid`). Todos los tipos comparten el mismo origen de compases, asi que kick, snare, clap y
  hi-hat quedan alineados entre si. El bajo, por ahora, sigue exportando el patron de bucle.
- **Plantilla que se corrige sola**: antes de buscar, el motor rehace la plantilla apilando (media recortada) los golpes del
  mismo grupo, para que restos de melodia o de otros instrumentos no la contaminen. No es una red neuronal; es aprendizaje
  sobre la propia cancion.
- El patron del bucle que se ve en pantalla sale ahora de esos mismos golpes (sin falsos positivos del bajo).
- Kick limpio: se conserva mas del click y de los agudos del golpe original.
- Prueba en `tests/engine_test.cpp` (variables `REPEAT=6` para una cancion de 3 minutos, `MP3=1` para mp3 de 96 kbps).

## Fase 8 — solo drums, 4 sonidos a la vez, IA, TUNE

- **Un solo boton: EXTRAER DRUMS.** Analiza la cancion arrastrada y deja listos KICK, SNARE, CLAP y HI-HAT (10 candidatos de cada uno). Pulsar un boton cambia de sonido al instante, sin volver a analizar. Se quito el bajo.
- **MIDI de toda la cancion con los 4 sonidos** en un solo archivo (formato 1, una pista y un canal MIDI por sonido, nota 60). Se arrastra al Channel Rack.
- **TUNE** (franja AJUSTES): -12 a +12 semitonos; subir el tono acorta el golpe. Se aplica tambien al WAV exportado.
- **IA (opcional): separador de bateria HT-Demucs en formato ONNX** (licencia MIT). El CMake descarga ONNX Runtime al configurar (si falla, el plugin se compila sin IA y usa el metodo clasico). El modelo (~316 MB) se descarga una sola vez a `%APPDATA%\Gravity\models` la primera vez que se pulsa EXTRAER DRUMS con la IA activada; tambien se puede dejar `htdemucs_ft_drums.onnx` junto al plugin. Si la IA falla, se usa el metodo clasico y el pie de la ventana lo avisa. Boton `IA: ACTIVADA/APAGADA` en el pie.
- Con IA, el analisis de la cancion completa tarda mas (el modelo corre en CPU, por segmentos de 7.8 s con solape del 25 %).
- Archivos nuevos: `src/AiDrums.h/.cpp`. El motor gana `makeDrumsSong`, `writeMidiMulti` y `Song::drumsOnly`.

## Fase 10 — acabado del motor
- `renderShot`: elimina NaN/Inf y la componente continua, recorta la cola (si despues del decaimiento la energia vuelve a subir, se corta ahi, o a -70 dB), cierra en un cruce por cero, inicio sin clic (cruce por cero o fade de 1.5 ms), fades con curvatura (`fadeCurve`) y normalizacion por pico (`normDb`).
- Etapa 2 opcional (`AiDrums::deBleed`): si existe `gravity_debleed.onnx` (junto al plugin, en `%APPDATA%\Gravity\models` o `%ProgramData%\Gravity\Models`) con el contrato descrito en `AiDrums.h` (entrada `mag` / salida `mask`, STFT 4096/1024), se aplica a cada golpe. Si no existe, el pie de la ventana lo avisa: no se finge limpieza.

## Fase 11 — diagnostico de exportacion
Cada vez que se exporta un golpe, el plugin agrega al archivo `Documentos\Gravity_diagnostico.txt`: (1) si el runtime/modelo ONNX estuvo presente y si los drums se separaron por IA, (2) duracion en ms, (3) pico en dBFS y muestras >= 1.0 o NaN/Inf, (4) RMS de graves 20-120 Hz vs medios 300-3000 Hz, (5) primera y ultima muestra (si empiezan/terminan en cero). Implementado en `engine/render.cpp::diagnoseShot` y `GravityProcessor::writeDiagnostic`.

## Fase 12 — compuerta de decaimiento
`renderShot` ahora obliga a que la envolvente despues del pico solo decaiga (`enforceDecay`, `ShotParams::maxDecayDbPerMs` = 0.15 dB/ms). Lo que mantiene el nivel (musica de fondo, bajo, voz) se atenua; en una prueba con un kick sobre un pad sostenido, el pad bajo de -13 dB a -34 dB a los 200 ms. No sustituye a la separacion por IA.

## Fase 13
La IA (separacion de la bateria) queda activada por defecto. Si `onnxruntime.dll` no esta junto al plugin, el aviso lo dice explicitamente y se usa el metodo clasico.

## Fase 14 — filtrado propio por sonido
`renderShot` aplica `soundFilter` segun `ShotParams::soundType`: kick = pasa-bajos 500 Hz tras el clic inicial (6-30 ms) y pasa-altos 25 Hz; snare = pasa-altos 90 Hz; clap = pasa-altos 450 Hz; hi-hat = pasa-altos 3 kHz (todos de fase cero, 4o orden).

## Fase 15 — fila LOW-END (Sub Layer, 40 Hz, Clipper, Pitch en cents)
Ventana de 720 x 690 (diseno aprobado: tablero "PROPUESTA - modulos low-end"). Motor en `engine/lowend.cpp`, parametros en `GravityProcessor::Params::low` y `cents`, interfaz en `PluginEditor::paintLowEnd`.
- **Sub Layer** (FREQ 30-120 Hz, DECAY 60-1500 ms hasta -60 dB, MIX, WT POS): seno que nace en el transitorio del golpe. WT POS lo morfea hacia armonicos impares (tanh); no es un wavetable de libreria. FASE AUTO prueba 8 fases iniciales y elige la de mayor correlacion con los graves del golpe (suma constructiva con cualquier polaridad) y resta del original, con un pasa-bajos de fase cero, la region sub-grave que cede al sub. El nivel del sub se calcula respecto al RMS grave del golpe. MIX = 0 lo apaga.
- **40 Hz** (BOOST, GAIN 0-12 dB, Q 0.3-4): campana a 40 Hz de fase minima (sin pre-eco), igual que el EQ.
- **Clipper** (CEIL -12-0 dB, CLIP, DRUMS): saturacion tanh con sobremuestreo x4; CEIL fija el pico final y se enlaza con la normalizacion. DRUMS empuja menos el ataque (primeros ~3 ms). CLIP = 0 lo apaga.
- **PITCH** en cents (+-100) se suma a TUNE (semitonos).
- Todo se calcula en el hilo de trabajo al renderizar el golpe; `processBlock` no cambia. Doble clic en un mando lo reinicia; clic en su valor permite escribirlo.
- Pruebas: `tests/lowend_test.cpp` (suma constructiva del sub con ambas polaridades, +6 dB medidos a 40 Hz, pico exacto del clipper). La interfaz solo la comprueba el CI de GitHub.
