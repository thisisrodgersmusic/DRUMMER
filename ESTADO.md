# Estado verificable de DRUM DNA

Prototipo independiente basado en la especificación escrita. La [página de producto](https://imperiumsounds.com/products/drumkit-clone) y el [vídeo](https://www.youtube.com/watch?v=gF4cLyJgZsY&t=13s) devolvieron 403. No se comprobó paridad visual, funcional ni sonora.

| Área | Implementado | Pendiente o limitado |
|---|---|---|
| Arquitectura | Biblioteca C++20, CLI, VST3 oficial Linux. Código Swift/AppKit, vDSP y AU con SDK Apple | Compilación ARM64, pruebas M1–M4, Logic, auval, firma. Sin Metal ni mediciones GPU |
| Importación | WAV en CLI. Código AVAudioFile, arrastre, progreso, cancelación y ondas en Mac | OGG sin decodificador propio, zoom, regiones, barras y cambios de tempo. Audio completo en memoria |
| Detección | STFT de 1024, flujo logarítmico, RMS, pico, umbral local, ajuste de ataque en muestras y protección de 22 ms | STFT multirresolución, fase avanzada, flams cortos, simultaneidad y polifonía de análisis |
| Clasificación | Nueve familias heurísticas, espectro y envolvente, similitud coseno, tomas ordenadas por nivel, espacio hasta el siguiente golpe y cola | Embeddings, aprendizaje, multietiqueta, corrección de familia, cambios de kit. El timbre de la mezcla puede alterar el grupo |
| Separación | Adaptador Core ML opcional escrito, sin validar. OFF funciona con DSP | Sin modelo distribuido ni conversión probada. No hay separación neuronal verificada |
| CLEAN | Máscara espectral estéreo común por ventanas, solapamiento, puerta suave y protección inicial de 15 ms. Original reversible | No reconstruye fuentes ni resintetiza graves. La cola puede incluir señal útil |
| Sampler | 64 pads, 128 voces, GM inicial, mute, solo, choke y límites por pad en motor. Selección de toma, nombre y bancos en código AppKit | MIDI Learn, sustitución por arrastre, copiar e intercambiar pads. Preescucha de la app mediante WAV temporal, sin polifonía en la app |
| Edición | Ganancia, panorama, tono, cents, filtros, Q, ataque, fade, invertir, normalizar y reverse. Recorte y curvas en motor. Interpolación cúbica y prefiltro al subir tono | Edición gráfica de límites, precisión con Shift, conversión de calidad de estudio y compensación completa de aliasing |
| MIDI | Estimación de BPM por intervalos, timing libre, velocidad, archivo tipo 0 de 960 PPQ, cuantización opcional en API C++. Editor básico con historial y variación reproducible por semilla en motor | Primer evento como origen provisional, 120 BPM por defecto sin evidencia, sin downbeat fiable, patrones por sección, selección múltiple, sincronía DAW, arrastre MIDI ni generador completo |
| Plugins | Entrada MIDI, principal y ocho auxiliares estéreo VST3, estado binario. AU estéreo con código de restauración | Sin GUI dentro del plugin, sin salida MIDI en vivo. Estado concurrente, sandbox y recuperación en DAW real sin validar |
| Exportación | Kit v1 little-endian de 64 bits, WAV y MIDI por pad y combinados, ruteo, patrón original y actual | Sin biblioteca de presets, metadatos ampliados ni historial persistente. Las pistas aisladas pueden diferir de la mezcla por choke entre pads |
| Rendimiento | Voces fijas, preparación fuera del render, sin asignaciones, disco ni mutex explícitos en render. Sin búfer de latencia añadido por el sampler | No se ha validado tiempo real extremo, cambios de estado concurrentes, suavizado continuo ni prevención completa de clicks. El render offline limita la salida a 200 millones de frames |

## Mediciones en Linux x86_64

- CTest en Release y con ASan y UBSan. Reproducción en 44,1 / 48 / 88,2 / 96 / 192 kHz, bloques de 32 a 2048 en potencias de dos. Incluye ruteo, cancelación, silencio, WAV, preset, edición MIDI y puente C.
- Diez bombos sintéticos en contrafase estéreo a 48 kHz, 120 BPM. Diez detecciones y error máximo de 6 muestras (0,125 ms). CLEAN al máximo redujo una cola tonal estacionaria unos 40 dB en el ensayo específico con puerta y máscara. No es una medida de separación musical.
- tests/workflow.py genera pistas conocidas de bombo, caja y hat cerrado y lee MIDI con Mido. Tolerancia de 20 ms, correspondencia uno a uno por nota. Son pruebas de desarrollo con timbres repetidos, sin solapamientos. No son una evaluación independiente.

| Mezcla de 8 s | Detecciones | P / R / F1 por cada una de las tres notas | Error medio de aciertos | BPM |
|---|---:|---|---:|---:|
| Solo batería | 32 de 32 | 1 / 1 / 1 | 0 ms tras redondeo MIDI | 120 |
| Batería y tono de 330 Hz | 32 correctas y 1 tom falso | 1 / 1 / 1 | 0,26 ms | 120 |

El tom adicional reduce la precisión global a 32/33. En ambos casos la reexportación desde el preset produjo WAV y MIDI idénticos. El fragmento test.mp3 de Demucs e976d93 se convirtió a PCM16 con FFmpeg. La CLI detectó 128 eventos y estimó 113 BPM en 20 s de música, con 1,39 s de ejecución incluida la exportación y 19,2 MiB de RSS máximo en una pasada. No hay anotaciones para verificar esas estimaciones. Faltan mezclas etiquetadas de los diez géneros solicitados.

El validador oficial del SDK VST3 pasó 47 pruebas con cero fallos. El instrumento implementa procesamiento float32, sin parámetros automatizables. El host de prueba Pedalboard disparó la nota 36 y obtuvo dos canales de 24 000 muestras a 48 kHz con pico 0,536. No equivale a probar macOS.

## Separación y licencias

Se revisaron los repositorios de [HTDemucs](https://github.com/facebookresearch/demucs/tree/e976d93), [KUIELab MDX-Net](https://github.com/kuielab/mdx-net/tree/bbd46db) y [BS-RoFormer y Mel-Band RoFormer](https://github.com/lucidrains/BS-RoFormer/tree/0f3717f). Los tres árboles consultados contienen licencia MIT para código. No se incorporó su código ni se verificaron derechos de distribución comercial de pesos concretos.

HTDemucs dispone de una fuente de batería explícita y sería el primer candidato para comparar. MDX-Net requiere verificar las ramas y el objetivo del checkpoint. Los RoFormer requieren evaluar atención y reconstrucción de bandas, además de conseguir pesos específicos de batería. Un checkpoint vocal no resuelve la extracción solicitada. No hay mediciones comparables de calidad, velocidad, memoria o compatibilidad Core ML en Apple Silicon. Falta seleccionar y validar un modelo especializado con licencia apropiada.

El adaptador experimental busca ~/Music/DRUM DNA/Drums.mlmodelc al iniciar. Requiere estéreo a 44,1 kHz, entrada mix y salida drums Float32 [1,2,352800] alineadas sin desplazamiento. FULL cubre la pista en ventanas de 8 s con 1 s de cruce coseno. FAST selecciona hasta tres ventanas según cresta y cambios de amplitud, deja el resto en silencio y conserva las posiciones. La forma de onda representa la señal analizada. Una ruta existente solo habilita el intento de carga. No se reemplaza un fallo de inferencia por filtros. Pendientes pesos, verificación del contrato, pruebas de bordes y comparación con stems reales.
