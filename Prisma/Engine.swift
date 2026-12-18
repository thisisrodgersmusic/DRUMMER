import Foundation
import ImageIO
import UniformTypeIdentifiers

enum Mode: String, CaseIterable {
    case audio = "Audio", video = "Vídeo", extract = "Vídeo a audio", image = "Imagen"
    var formats: [String] {
        switch self {
        case .audio, .extract: return ["MP3","WAV 24","WAV 16","FLAC","AIFF","M4A","AAC","OPUS"]
        case .video: return ["MP4","MOV","MKV","WEBM"]
        case .image: return ["JPG","PNG","WEBP","TIFF","HEIC"]
        }
    }
}

struct Recipe {
    var mode = Mode.audio
    var format = "MP3"
    var rate = 0, channels = 0, bitrate = 256, quality = 20
    var start = 0.0, end = 0.0
    var ext: String { format.hasPrefix("WAV") ? "wav" : format.lowercased() }
    func arguments(_ input: URL, _ output: URL) -> [String] {
        var a = ["-nostdin","-hide_banner","-loglevel","error","-n","-protocol_whitelist","file,pipe"]
        if mode != .image && start > 0 { a += ["-ss",String(start)] }
        a += ["-i",input.path]
        if mode != .image && end > 0 { a += ["-t",String(end-start)] }
        switch mode {
        case .audio, .extract:
            a += ["-map","0:a:0","-vn"]
            let codecs = ["MP3":"libmp3lame","WAV 24":"pcm_s24le","WAV 16":"pcm_s16le","FLAC":"flac","AIFF":"pcm_s24be","M4A":"aac","AAC":"aac","OPUS":"libopus"]
            a += ["-c:a",codecs[format]!]
            if ["MP3","M4A","AAC","OPUS"].contains(format) { a += ["-b:a","\(bitrate)k"] }
            if rate > 0 && format != "OPUS" { a += ["-ar",String(rate)] }
            if channels > 0 { a += ["-ac",String(channels)] }
        case .video:
            let web = format == "WEBM"
            a += ["-map","0:V:0","-map","0:a:0?","-vf","pad=ceil(iw/2)*2:ceil(ih/2)*2","-pix_fmt","yuv420p","-c:v",web ? "libvpx-vp9" : "libx264","-crf",String(quality),"-c:a",web ? "libopus" : "aac"]
            a += web ? ["-b:v","0","-row-mt","1"] : ["-preset","fast"]
            if ["MOV","MP4"].contains(format) { a += ["-movflags","+faststart"] }
        case .image:
            a += ["-map","0:v:0","-frames:v","1","-update","1"]
            if format == "WEBP" { a += ["-c:v","libwebp","-quality","92"] }
            if format == "JPG" { a += ["-q:v","2"] }
        }
        return a + [output.path]
    }
}

struct Problem: LocalizedError {
    let message: String
    init(_ text: String) { message = text }
    var errorDescription: String? { message }
}

enum Engine {
    static let fm = FileManager.default
    static func convert(_ source: URL, into folder: URL, recipe r: Recipe) async throws -> URL {
        guard r.mode.formats.contains(r.format), r.start >= 0, r.start.isFinite, r.end.isFinite,
              r.end == 0 || r.end > r.start else { throw Problem("Comprueba el formato y los puntos de corte.") }
        let base = source.deletingPathExtension().lastPathComponent
        let tmp = folder.appendingPathComponent(".prisma-\(UUID().uuidString).\(r.ext)")
        defer { try? fm.removeItem(at: tmp) }
        try Task.checkCancellation()
        if r.format == "HEIC" {
            guard let image = CGImageSourceCreateWithURL(source as CFURL, nil),
                  let frame = CGImageSourceCreateImageAtIndex(image, 0, nil),
                  let writer = CGImageDestinationCreateWithURL(tmp as CFURL, UTType.heic.identifier as CFString, 1, nil)
            else { throw Problem("No se puede codificar esta imagen como HEIC.") }
            CGImageDestinationAddImage(writer, frame, nil)
            guard CGImageDestinationFinalize(writer) else { throw Problem("Error al escribir HEIC.") }
        } else {
            let tool = Bundle.main.executableURL!.deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("Helpers/ffmpeg")
            let process = Process()
            process.executableURL = tool
            process.arguments = r.arguments(source, tmp)
            let log = fm.temporaryDirectory.appendingPathComponent(UUID().uuidString)
            guard fm.createFile(atPath: log.path, contents: nil) else { throw Problem("Sin espacio temporal.") }
            defer { try? fm.removeItem(at: log) }
            let handle = try FileHandle(forWritingTo: log)
            defer { try? handle.close() }
            process.standardError = handle
            try process.run()
            while process.isRunning {
                if Task.isCancelled {
                    process.terminate()
                    process.waitUntilExit()
                    throw CancellationError()
                }
                try? await Task.sleep(nanoseconds: 100_000_000)
            }
            guard process.terminationStatus == 0 else {
                let detail = (try? String(contentsOf: log, encoding: .utf8)) ?? ""
                throw Problem(detail.isEmpty ? "No se pudo convertir el archivo." : String(detail.prefix(450)))
            }
        }
        try Task.checkCancellation()
        guard (try tmp.resourceValues(forKeys:[.fileSizeKey]).fileSize ?? 0) > 0 else { throw Problem("Resultado vacío. Comprueba el corte.") }
        for n in 0..<10000 {
            let name = base + (n == 0 ? "" : " (\(n))") + "." + r.ext
            let target = folder.appendingPathComponent(name)
            if !fm.fileExists(atPath: target.path) {
                try fm.moveItem(at: tmp, to: target)
                return target
            }
        }
        throw Problem("Hay demasiados archivos con el mismo nombre.")
    }
}
