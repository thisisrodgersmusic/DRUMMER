import Foundation
@main struct Test {
    static func main() async throws {
        let folder = URL(fileURLWithPath:CommandLine.arguments[1],isDirectory:true)
        for mode in Mode.allCases {
            let source = folder.appendingPathComponent(mode == .image ? "sample.png" : "sample.mp4")
            for format in mode.formats {
                var r = Recipe(mode:mode,format:format)
                if mode != .image { r.start = 0.15; r.end = 0.65 }
                let url = try await Engine.convert(source,into:folder,recipe:r)
                print(mode.rawValue,format,url.lastPathComponent)
                guard url != source else { throw Problem("Se sobrescribió el original") }
            }
        }
    }
}
