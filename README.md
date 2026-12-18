# DRUM DNA · 0.1 experimental

Extracción local y sampler. El editor autónomo prepara el kit que leen las instancias nuevas del instrumento. Los plugins todavía no integran el editor gráfico. Consulta [ESTADO.md](ESTADO.md) para las mediciones y las funciones pendientes.

## macOS Apple Silicon

Se necesita Xcode reciente con C++23 para el SDK de Apple, CMake 3.25 o posterior y Git. El motor usa C++20. El script descarga las revisiones fijadas de los dos SDK en build-mac/deps y genera el proyecto Xcode. Este procedimiento requiere validación en un Mac. No instala ni reemplaza plugins.

```sh
./scripts/mac.sh
open build-mac/DrumDNA.xcodeproj
open build-mac/Release/DrumDNA.app
```

Para una instalación de prueba local, tras compilar, cierra el DAW y copia los bundles nuevos. Los comandos conservan cualquier instalación previa.

```sh
base="$HOME/Library/Audio/Plug-Ins"
mkdir -p "$base/Components" "$base/VST3"
test -e "$base/Components/DrumDNAUnit.component" || ditto build-mac/Release/DrumDNAUnit.component "$base/Components/DrumDNAUnit.component"
test -e "$base/VST3/DrumDNAVST.vst3" || ditto build-mac/VST3/Release/DrumDNAVST.vst3 "$base/VST3/DrumDNAVST.vst3"
auval -v aumu DnA1 RgMs
```

Si el componente no aparece, vuelve a iniciar sesión y revisa el gestor de plugins de Logic. La firma para distribución y la notarización están pendientes.

1. En la aplicación abre un audio con Import o suéltalo en SOURCE. OFF ejecuta análisis DSP. Pulsa en la onda para escuchar desde ese punto.
2. Pulsa un pad para seleccionarlo y oír su toma. Take recorre los golpes del grupo por puntuación mientras la fuente esté cargada. Clean atenúa el fondo estimado a partir de la cola. Un valor alto puede acortar platos o resonancias. HP y LP a cero desactivan los filtros.
3. Cada fila MIDI pertenece a un pad del banco activo. Un clic inserta o elimina un evento cercano. Variation parte de la detección original y Reset original la recupera. Undo y Redo manejan el historial MIDI de la sesión.
4. Save kit crea un archivo portátil. Export crea una carpeta con samples originales y procesados, pistas por pad, mezcla reconstruida y MIDI. Selecciona un destino nuevo. El preset incluye la toma activa, no la canción ni el resto de tomas.
5. Use in plugin escribe ~/Music/DRUM DNA/Kit.drumdna. Crea una instancia nueva y dispara las notas MIDI del kit. Sin ese archivo, el instrumento genera ocho sonidos de prueba por síntesis. Activa en el host cada bus auxiliar elegido. El AU mezcla las rutas en estéreo. El acceso al directorio puede depender del sandbox del host.

## Motor y línea de comandos

El motor, el VST3 y la utilidad funcionan sin Python en ejecución. En la máquina de desarrollo Linux, activa primero el entorno con `source /workspace/.drummer-tools/bin/activate`.

```sh
cmake -S . -B build-core -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-core -j4
ctest --test-dir build-core --output-on-failure
build-core/drumdna build-core/loop.wav build-core/demo 24
build-core/drumdna build-core/demo/Kit.drumdna build-core/reexport 32
```

La utilidad acepta RIFF WAV mono o estéreo, PCM 16/24/32 o float32. El último argumento elige PCM 16/24 o float32. Se requiere una carpeta de salida inexistente. Para otros formatos usa AVAudioFile en el Mac según los códecs disponibles o convierte previamente a WAV. Los WAV float conservan picos por encima de 0 dBFS. Los PCM recortan los excesos.

## VST3 y pruebas externas en Linux

```sh
git clone --no-checkout https://github.com/steinbergmedia/vst3sdk.git build-sdk
git -C build-sdk checkout --detach 3cdf9ca5d1f5b1b21e0a86832aa4abe55607bd96
git -C build-sdk submodule update --init base cmake public.sdk pluginterfaces
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DVST3_SDK="$PWD/build-sdk"
cmake --build build -j4 --target DrumDNAVST validator checks dna_cli
ctest --test-dir build --output-on-failure
build/bin/Release/validator build/VST3/Release/DrumDNAVST.vst3
python -m pip install numpy==2.2.4 mido==1.3.3 pedalboard==0.9.17
python tests/workflow.py build/drumdna build/VST3/Release/DrumDNAVST.vst3
```

Los lectores externos de pruebas requieren Python. Con el motor solo basta CTest. Los SDK se descargan por separado y conservan sus propias licencias.
