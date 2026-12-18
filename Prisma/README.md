# Prisma · conversor local

Aplicación independiente de DRUM DNA para macOS 13 o superior en Apple Silicon. No requiere cuentas ni instalar FFmpeg. La conexión solo es necesaria para descargar archivos por URL.

## Uso

1. Descarga el artefacto **Prisma-macOS** del último [flujo correcto](https://github.com/thisisrodgersmusic/DRUMMER/actions/workflows/prisma.yml). Descomprime el archivo y después Prisma-arm64.zip. Mueve Prisma.app a Aplicaciones.
2. Arrastra archivos o una carpeta, o pega una URL HTTPS directa de medios que tengas permiso para descargar. El archivo descargado queda temporalmente en la cola. Convierte para guardar una copia permanente. No se admiten páginas web ni contenido protegido.
3. Selecciona Audio, Vídeo, Vídeo a audio o Imagen. El formato y los ajustes de salida se aplican a toda la cola. Agrupa archivos compatibles. Puedes marcar puntos IN y OUT por archivo en el reproductor o escribir segundos. OUT 0 conserva el resto del archivo.
4. El botón de carpeta permite cambiar el destino. Por defecto es Descargas. Convertir procesa de uno en uno, conserva los originales y numera las coincidencias. La lupa muestra cada resultado en Finder. Volver a pulsar Convertir procesa de nuevo la cola.

El reproductor depende de AVFoundation y puede no mostrar archivos que FFmpeg sí convierte. Imagen exporta un único fotograma. HEIC utiliza ImageIO. La salida de vídeo usa H.264 y AAC o VP9 y Opus para WebM. No hay versión para Windows o Intel. Esta versión de prueba tiene firma ad hoc, sin notarización de Apple. Gatekeeper puede impedir la apertura.

## Compilar y probar

Desde un Mac Apple Silicon con Xcode instalado, ejecuta en la raíz del repositorio:

```sh
./Prisma/build.sh
./Prisma/test.sh
open Prisma/build/Prisma.app
```

La compilación verifica el SHA-256 de la distribución imageio-ffmpeg 0.6.0 para macOS ARM64 y extrae FFmpeg 7.1. FFmpeg se invoca como proceso externo. La compilación incluye componentes GPL. Consulta las licencias incluidas en Contents/Resources y [FFmpeg](https://ffmpeg.org/legal.html) antes de redistribuir. Las pruebas generan material sintético, convierten todos los formatos y vuelven a abrir los resultados.
