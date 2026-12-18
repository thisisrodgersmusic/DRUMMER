import SwiftUI
import AVKit
import UniformTypeIdentifiers

struct Item: Identifiable {
    let id = UUID()
    let url: URL
    var start = 0.0, end = 0.0
    var status = "Pendiente"
    var result: URL?
}

@MainActor final class Studio: ObservableObject {
    @Published var queue: [Item] = []
    @Published var selected: UUID?
    @Published var recipe = Recipe()
    @Published var folder = FileManager.default.urls(for: .downloadsDirectory, in: .userDomainMask)[0]
    @Published var link = ""
    @Published var notice = "Listo"
    @Published var busy = false
    @Published var player: AVPlayer?
    @Published var image: NSImage?
    @Published var duration = 0.0
    @Published var completed = 0
    private var job: Task<Void,Never>?
    private let cache = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
    deinit { try? FileManager.default.removeItem(at: cache) }
    var current: Int? { queue.firstIndex { $0.id == selected } }

    func choose(_ directory: Bool) {
        let panel = NSOpenPanel()
        panel.canChooseDirectories = true
        panel.canChooseFiles = !directory
        panel.allowsMultipleSelection = !directory
        panel.canCreateDirectories = directory
        guard panel.runModal() == .OK else { return }
        if directory, let url = panel.url { folder = url }
        else { add(panel.urls) }
    }
    func add(_ urls: [URL]) {
        let fm = FileManager.default
        var seen = Set(queue.map(\.url))
        let first = queue.count
        for url in urls where url.isFileURL {
            let children: [URL]
            if (try? url.resourceValues(forKeys: [.isDirectoryKey]))?.isDirectory == true {
                children = (fm.enumerator(at: url, includingPropertiesForKeys: [.isRegularFileKey],options:[.skipsHiddenFiles,.skipsPackageDescendants])?.allObjects as? [URL] ?? []).sorted { $0.path < $1.path }
            } else { children = [url] }
            for u in children where seen.insert(u).inserted {
                guard (try? u.resourceValues(forKeys:[.isRegularFileKey]))?.isRegularFile == true else { continue }
                if children.count > 1 {
                    guard let type = UTType(filenameExtension: u.pathExtension),
                          type.conforms(to:.audiovisualContent) || type.conforms(to:.image) ||
                          ["mkv","webm","opus","flac"].contains(u.pathExtension.lowercased()) else { continue }
                }
                queue.append(Item(url:u))
            }
        }
        guard queue.count > first else { notice = "Sin archivos nuevos"; return }
        if first == 0, let type = UTType(filenameExtension: queue[first].url.pathExtension) {
            if type.conforms(to:.image) { mode(.image) }
            else if type.conforms(to:.movie) { mode(.video) }
            else if type.conforms(to:.audio) { mode(.audio) }
        }
        select(queue[first].id)
        notice = "\(queue.count-first) añadidos"
    }
    func mode(_ value: Mode) {
        recipe.mode = value
        recipe.format = value.formats[0]
        if recipe.rate == 96000 { recipe.rate = 0 }
    }
    func select(_ id: UUID?) {
        player?.pause()
        player = nil
        image = nil
        duration = 0
        selected = id
        guard let i = current else { return }
        let url = queue[i].url
        if let type = UTType(filenameExtension:url.pathExtension), type.conforms(to:.image) {
            image = NSImage(contentsOf:url)
            return
        }
        let asset = AVURLAsset(url:url)
        player = AVPlayer(playerItem: AVPlayerItem(asset: asset))
        Task {
            if let time = try? await asset.load(.duration), selected == id, time.seconds.isFinite {
                duration = max(0,time.seconds)
            }
        }
    }
    func remove(_ id: UUID) {
        queue.removeAll { $0.id == id }
        if selected == id { select(queue.first?.id) }
    }
    func download() {
        guard let url = URL(string:link.trimmingCharacters(in:.whitespacesAndNewlines)),
              url.scheme?.lowercased() == "https", url.host != nil else { notice = "Usa una URL HTTPS directa"; return }
        busy = true
        notice = "Descargando…"
        job = Task {
            defer { busy = false; job = nil }
            do {
                let (temp,response) = try await URLSession.shared.download(from:url)
                guard let http = response as? HTTPURLResponse, (200...299).contains(http.statusCode),
                      http.url?.scheme == "https", let mime = http.mimeType,
                      ["audio/","video/","image/"].contains(where: { mime.hasPrefix($0) }) else {
                    throw Problem("Usa un enlace directo a un archivo de audio, vídeo o imagen.")
                }
                try Task.checkCancellation()
                let dir = cache.appendingPathComponent(UUID().uuidString)
                try FileManager.default.createDirectory(at:dir,withIntermediateDirectories:true)
                let name = ((response.suggestedFilename ?? "Media") as NSString).lastPathComponent
                guard !["",".",".."].contains(name) else { throw Problem("Nombre inválido") }
                let target = dir.appendingPathComponent(name)
                try FileManager.default.moveItem(at:temp,to:target)
                add([target])
                link = ""
            } catch { notice = Task.isCancelled ? "Cancelado" : error.localizedDescription }
        }
    }
    func cancel() { job?.cancel() }
    func run() {
        guard !busy, !queue.isEmpty else { return }
        player?.pause()
        busy = true
        completed = 0
        job = Task {
            defer { busy = false; job = nil }
            for i in queue.indices {
                if Task.isCancelled { break }
                var plan = recipe
                if plan.mode != .image { plan.start = queue[i].start; plan.end = queue[i].end }
                queue[i].result = nil
                queue[i].status = "Convirtiendo…"
                notice = "\(i+1) / \(queue.count)"
                do {
                    let out = try await Engine.convert(queue[i].url,into:folder,recipe:plan)
                    queue[i].result = out
                    queue[i].status = "Listo · \(out.lastPathComponent)"
                    completed += 1
                } catch {
                    queue[i].status = Task.isCancelled ? "Cancelado" : error.localizedDescription
                }
            }
            notice = Task.isCancelled ? "Cancelado" : "\(completed) de \(queue.count) convertidos"
        }
    }
}
