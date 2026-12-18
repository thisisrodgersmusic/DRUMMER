import AppKit
import AVFoundation

let mint = NSColor(srgbRed: 0.38, green: 0.91, blue: 0.75, alpha: 1)
let colors: [NSColor] = [.systemOrange, .systemPink, .systemRed, mint, .systemGreen, .systemBlue, .systemPurple, .systemYellow]

final class Canvas: NSView {
    var waveform = [Float]()
    var events = [(Int, Double)]()
    var roll = false
    var bank = 0
    var click: ((Int, Double) -> Void)?
    var dropped: ((URL) -> Void)?
    override func draggingEntered(_ sender: NSDraggingInfo) -> NSDragOperation { .copy }
    override func performDragOperation(_ sender: NSDraggingInfo) -> Bool {
        guard let url = sender.draggingPasteboard.readObjects(forClasses: [NSURL.self])?.first as? URL else { return false }
        dropped?(url)
        return true
    }
    override func mouseDown(with event: NSEvent) {
        let p = convert(event.locationInWindow, from: nil)
        click?(min(15, max(0, Int((bounds.height-p.y)*16/bounds.height))), Double(p.x/bounds.width))
    }
    override func draw(_ dirtyRect: NSRect) {
        NSColor(white: 0.09, alpha: 1).setFill()
        bounds.fill()
        let h = bounds.height / 16
        if roll {
            NSColor(white: 0.18, alpha: 1).setFill()
            for i in 1..<16 { NSRect(x: 0, y: h*CGFloat(i), width: bounds.width, height: 1).fill() }
        } else {
            mint.setFill()
            let dx = bounds.width / CGFloat(max(1, waveform.count))
            for (i, peak) in waveform.enumerated() {
                let size = max(1, CGFloat(min(peak, 1))*bounds.height)
                NSRect(x: CGFloat(i)*dx, y: (bounds.height-size)/2, width: dx, height: size).fill()
            }
        }
        for (id, time) in events {
            let x = bounds.width * CGFloat(time)
            if roll && id/16 == bank {
                colors[id%8].setFill()
                NSRect(x: x, y: CGFloat(15-id%16)*h+1, width: 5, height: h-2).fill()
            } else if !roll {
                NSColor.white.withAlphaComponent(0.4).setFill()
                NSRect(x: x, y: 0, width: 1, height: bounds.height).fill()
            }
        }
    }
}

final class Studio: NSObject, NSApplicationDelegate {
    let window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 1000, height: 790), styleMask: [.titled,.closable,.miniaturizable], backing: .buffered, defer: false)
    var dna = dna_new()!
    var pending: DNA?
    var pad: Int32 = 0
    var player: AVAudioPlayer?
    var pads = [NSButton]()
    var sliders = [NSSlider]()
    var switches = [NSButton]()
    let status = NSTextField(labelWithString: "Drop audio on SOURCE")
    let source = Canvas(), sample = Canvas(), roll = Canvas()
    let mode = NSPopUpButton(frame: .zero, pullsDown: false)
    let modelURL = FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent("Music/DRUM DNA/Drums.mlmodelc")
    var modelProgress = 0.0
    let route = NSPopUpButton(frame: .zero, pullsDown: false)
    let progress = NSProgressIndicator()
    let preview = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString+".wav")
    let ranges: [(String,Double,Double)] = [
        ("Gain dB",-60,24),("Pan",-100,100),("Tune",-24,24),("Cents",-100,100),
        ("Attack s",0,0.5),("Fade s",0,1),("Clean %",0,100),("HP Hz",0,20000),("LP Hz",0,20000),("Q",0.1,12)]
    func place(_ v: NSView, _ x: Int, _ y: Int, _ w: Int, _ h: Int) {
        v.frame = NSRect(x: x, y: y, width: w, height: h)
        window.contentView!.addSubview(v)
    }
    func label(_ name: String, _ x: Int, _ y: Int, _ w: Int) {
        let text = NSTextField(labelWithString: name)
        text.font = .monospacedSystemFont(ofSize: 12, weight: .semibold)
        text.textColor = mint
        place(text,x,y,w,20)
    }
    @discardableResult func button(_ title: String, _ tag: Int, _ x: Int, _ y: Int, _ w: Int, _ h: Int = 30) -> NSButton {
        let b = NSButton(title: title, target: self, action: #selector(action(_:)))
        b.bezelStyle = .regularSquare
        b.tag = tag
        place(b,x,y,w,h)
        return b
    }
    func applicationDidFinishLaunching(_ notification: Notification) {
        window.title = "DRUM DNA   /   Studio"
        window.appearance = NSAppearance(named: .darkAqua)
        window.backgroundColor = NSColor(white: 0.135, alpha: 1)
        label("DRUM DNA   01",20,750,130)
        for (i,t) in ["Import","Save kit","Export","Play MIDI","Stop","Cancel"].enumerated() {
            button(t,100+i,160+95*i,745,90)
        }
        place(status,740,749,240,22)
        label("SOURCE    /    DSP",20,710,200)
        mode.addItems(withTitles: ["OFF"])
        if FileManager.default.fileExists(atPath: modelURL.path) {
            mode.addItems(withTitles: ["FAST","FULL"])
        }
        place(mode,215,706,120,26)
        progress.maxValue = 1
        progress.isIndeterminate = false
        place(progress,345,714,635,12)
        place(source,20,600,960,100)
        source.registerForDraggedTypes([.fileURL])
        source.dropped = { [weak self] url in self?.open(url) }
        source.click = { [weak self] _, fraction in self?.play(6,fraction) }
        label("BANK",20,558,65)
        for (i,t) in ["A","B","C","D"].enumerated() {button(t,64+i,90+i*66,553,60)}
        for i in 0..<16 {
            let b = button("",i,20+i%4*99,474-i/4*70,94,65)
            b.font = .systemFont(ofSize: 11, weight: .medium)
            pads.append(b)
        }
        label("SAMPLE",440,558,240)
        button("Take",112,592,553,64)
        button("Name",113,661,553,64)
        route.addItems(withTitles: ["Master","1 Kick","2 Snare","3 Clap","4 Closed Hat","5 Open Hat","6 Tom","7 Percussion","8 Cymbal"])
        route.target = self
        route.action = #selector(routing(_:))
        place(route,740,553,240,28)
        place(sample,440,476,540,70)
        sample.click = { [weak self] _, t in self?.play(4,t) }
        for (i,r) in ranges.enumerated() {
            let x = 440+i%2*276, y = 440-i/2*32
            label(r.0,x,y,78)
            let slider = NSSlider(value: 0, minValue: r.1, maxValue: r.2, target: self, action: #selector(change(_:)))
            slider.tag = i
            place(slider,x+80,y,175,22)
            sliders.append(slider)
        }
        for (i,t) in ["Reverse","Normalize","Polarity","Mute","Solo"].enumerated() {
            let b = NSButton(checkboxWithTitle: t, target: self, action: #selector(change(_:)))
            b.tag = i+10
            place(b,440+i*108,276,108,24)
            switches.append(b)
        }
        label("MIDI   /   CLICK TO ADD OR REMOVE",20,221,340)
        button("Undo",110,324,217,54)
        button("Redo",111,383,217,54)
        button("Variation",106,445,217,120)
        button("Reset original",107,575,217,130)
        button("MIDI file",108,715,217,110)
        button("Use in plugin",109,835,217,145)
        roll.roll = true
        place(roll,20,18,960,185)
        roll.click = { [weak self] row,t in
            guard let self else { return }
            _ = dna_edit(self.dna, Int32(self.roll.bank*16+row), t, 100)
            self.refresh()
        }
        window.center()
        window.makeKeyAndOrderFront(nil)
        NSApp.activate(ignoringOtherApps: true)
        refresh()
    }
    func refresh() {
        for (i,b) in pads.enumerated() {
            let id = Int32(roll.bank*16+i)
            let title = String(cString: dna_name(dna,id))
            b.title = title.isEmpty ? "–" : title+" "+String(dna_note(dna,id))
            b.contentTintColor = id == pad ? .white : colors[i%8]
        }
        route.selectItem(at: Int(dna_param(dna,pad,15)))
        for v in sliders { v.floatValue = dna_param(dna,pad,Int32(v.tag)) }
        for b in switches { b.state = dna_param(dna,pad,Int32(b.tag)) > 0 ? .on : .off }
        roll.events = (0..<dna_count(dna)).map { i in
            var pos = 0.0
            let id = dna_event(dna,i,&pos)
            return (Int(id),pos)
        }
        source.events = roll.events
        update(sample,pad)
        roll.needsDisplay = true
        source.needsDisplay = true
        status.stringValue = "\(Int(dna_bpm(dna))) BPM  ·  \(dna_count(dna)) hits"
    }
    func update(_ canvas: Canvas,_ id: Int32) {
        var peaks = [Float](repeating: 0,count: 960)
        dna_wave(dna,id,&peaks,960)
        canvas.waveform = peaks
        canvas.needsDisplay = true
    }
    func open(_ url: URL) {
        guard pending == nil, let next = dna_new() else { return }
        pending = next
        let selected = mode.indexOfSelectedItem
        modelProgress = 0
        status.stringValue = "Analyzing…"
        let timer = Timer.scheduledTimer(withTimeInterval: 0.1, repeats: true) { [weak self] _ in
            guard let self else { return }
            let value = Double(dna_progress(next))
            self.progress.doubleValue = selected == 0 ? value : 0.8*self.modelProgress + 0.2*value
        }
        DispatchQueue.global(qos: .userInitiated).async {
            let ok: Bool
            if url.pathExtension.lowercased() == "drumdna" {
                ok = dna_file(next,url.path,0,0) != 0
            } else if let f = try? AVAudioFile(forReading: url, commonFormat: .pcmFormatFloat32, interleaved: false),
                      f.length > 0, f.length <= Int64(Int32.max),
                      let b = AVAudioPCMBuffer(pcmFormat: f.processingFormat,frameCapacity: AVAudioFrameCount(f.length)),
                      (try? f.read(into: b)) != nil {
                do {
                    let audio = try selected == 0 ? b : Separator.run(b, modelURL: self.modelURL, fast: selected == 1,
                        cancelled: { dna_progress(next) < 0 }, progress: { value in
                            DispatchQueue.main.async { self.modelProgress = value }
                        })
                    guard let c = audio.floatChannelData else { throw Separator.Failure.format }
                    ok = withExtendedLifetime(audio) {
                        dna_import(next,c[0],c[audio.format.channelCount > 1 ? 1 : 0],Int32(audio.frameLength),Int32(audio.format.sampleRate),0) != 0
                    }
                } catch { ok = false }
            } else { ok = false }
            DispatchQueue.main.async {
                timer.invalidate()
                self.pending = nil
                if ok {
                    dna_free(self.dna)
                    self.dna = next
                    self.pad = 0
                    self.roll.bank = 0
                    self.update(self.source,-1)
                    self.refresh()
                } else {
                    self.status.stringValue = dna_progress(next) < 0 ? "Cancelled" : "Import failed"
                    dna_free(next)
                }
            }
        }
    }
    func play(_ mode: Int32,_ fraction: Double = 0) {
        player?.stop()
        guard dna_file(dna,preview.path,mode,pad) != 0, let p = try? AVAudioPlayer(contentsOf: preview) else { status.stringValue = "Preview unavailable"; return }
        player = p
        p.currentTime = fraction*p.duration
        p.play()
    }
    @objc func routing(_ v: NSPopUpButton) {
        dna_set(dna,pad,15,Float(v.indexOfSelectedItem))
    }
    @objc func change(_ v: NSControl) {
        dna_set(dna,pad,Int32(v.tag),v.floatValue)
        v.toolTip = String(format:"%.2f",v.floatValue)
        update(sample,pad)
    }
    @objc func action(_ b: NSButton) {
        switch b.tag {
        case 0..<16:
            pad = Int32(roll.bank*16+b.tag)
            refresh()
            if !b.title.isEmpty && b.title != "–" { play(4) }
        case 64...67:
            roll.bank = b.tag-64
            pad = Int32(roll.bank*16)
            refresh()
        case 100:
            let panel = NSOpenPanel()
            if panel.runModal() == .OK, let url = panel.url { open(url) }
        case 101,102,108:
            let panel = NSSavePanel()
            panel.nameFieldStringValue = b.tag == 101 ? "Kit.drumdna" : b.tag == 102 ? "DNA Export" : "Drums.mid"
            if panel.runModal() == .OK, let url = panel.url {
                status.stringValue = dna_file(dna,url.path,b.tag == 108 ? 5 : Int32(b.tag-100),-1) != 0 ? "Saved" : "Export failed"
            }
        case 103: play(3)
        case 104: player?.stop()
        case 105: if let job = pending { dna_cancel(job) }
        case 106,107:
            _ = dna_variation(dna,UInt32.random(in: 1...999999),b.tag == 106 ? 0.55 : 0,0.12)
            refresh()
        case 110,111:
            if dna_history(dna,Int32(b.tag-110)) != 0 { refresh() }
        case 112:
            let number = dna_take(dna,pad)
            if number > 0 {
                refresh()
                play(4)
                status.stringValue = "Take "+String(number)
            } else { status.stringValue = "Import source for takes" }
        case 113:
            let alert = NSAlert()
            alert.messageText = "Pad name"
            let field = NSTextField(string: String(cString: dna_name(dna,pad)))
            field.frame = NSRect(x: 0,y: 0,width: 220,height: 26)
            alert.accessoryView = field
            alert.addButton(withTitle: "Save")
            alert.addButton(withTitle: "Cancel")
            if alert.runModal() == .alertFirstButtonReturn {
                dna_rename(dna,pad,field.stringValue)
                refresh()
            }
        case 109:
            let dir = FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent("Music/DRUM DNA")
            do {
                try FileManager.default.createDirectory(at: dir,withIntermediateDirectories: true)
                let dest = dir.appendingPathComponent("Kit.drumdna")
                if FileManager.default.fileExists(atPath: dest.path) {
                    let alert = NSAlert()
                    alert.messageText = "Replace the default kit for new plugin instances?"
                    alert.addButton(withTitle: "Replace")
                    alert.addButton(withTitle: "Cancel")
                    guard alert.runModal() == .alertFirstButtonReturn else { return }
                }
                status.stringValue = dna_file(dna,dest.path,1,0) != 0 ? "Plugin kit saved" : "Save failed"
            } catch { status.stringValue = error.localizedDescription }
        default: break
        }
    }
    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { true }
    func applicationWillTerminate(_ notification: Notification) {
        try? FileManager.default.removeItem(at: preview)
        dna_free(dna)
    }
}
let app = NSApplication.shared
let studio = Studio()
app.setActivationPolicy(.regular)
app.delegate = studio
app.run()
