import SwiftUI
import AVKit

@main struct Prisma: App {
    var body: some Scene {
        WindowGroup("Prisma") { Desk() }
            .defaultSize(width:1020,height:760)
    }
}

struct Block: ButtonStyle {
    let fill: Color
    let ink: Color
    func makeBody(configuration c: Configuration) -> some View {
        c.label.padding(.horizontal,9).padding(.vertical,7)
            .foregroundColor(ink).background(fill).border(ink,width:1.5)
            .offset(y:c.isPressed ? 2 : 0).opacity(c.isPressed ? 0.75 : 1)
    }
}

@MainActor struct Desk: View {
    @StateObject var s = Studio()
    @AppStorage("skin") var skin = "Color"
    @State private var hover = false
    var dark: Bool { skin == "Noir" }
    var ink: Color { dark ? .white : .black }
    var paper: Color { dark ? Color(white:0.13) : skin == "Color" ? Color(red:1,green:0.96,blue:0.84) : .white }
    var mint: Color { skin == "Color" ? Color(red:0.65,green:0.85,blue:0.75) : paper }
    var gold: Color { skin == "Color" ? Color(red:1,green:0.79,blue:0.21) : paper }
    var pink: Color { skin == "Color" ? Color(red:1,green:0.68,blue:0.87) : paper }
    var recipe: Recipe { s.recipe }
    func box<V: View>(@ViewBuilder _ content: () -> V) -> some View {
        VStack(alignment:.leading,spacing:10,content:content)
            .padding(12).frame(maxWidth:.infinity,alignment:.leading)
            .background(paper).border(ink,width:2).shadow(color:ink,radius:0,x:3,y:3)
    }
    var sidebar: some View {
        VStack(alignment:.leading,spacing:14) {
            Image(systemName:"triangle.lefthalf.filled").font(.system(size:35,weight:.black))
            Text("PRISMA").font(.system(size:21,weight:.black,design:.monospaced))
            Divider()
            ForEach(Mode.allCases,id:\.self) { m in
                Button { s.mode(m) } label: {
                    VStack(alignment:.leading,spacing:5) {
                        Image(systemName: ["waveform","film","music.note","photo"][Mode.allCases.firstIndex(of:m)!])
                        Text(m.rawValue)
                    }.frame(maxWidth:.infinity,alignment:.leading)
                }.buttonStyle(Block(fill:recipe.mode == m ? ink : mint,ink:recipe.mode == m ? paper : ink))
            }
            Spacer()
            Text("ASPECTO").font(.caption)
            ForEach(["Color","Tinta","Noir"],id:\.self) { name in
                Button { skin = name } label: { Text(name).frame(maxWidth:.infinity) }
                    .buttonStyle(Block(fill:skin == name ? ink : mint,ink:skin == name ? paper : ink))
            }
        }.padding(14).frame(width:154).background(mint).border(ink,width:2)
    }
    var drop: some View {
        Button { s.choose(false) } label: {
            VStack(spacing:6) {
                Image(systemName:"tray.and.arrow.down.fill").font(.title)
                Text(hover ? "SUELTA AQUÍ" : "ARRASTRA TUS ARCHIVOS").font(.headline)
                Text("Audio, vídeo, imágenes o carpetas").font(.caption)
            }.frame(maxWidth:.infinity).padding(.vertical,12)
        }.buttonStyle(Block(fill:hover ? mint : gold,ink:ink))
            .shadow(color:ink,radius:0,x:3,y:3)
            .dropDestination(for:URL.self) { urls,_ in
                guard !s.busy else { return false }
                s.add(urls)
                return true
            } isTargeted: { hover = $0 }
    }
    @ViewBuilder var preview: some View {
        if let i = s.current {
            box {
                Text(s.queue[i].url.lastPathComponent).lineLimit(1).truncationMode(.middle)
                if let pic = s.image {
                    Image(nsImage:pic).resizable().scaledToFit().frame(maxWidth:.infinity).frame(height:165)
                } else if let player = s.player {
                    VideoPlayer(player:player).frame(height:165)
                    if recipe.mode != .image {
                        HStack {
                            Text("IN")
                            TextField("0",value:$s.queue[i].start,format:.number).frame(width:68)
                            Button("Marcar") { let t = player.currentTime().seconds; if t.isFinite { s.queue[i].start = t } }
                            Spacer()
                            Text("OUT")
                            TextField("0",value:$s.queue[i].end,format:.number).frame(width:68)
                            Button("Marcar") { let t = player.currentTime().seconds; if t.isFinite { s.queue[i].end = t } }
                        }
                        Text(String(format:"%.2f s   /   OUT 0 = hasta el final",s.duration)).font(.caption)
                    }
                }
            }
        }
    }
    var settings: some View {
        box {
            Text("SALIDA  /  " + recipe.mode.rawValue.uppercased())
            LazyVGrid(columns:[GridItem(.adaptive(minimum:78))]) {
                ForEach(recipe.mode.formats,id:\.self) { f in
                    Button { s.recipe.format = f; if f == "MP3" && recipe.rate > 48000 { s.recipe.rate = 48000 } } label: {
                        Text(f).frame(maxWidth:.infinity)
                    }.buttonStyle(Block(fill:recipe.format == f ? ink : paper,ink:recipe.format == f ? paper : ink))
                }
            }
            if recipe.mode == .video {
                Picker("Calidad",selection:$s.recipe.quality) {
                    Text("Alta").tag(17); Text("Normal").tag(20); Text("Ligera").tag(28)
                }.pickerStyle(.segmented)
            } else if recipe.mode != .image {
                if ["MP3","OPUS","AAC","M4A"].contains(recipe.format) {
                    Picker("kbps",selection:$s.recipe.bitrate) {
                        ForEach([96,128,192,256,320],id:\.self) { Text(String($0)).tag($0) }
                    }.pickerStyle(.segmented)
                }
                if recipe.format != "OPUS" {
                    Picker("kHz",selection:$s.recipe.rate) {
                        Text("Auto").tag(0); Text("44.1").tag(44100); Text("48").tag(48000)
                        if recipe.format != "MP3" { Text("96").tag(96000) }
                    }.pickerStyle(.segmented)
                }
                Picker("Canales",selection:$s.recipe.channels) {
                    Text("Auto").tag(0); Text("Mono").tag(1); Text("Estéreo").tag(2)
                }.pickerStyle(.segmented)
            }
        }
    }
    var queue: some View {
        VStack(spacing:12) {
            HStack {
                Button("+ Añadir") { s.choose(false) }.disabled(s.busy)
                if s.busy {
                    Button("Cancelar") { s.cancel() }.buttonStyle(Block(fill:pink,ink:ink))
                } else {
                    Button { s.run() } label: { Label("Convertir",systemImage:"bolt.fill").frame(maxWidth:.infinity) }
                        .buttonStyle(Block(fill:pink,ink:ink)).disabled(s.queue.isEmpty).opacity(s.queue.isEmpty ? 0.45 : 1)
                }
                Button { s.select(nil); s.queue.removeAll(); s.notice = "Listo" } label: { Image(systemName:"trash") }.disabled(s.busy)
            }
            VStack {
                HStack { Text("COLA"); Spacer(); Text(String(format:"%02d",s.queue.count)) }.padding(12)
                Divider()
                if s.queue.isEmpty {
                    Spacer()
                    Image(systemName:"square.stack.3d.up").font(.largeTitle)
                    Text("Sin archivos").font(.headline)
                    Text("Arrastra para comenzar").font(.caption)
                    Spacer()
                } else {
                    ScrollView {
                        LazyVStack(spacing:6) {
                            ForEach(s.queue) { item in
                                HStack {
                                    Button { s.select(item.id) } label: {
                                        VStack(alignment:.leading,spacing:5) {
                                            Text(item.url.lastPathComponent).lineLimit(1).truncationMode(.middle)
                                            Text(item.status).font(.caption).lineLimit(3).help(item.status)
                                        }.frame(maxWidth:.infinity,alignment:.leading).contentShape(Rectangle())
                                    }.buttonStyle(.plain)
                                    if let out = item.result {
                                        Button { NSWorkspace.shared.activateFileViewerSelecting([out]) } label: { Image(systemName:"magnifyingglass") }
                                    }
                                    Button { s.remove(item.id) } label: { Image(systemName:"xmark") }.disabled(s.busy)
                                }.padding(9).background(item.id == s.selected ? gold : paper)
                                    .border(ink,width:item.id == s.selected ? 2 : 0.5)
                            }
                        }.padding(8)
                    }
                }
                Divider()
                HStack {
                    if s.busy { ProgressView().controlSize(.small) }
                    Text(s.notice).lineLimit(3).help(s.notice)
                    Spacer()
                }.padding(10)
            }.frame(maxWidth:.infinity,maxHeight:.infinity).border(ink,width:2)
            Button { s.choose(true) } label: {
                Label(s.folder.path,systemImage:"folder").lineLimit(1).truncationMode(.middle).frame(maxWidth:.infinity,alignment:.leading)
            }.disabled(s.busy)
        }.frame(minWidth:320,maxWidth:.infinity)
    }
    var body: some View {
        HStack(spacing:20) {
            sidebar.disabled(s.busy)
            ScrollView {
                VStack(alignment:.leading,spacing:16) {
                    Text("Prisma.").font(.system(size:38,weight:.black,design:.monospaced))
                    Text("CONVERSOR LOCAL   /   01").font(.caption)
                    drop
                    box {
                        Text("ENLACE DIRECTO")
                        HStack {
                            TextField("https://…",text:$s.link).textFieldStyle(.roundedBorder)
                            Button("Descargar") { s.download() }
                        }
                    }
                    preview
                    settings
                }.padding(.trailing,6).padding(.bottom,8)
            }.frame(minWidth:420,maxWidth:540).disabled(s.busy)
            queue
        }.padding(16).frame(minWidth:980,minHeight:660).background(paper)
            .font(.system(size:12,weight:.bold,design:.monospaced)).foregroundColor(ink)
            .buttonStyle(Block(fill:paper,ink:ink)).preferredColorScheme(dark ? .dark : .light)
    }
}
