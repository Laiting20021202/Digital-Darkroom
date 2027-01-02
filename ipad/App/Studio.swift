import SwiftUI
import PhotosUI
import UniformTypeIdentifiers
import ImageIO

struct PickedFile: Transferable {
    let url: URL
    static var transferRepresentation: some TransferRepresentation {
        FileRepresentation(importedContentType: .image) { received in
            let dir = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
            try FileManager.default.createDirectory(at:dir,withIntermediateDirectories:true)
            let url = dir.appendingPathComponent(received.file.lastPathComponent)
            try FileManager.default.copyItem(at:received.file,to:url)
            return PickedFile(url:url)
        }
    }
}

struct ShareBatch: Identifiable {
    let id = UUID()
    let files: [URL]
    let folder: URL
}

private func histogram(_ image: CGImage) -> [Double] {
    var bins = [Double](repeating:0,count:128)
    guard let data = image.dataProvider?.data, let bytes = CFDataGetBytePtr(data), image.bitsPerPixel == 32 else { return bins }
    for y in stride(from:0,to:image.height,by:3) {
        for x in stride(from:0,to:image.width,by:3) {
            let p = bytes + image.bytesPerRow*y + 4*x
            let l = (Int(p[0])*54 + Int(p[1])*183 + Int(p[2])*19) >> 9
            bins[l] += 1
        }
    }
    let peak = max(1, bins.max() ?? 1)
    return bins.map { sqrt($0 / peak) }
}

@MainActor final class Studio: ObservableObject {
    let root: URL
    @Published var catalog = Catalog()
    @Published var current: UUID?
    @Published var selected: Set<UUID> = []
    @Published var grid = true
    @Published var image: CGImage?
    @Published var bins: [Double] = []
    @Published var tool = ""
    @Published var selectedMask = -1
    @Published var overlay = false
    @Published var recipe = Recipe()
    @Published var trial: Recipe?
    @Published var comparing = false
    @Published var checkingProfile = false
    @Published var busy = ""
    @Published var message: String?
    @Published var copied: Recipe?
    @Published var output = ExportSettings()
    @Published var share: ShareBatch?
    @Published var frozen = false
    @Published var history: [Recipe] = []
    @Published var future: [Recipe] = []
    @Published var revision = 0
    var engine: Engine?
    var renderTask: Task<Void,Never>?
    var saveTask: Task<Void,Never>?
    var opening: Task<Void,Never>?
    private var lastChange: (String, Date)?
    private var displayingID: UUID?
    private var thumbnailPending = false
    var index: Int? { catalog.photos.firstIndex { $0.id == current } }
    var photo: Photograph? { index.map { catalog.photos[$0] } }
    var targets: [Photograph] {
        grid ? catalog.photos.filter { selected.contains($0.id) } : photo.map { [$0] } ?? []
    }
    init(root: URL? = nil) {
        self.root = root ?? FileManager.default.urls(for:.applicationSupportDirectory,in:.userDomainMask)[0]
            .appendingPathComponent("Darkroom",isDirectory:true)
        do { catalog = try Catalog.open(self.root) }
        catch { frozen = true; message = "本機圖庫無法讀取。為保護編輯紀錄，已停止寫入。\n" + error.localizedDescription }
    }
    func save() {
        saveTask?.cancel()
        guard !frozen else { return }
        do { try catalog.save(in:root) }
        catch { message = "無法儲存編輯紀錄。\n" + error.localizedDescription }
    }
    func scheduleSave() {
        saveTask?.cancel()
        saveTask = Task {
            do { try await Task.sleep(for:.milliseconds(360)) } catch { return }
            save()
        }
    }
    func updatePhoto(_ update: (inout Photograph) -> Void) {
        guard let index else { return }
        update(&catalog.photos[index])
        save()
    }
    func open(_ p: Photograph) {
        renderTask?.cancel()
        opening?.cancel()
        current = p.id
        grid = false
        selected = []
        image = nil; bins = []; engine = nil; displayingID = nil
        tool = ""; selectedMask = -1; overlay = false; checkingProfile = false
        lastChange = nil; history = []; future = []; trial = nil
        recipe = p.recipe; comparing = false
        let file = p.url(in:root)
        opening = Task {
            let decoding = Task.detached(priority:.userInitiated) { try PhotoIO.load(file, limit:1600) }
            do {
                let loaded = try await withTaskCancellationHandler(operation: { try await decoding.value },
                                                                  onCancel: { decoding.cancel() })
                guard !Task.isCancelled, current == p.id else { return }
                engine = loaded
                render()
            } catch {
                if !Task.isCancelled { message = error.localizedDescription; showGrid() }
            }
        }
    }
    func showGrid() {
        trial = nil; comparing = false; tool = ""
        opening?.cancel(); renderTask?.cancel()
        if thumbnailPending, let photo {
            regenerate([photo])
            thumbnailPending = false
        }
        save(); selected = []; grid = true
        image = nil; engine = nil; bins = []
    }
    func render() {
        renderTask?.cancel()
        guard !grid, let engine, let id = current, let photo else { return }
        let editing = trial ?? recipe
        var value = comparing ? editing.comparison : editing
        if comparing && checkingProfile {
            value = editing
            for key in Recipe.profileKeys { value.values[key] = nil }
        }
        let display = value
        let thumbnail = photo.thumbnail(in:root)
        let commit = !comparing && trial == nil
        renderTask = Task {
            do {
                if displayingID == id { try await Task.sleep(for:.milliseconds(18)) }
                let worker = Task.detached(priority:.userInitiated) {
                    let frame = try engine.preview(display)
                    return (frame,histogram(frame))
                }
                let (frame,hist) = try await withTaskCancellationHandler(operation: { try await worker.value },
                                                                         onCancel: { worker.cancel() })
                guard !Task.isCancelled, current == id else { return }
                image = frame; bins = hist; displayingID = id
                guard commit else { return }
                try await Task.sleep(for:.milliseconds(450))
                if let data = Self.thumb(frame) {
                    try data.write(to:thumbnail,options:.atomic)
                    thumbnailPending = false
                    revision += 1
                }
            } catch { if !Task.isCancelled { message = error.localizedDescription } }
        }
    }
    nonisolated private static func thumb(_ frame: CGImage) -> Data? {
        let scale = min(1, 320.0 / Double(max(frame.width,frame.height)))
        let w = max(1,Int(Double(frame.width)*scale)), h = max(1,Int(Double(frame.height)*scale))
        guard let ctx = CGContext(data:nil,width:w,height:h,bitsPerComponent:8,bytesPerRow:0,
                                  space:CGColorSpaceCreateDeviceRGB(),bitmapInfo:CGImageAlphaInfo.noneSkipLast.rawValue) else { return nil }
        ctx.draw(frame,in:CGRect(x:0,y:0,width:w,height:h))
        guard let cg = ctx.makeImage() else { return nil }
        return UIImage(cgImage:cg).jpegData(compressionQuality:0.86)
    }
    func edit(_ new: Recipe, separate: Bool = false) {
        guard new != recipe, index != nil else { return }
        let keys = Set(recipe.values.keys).union(new.values.keys).filter { new[$0] != recipe[$0] }
        let key = keys.count == 1 ? keys.first : nil
        let now = Date()
        if separate || key == nil || key != lastChange?.0 || now.timeIntervalSince(lastChange?.1 ?? .distantPast) > 0.45 {
            history.append(recipe)
            if history.count > 50 { history.removeFirst() }
        }
        lastChange = !separate ? key.map { ($0,now) } : nil
        future = []
        apply(new)
    }
    private func apply(_ new: Recipe) {
        guard let index else { return }
        if !new.masks.indices.contains(selectedMask) { selectedMask = -1 }
        recipe = new; trial = nil
        thumbnailPending = true
        catalog.photos[index].recipe = new
        scheduleSave(); render()
    }
    func undo() {
        guard let v = history.popLast() else { return }
        future.append(recipe); lastChange = nil; apply(v)
    }
    func redo() {
        guard let v = future.popLast() else { return }
        history.append(recipe); lastChange = nil; apply(v)
    }
    func action(_ name: String, _ amount: Double) {
        guard let engine else { return }
        switch name {
        case "overlay": overlay = amount != 0
        case "profileView":
            checkingProfile = amount > 0
            if comparing { render() }
        case "camera":
            guard let camera = photo?.camera else { return }
            if catalog.cameraDefaults == nil { catalog.cameraDefaults = [:] }
            catalog.cameraDefaults?[camera] = recipe.profileOnly
            save()
        case "clearCamera":
            if let camera = photo?.camera { catalog.cameraDefaults?[camera] = nil; save() }
        case "cancel": trial = nil; render()
        case "accept":
            if let trial { self.trial = nil; edit(trial,separate:true); render() }
        default:
            let next = engine.adjusted(recipe,action:name,amount:amount)
            if name.hasPrefix("style") || name == "natural" {
                trial = next; render()
            } else if next == recipe && ["guided","upright","full","vertical","level","aberration"].contains(name) {
                message = "沒有找到可用的校正量。可改用手動調整。"
            } else { edit(next,separate:true) }
        }
    }
    func paste(_ value: Recipe, all: Bool) {
        if grid {
            for i in catalog.photos.indices where selected.contains(catalog.photos[i].id) {
                let before = catalog.photos[i].recipe
                catalog.photos[i].versions.append(NamedEdit(name:"貼上前",recipe:before))
                catalog.photos[i].recipe = all ? value : value.copyingTone(onto:before)
            }
            save()
            regenerate(targets)
        } else { edit(all ? value : value.copyingTone(onto:recipe),separate:true) }
    }
    private func regenerate(_ items: [Photograph]) {
        guard !items.isEmpty else { return }
        busy = "更新縮圖"
        let root = self.root
        Task {
            await Task.detached {
                for item in items {
                    autoreleasepool {
                        if let small = try? PhotoIO.load(item.url(in:root),limit:320),
                           let frame = try? small.preview(item.recipe) {
                            try? Self.thumb(frame)?.write(to:item.thumbnail(in:root),options:.atomic)
                        }
                    }
                }
            }.value
            revision += 1; busy = ""
        }
    }
    func add(files:[URL] = [], picks:[PhotosPickerItem] = []) {
        guard busy.isEmpty, !frozen, !files.isEmpty || !picks.isEmpty else { return }
        busy = "匯入相片"
        let cameraDefaults = catalog.cameraDefaults ?? [:]
        let root = self.root
        Task {
            var errors = [String]()
            var incoming: [Photograph] = []
            for i in 0..<(files.count + picks.count) {
                busy = "匯入相片  \(i+1) / \(files.count + picks.count)"
                do {
                    var temp: PickedFile?
                    if i >= files.count { temp = try await picks[i-files.count].loadTransferable(type:PickedFile.self) }
                    defer { if let temp { try? FileManager.default.removeItem(at:temp.url.deletingLastPathComponent()) } }
                    guard let source = i < files.count ? files[i] : temp?.url else { throw CocoaError(.fileReadUnknown) }
                    let photo = try await Task.detached {
                        let scoped = source.startAccessingSecurityScopedResource()
                        defer { if scoped { source.stopAccessingSecurityScopedResource() } }
                        let name = source.lastPathComponent
                        var item = Photograph(id:UUID(),name:name,info:"")
                        let dest = item.url(in:root)
                        let fs = FileManager.default
                        try fs.createDirectory(at:dest.deletingLastPathComponent(),withIntermediateDirectories:true)
                        do {
                            guard try source.resourceValues(forKeys:[.isRegularFileKey,.isSymbolicLinkKey]).isRegularFile == true,
                                  try source.resourceValues(forKeys:[.isSymbolicLinkKey]).isSymbolicLink != true
                            else { throw CocoaError(.fileReadUnsupportedScheme) }
                            try fs.copyItem(at:source,to:dest)
                            let decoder = try PhotoIO.load(dest,limit:320)
                            item.info = PhotoIO.info(dest)
                            if let input = PhotoIO.source(dest),
                               let type = CGImageSourceGetType(input), UTType(type as String)?.conforms(to:.rawImage) == true,
                               let tags = PhotoIO.properties(input)[kCGImagePropertyTIFFDictionary] as? [CFString:Any],
                               let model = tags[kCGImagePropertyTIFFModel] as? String, !model.isEmpty {
                                item.camera = model
                                item.recipe = cameraDefaults[model] ?? Recipe()
                            }
                            let frame = try decoder.preview(item.recipe)
                            try Self.thumb(frame)?.write(to:item.thumbnail(in:root),options:.atomic)
                            return item
                        } catch { try? fs.removeItem(at:item.folder(in:root)); throw error }
                    }.value
                    incoming.append(photo)
                } catch { errors.append(error.localizedDescription) }
            }
            if !incoming.isEmpty {
                catalog.photos.insert(contentsOf:incoming,at:0); save()
                if incoming.count == 1 { open(incoming[0]) } else { showGrid() }
            }
            busy = ""
            if let first = errors.first { message = "有 \(errors.count) 張無法匯入。\n" + first }
        }
    }
    func export() {
        let items = targets, root = self.root, settings = output
        guard !items.isEmpty, busy.isEmpty else { return }
        busy = "準備輸出"
        Task {
            let folder = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
            do {
                try FileManager.default.createDirectory(at:folder,withIntermediateDirectories:true)
                var files = [URL]()
                for (i,p) in items.enumerated() {
                    busy = "輸出相片  \(i+1) / \(items.count)"
                    let file = try await Task.detached {
                        try PhotoIO.export(p.url(in:root),recipe:p.recipe,options:settings,directory:folder,index:i+1)
                    }.value
                    files.append(file)
                }
                busy = ""
                share = ShareBatch(files:files,folder:folder)
            } catch {
                try? FileManager.default.removeItem(at:folder)
                busy = ""; message = error.localizedDescription
            }
        }
    }
}
