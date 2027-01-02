import SwiftUI
import PhotosUI
import UniformTypeIdentifiers

@main
struct DigitalDarkroomApp: App {
    @StateObject private var studio = Studio()
    @Environment(\.scenePhase) private var phase
    @AppStorage("theme") private var theme = 0
    var body: some Scene {
        WindowGroup {
            DarkroomHome(studio:studio)
                .preferredColorScheme(theme == 0 ? nil : theme == 1 ? .light : .dark)
                .tint(Color(red:0.79,green:0.41,blue:0.22))
                .onChange(of:phase) { _,state in if state != .active { studio.save() } }
                #if targetEnvironment(simulator)
                .task { if ProcessInfo.processInfo.arguments.contains("--dd-check") { await CheckApp.run(studio) } }
                #endif
        }
    }
}

extension View {
    @ViewBuilder func surfaceGlass() -> some View {
        #if compiler(>=6.2)
        if #available(iOS 26, *) {
            self.glassEffect(.regular,in:.rect(cornerRadius:22))
        } else { self.background(.regularMaterial,in:RoundedRectangle(cornerRadius:22)) }
        #else
        self.background(.regularMaterial,in:RoundedRectangle(cornerRadius:22))
        #endif
    }
    func badgeStyle() -> some View {
        self.font(.caption.weight(.medium)).padding(.horizontal,12).padding(.vertical,7)
            .foregroundStyle(.white).background(.black.opacity(0.68),in:Capsule())
    }
}

private struct SaveFiles: UIViewControllerRepresentable {
    let files: [URL]
    func makeUIViewController(context:Context) -> UIDocumentPickerViewController {
        UIDocumentPickerViewController(forExporting:files,asCopy:true)
    }
    func updateUIViewController(_ controller:UIDocumentPickerViewController,context:Context) {}
}

struct DarkroomHome: View {
    @ObservedObject var studio: Studio
    @State private var importFiles = false
    @State private var selectPhotos = false
    @State private var picks: [PhotosPickerItem] = []
    @State private var exporting = false
    @State private var details = false
    @State private var selecting = false
    @State private var inspector = true
    @State private var zoom: CGFloat = 1
    @State private var shareFolder: URL?
    @State private var confirmReset = false
    @State private var showPaste = false
    @AppStorage("theme") private var theme = 0
    @AppStorage("left") private var left = false
    @AppStorage("histogram") private var histogram = false
    @AppStorage("outputSpace") private var space = 0

    var body: some View {
        content
            .onAppear { studio.output.space = space }
            .onChange(of:studio.output.space) { _,value in space = value }
            .onChange(of:studio.comparing) { _,_ in studio.render() }
            .onChange(of:studio.grid) { _,_ in selecting = false; zoom = 1 }
            .fileImporter(isPresented:$importFiles,allowedContentTypes:[.image,.rawImage,.data],allowsMultipleSelection:true) { result in
                switch result {
                case .success(let urls): studio.add(files:urls)
                case .failure(let error): studio.message = error.localizedDescription
                }
            }
            .photosPicker(isPresented:$selectPhotos,selection:$picks,matching:.images,preferredItemEncoding:.current)
            .onChange(of:picks) { _,items in
                if !items.isEmpty { studio.add(picks:items); picks = [] }
            }
            .sheet(isPresented:$exporting) {
                NavigationStack {
                    ExportPanel(options:$studio.output,count:studio.targets.count) {
                        exporting = false
                        studio.export()
                    }.navigationTitle("匯出為").navigationBarTitleDisplayMode(.inline)
                     .toolbar { Button("關閉") { exporting = false } }
                }
            }
            .sheet(isPresented:$details) { MetadataView(studio:studio) }
            .sheet(item:$studio.share,onDismiss:{
                if let shareFolder { try? FileManager.default.removeItem(at:shareFolder); self.shareFolder = nil }
            }) { request in
                SaveFiles(files:request.files).onAppear { shareFolder = request.folder }
            }
            .confirmationDialog("將調整套用至 \(studio.targets.count) 張照片",isPresented:$showPaste,titleVisibility:.visible) {
                if let copied = studio.copied {
                    Button("只貼上調色與效果") { studio.paste(copied,all:false) }
                    Button("包含裁切、幾何和遮色片") { studio.paste(copied,all:true) }
                }
            }
            .alert("重設這張相片？",isPresented:$confirmReset) {
                Button("重設",role:.destructive) { studio.edit(Recipe(),separate:true) }
                Button("取消",role:.cancel) {}
            }
            .alert("數位暗房",isPresented:Binding(get:{ studio.message != nil },set:{ if !$0 { studio.message = nil } })) {
                Button("好") { studio.message = nil }
            } message: { Text(studio.message ?? "") }
    }

    private var content: some View {
        ZStack {
            Color(uiColor:.secondarySystemBackground).ignoresSafeArea()
            VStack(spacing:6) {
                header
                if studio.grid {
                    PhotoGrid(studio:studio,selecting:$selecting,importFiles:$importFiles,selectPhotos:$selectPhotos)
                } else { workspace }
            }.padding(.horizontal,8).padding(.bottom,6)
                .disabled(studio.frozen || !studio.busy.isEmpty)
            if !studio.busy.isEmpty { ProgressView(studio.busy).padding(28).surfaceGlass() }
        }
    }
    private func icon(_ name: String, _ label: String, _ action: @escaping ()->Void) -> some View {
        Button(action:action) { Image(systemName:name).frame(width:44,height:44).contentShape(Rectangle()) }
            .accessibilityLabel(label)
    }
    private var header: some View {
        HStack(spacing:1) {
            if !studio.grid {
                icon("square.grid.2x2","所有相片") { studio.showGrid() }
                icon("arrow.uturn.backward","復原") { studio.undo() }.disabled(studio.history.isEmpty || studio.trial != nil)
                icon("arrow.uturn.forward","重做") { studio.redo() }.disabled(studio.future.isEmpty || studio.trial != nil)
            }
            ViewThatFits(in:.horizontal) {
                Text("Digital Darkroom").font(.custom("SnellRoundhand-Bold",size:27)).fixedSize()
                Image(systemName:"camera.aperture")
            }.padding(.horizontal,5)
            Spacer(minLength:0)
            if studio.grid {
                if !studio.catalog.photos.isEmpty {
                    Button(selecting ? "完成" : "選取") { selecting.toggle(); studio.selected = [] }
                        .frame(minWidth:48,minHeight:44)
                }
                Menu {
                    Button("從檔案開啟",systemImage:"folder") { importFiles = true }
                    Button("從照片開啟",systemImage:"photo") { selectPhotos = true }
                } label: { Image(systemName:"plus").frame(width:44,height:44) }.accessibilityLabel("開啟相片")
            } else {
                icon(inspector ? "sidebar.right":"slider.horizontal.3","顯示或收合編輯面板") { inspector.toggle() }
                icon("info.circle","資訊、評等和版本") { details = true }
            }
            if !studio.grid || !studio.selected.isEmpty {
                icon("square.and.arrow.up","匯出為") { exporting = true }
                    .disabled(studio.trial != nil || (!studio.grid && studio.image == nil))
            }
            Menu { commands } label: { Image(systemName:"ellipsis.circle").frame(width:44,height:44) }
                .accessibilityLabel("更多動作與外觀")
        }.foregroundStyle(.primary).padding(.horizontal,6).padding(.vertical,2).surfaceGlass()
    }
    @ViewBuilder private var commands: some View {
        if !studio.grid {
            Button("複製設定",systemImage:"doc.on.doc") { studio.copied = studio.recipe }
            Button("儲存為預設集",systemImage:"plus.square") {
                studio.catalog.presets.append(NamedEdit(name:"預設集 \(studio.catalog.presets.count+1)",recipe:studio.recipe.copyingTone(onto:Recipe())))
                studio.save()
            }
            if !studio.catalog.presets.isEmpty {
                Menu("我的預設集") {
                    ForEach(studio.catalog.presets) { item in
                        Button(item.name) { studio.paste(item.recipe,all:false) }
                    }
                }
            }
            Button("重設調整",systemImage:"arrow.counterclockwise",role:.destructive) { confirmReset = true }
        }
        if studio.copied != nil && !studio.targets.isEmpty {
            Button("貼上設定",systemImage:"doc.on.clipboard") { showPaste = true }
        }
        Toggle("左手編輯",isOn:$left)
        Toggle("色階分佈圖",isOn:$histogram)
        Picker("外觀",selection:$theme) {
            Text("依系統").tag(0); Text("淺色").tag(1); Text("深色").tag(2)
        }
        Text("Digital Darkroom 0.22.0")
    }
    private var panel: some View {
        VStack(spacing:4) {
            if histogram { Histogram(bins:studio.bins).padding(.horizontal,14) }
            EditorPanels(recipe:Binding(get:{ studio.recipe },set:{ studio.edit($0) }),
                         tool:$studio.tool,selectedMask:$studio.selectedMask,space:$studio.output.space,
                         sourceAspect:studio.engine.map { Double($0.width)/Double($0.height) } ?? 0,
                         camera:studio.photo?.camera,
                         hasDefault:studio.catalog.cameraDefaults?[studio.photo?.camera ?? ""] != nil,
                         action:studio.action)
                .id(studio.current)
        }.padding(.vertical,10).surfaceGlass().disabled(studio.engine == nil)
    }
    private var workspace: some View {
        GeometryReader { geo in
            if geo.size.width >= 900 || geo.size.width > geo.size.height * 1.25 && geo.size.width >= 720 {
                HStack(spacing:8) {
                    if inspector && left { panel.frame(width:330) }
                    canvas
                    if inspector && !left { panel.frame(width:330) }
                }
            } else {
                VStack(spacing:6) {
                    canvas
                    if inspector { panel.frame(height:geo.size.height*0.43) }
                }
            }
        }
    }
    private var canvas: some View {
        VStack(spacing:4) {
            WorkCanvas(studio:studio,zoom:$zoom).clipShape(RoundedRectangle(cornerRadius:12))
            HStack(spacing:2) {
                icon("minus.magnifyingglass","縮小") { zoom = max(1,zoom/1.5) }
                Button(zoom == 1 ? "全圖" : "\(Int(zoom*100))%") { zoom = 1 }
                    .font(.caption.monospacedDigit()).frame(minWidth:44,minHeight:44)
                icon("plus.magnifyingglass","放大") { zoom = min(8,zoom*1.5) }
                Spacer(minLength:1)
                Text(studio.photo?.displayName ?? "").font(.caption).lineLimit(1).truncationMode(.middle)
                Spacer(minLength:1)
                icon("rotate.right","順時針旋轉") { studio.action("rotateRight",100) }.disabled(studio.trial != nil)
                icon(studio.comparing ? "eye.fill":"eye","比較調整前") { studio.comparing.toggle() }
                    .accessibilityValue(studio.comparing ? "調整前" : "調整後")
            }.foregroundStyle(.primary).padding(.horizontal,6).surfaceGlass()
        }
    }
}
