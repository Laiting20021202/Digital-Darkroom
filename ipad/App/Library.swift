import SwiftUI

struct PhotoGrid: View {
    @ObservedObject var studio: Studio
    @Binding var selecting: Bool
    @Binding var importFiles: Bool
    @Binding var selectPhotos: Bool
    @State private var query = ""
    @State private var minStars = 0
    @State private var flag = 2
    @State private var album = ""
    @State private var rangeStart: UUID?
    @State private var newAlbum = false
    @State private var albumName = ""
    @State private var choosingRange = false
    @State private var deleting = false
    private var visible: [Photograph] {
        studio.catalog.photos.filter { p in
            (album.isEmpty || p.albums.contains(album)) && p.rating >= minStars && (flag == 2 || p.flag == flag)
            && (query.isEmpty || [p.name,p.title,p.info,p.keywords].joined(separator:" ").localizedCaseInsensitiveContains(query))
        }
    }
    private func pick(_ p: Photograph) {
        if !selecting { studio.open(p); return }
        if choosingRange, let start = rangeStart {
            let items = visible
            if let a = items.firstIndex(where: { $0.id == start }), let b = items.firstIndex(where:{ $0.id == p.id }) {
                studio.selected.formUnion(items[min(a,b)...max(a,b)].map(\.id))
                rangeStart = nil
                return
            }
        }
        rangeStart = p.id
        if !studio.selected.insert(p.id).inserted { studio.selected.remove(p.id) }
    }
    private func addTo(_ name: String) {
        for i in studio.catalog.photos.indices where studio.selected.contains(studio.catalog.photos[i].id) {
            if !studio.catalog.photos[i].albums.contains(name) { studio.catalog.photos[i].albums.append(name) }
        }
        studio.save()
    }
    private func deleteSelection() {
        // Publish the new catalog before removing sandbox copies. Imported originals outside the app stay untouched.
        var next = studio.catalog
        let old = studio.targets
        next.photos.removeAll { studio.selected.contains($0.id) }
        do {
            try next.save(in:studio.root)
            studio.catalog = next; studio.selected = []; selecting = false
            for p in old { try? FileManager.default.removeItem(at:p.folder(in:studio.root)) }
        } catch { studio.message = error.localizedDescription }
    }
    var body: some View {
        Group {
            if studio.catalog.photos.isEmpty { empty }
            else {
                VStack(spacing:8) {
                    search
                    if selecting { selection }
                    if visible.isEmpty {
                        ContentUnavailableView("沒有符合的相片",systemImage:"magnifyingglass")
                    } else {
                        ScrollView {
                            LazyVGrid(columns:[GridItem(.adaptive(minimum:164,maximum:305),spacing:8)],spacing:14) {
                                ForEach(visible) { p in
                                    Button { pick(p) } label: { cell(p) }.buttonStyle(.plain)
                                }
                            }.padding(6)
                        }
                    }
                }
            }
        }
        .onChange(of:selecting) { _,_ in rangeStart = nil; choosingRange = false }
        .onChange(of:visible.map(\.id)) { _,ids in
            studio.selected.formIntersection(ids)
            rangeStart = nil
        }
        .alert("新增相簿",isPresented:$newAlbum) {
            TextField("名稱（選填）",text:$albumName)
            Button("新增") {
                var name = albumName.trimmingCharacters(in:.whitespacesAndNewlines)
                if name.isEmpty {
                    var n = 1
                    while studio.catalog.albums.contains("相簿 \(n)") { n += 1 }
                    name = "相簿 \(n)"
                }
                if !studio.catalog.albums.contains(name) { studio.catalog.albums.append(name) }
                addTo(name); albumName = ""
            }
            Button("取消",role:.cancel) {}
        }
        .confirmationDialog("從圖庫刪除 \(studio.targets.count) 張本機複本及其所有編輯紀錄？原始來源檔案會保留。",isPresented:$deleting,titleVisibility:.visible) {
            Button("從圖庫刪除",role:.destructive,action:deleteSelection)
        }
    }
    private var empty: some View {
        VStack(spacing:22) {
            Spacer()
            Image(systemName:"photo.stack").font(.system(size:56,weight:.thin)).foregroundStyle(.secondary)
            Text("開啟第一張相片").font(.title2.bold())
            Text("從檔案匯入 RAW、JPEG、HEIF、PNG 或 TIFF。\n本機保留原始複本，隨時能復原編輯。")
                .multilineTextAlignment(.center).foregroundStyle(.secondary)
            HStack {
                Button("開啟相片",systemImage:"folder") { importFiles = true }.buttonStyle(.borderedProminent)
                Button("照片圖庫",systemImage:"photo") { selectPhotos = true }.buttonStyle(.bordered)
            }.controlSize(.large)
            Spacer()
        }.frame(maxWidth:.infinity,maxHeight:.infinity)
    }
    private var search: some View {
        HStack(spacing:10) {
            Menu {
                Picker("相簿",selection:$album) {
                    Text("所有相片").tag("")
                    ForEach(studio.catalog.albums,id:\.self) { Text($0).tag($0) }
                }
                Button("新增相簿",systemImage:"folder.badge.plus") { newAlbum = true }
            } label: {
                HStack { Text(album.isEmpty ? "所有相片" : album).lineLimit(1); Image(systemName:"chevron.down") }
            }.frame(minHeight:44)
            TextField("搜尋相片",text:$query).textFieldStyle(.roundedBorder).frame(maxWidth:480)
            if !query.isEmpty { Button("清除") { query = "" }.frame(minHeight:44) }
            Spacer(minLength:1)
            Text("\(visible.count)").font(.caption.monospacedDigit())
            Menu {
                Picker("最低評等",selection:$minStars) {
                    Text("全部評等").tag(0)
                    ForEach(1...5,id:\.self) { Text("\($0) 星以上").tag($0) }
                }
                Picker("旗標",selection:$flag) {
                    Text("所有旗標").tag(2); Text("挑選").tag(1); Text("無旗標").tag(0); Text("拒絕").tag(-1)
                }
                Button("清除篩選") { minStars = 0; flag = 2; query = ""; album = "" }
            } label: {
                Image(systemName:minStars != 0 || flag != 2 ? "line.3.horizontal.decrease.circle.fill":"line.3.horizontal.decrease.circle")
                    .frame(width:44,height:44)
            }.accessibilityLabel("按評等與旗標篩選")
        }.padding(.horizontal,10)
    }
    private var selection: some View {
        ScrollView(.horizontal,showsIndicators:false) {
            HStack(spacing:18) {
                Text("已選 \(studio.selected.count)").font(.subheadline)
                Button("全選") { studio.selected = Set(visible.map(\.id)) }
                Button("清除") { studio.selected = []; rangeStart = nil }
                Toggle("連選",isOn:$choosingRange).toggleStyle(.button)
                Menu("加入相簿") {
                    Button("新增相簿") { newAlbum = true }
                    ForEach(studio.catalog.albums,id:\.self) { name in Button(name) { addTo(name) } }
                    if !album.isEmpty {
                        Button("從此相簿移除",role:.destructive) {
                            for i in studio.catalog.photos.indices where studio.selected.contains(studio.catalog.photos[i].id) {
                                studio.catalog.photos[i].albums.removeAll { $0 == album }
                            }
                            studio.save()
                        }
                    }
                }.disabled(studio.selected.isEmpty)
                Button("刪除",role:.destructive) { deleting = true }.disabled(studio.selected.isEmpty)
            }.frame(minHeight:44).padding(.horizontal)
        }.surfaceGlass()
    }
    private func cell(_ p: Photograph) -> some View {
        let picked = studio.selected.contains(p.id)
        return VStack(alignment:.leading,spacing:5) {
            Color(white:0.09).aspectRatio(1.32,contentMode:.fit)
                .overlay {
                    if let ui = UIImage(contentsOfFile:p.thumbnail(in:studio.root).path) {
                        Image(uiImage:ui).resizable().scaledToFit()
                    }
                }
                .clipShape(RoundedRectangle(cornerRadius:12))
                .overlay { if picked { RoundedRectangle(cornerRadius:12).stroke(Color.accentColor,lineWidth:3) } }
                .overlay(alignment:.topTrailing) {
                    if selecting { Image(systemName:picked ? "checkmark.circle.fill":"circle").font(.title2).badgeStyle().padding(5) }
                }
            HStack {
                if p.flag != 0 { Image(systemName:p.flag > 0 ? "flag.fill":"xmark") }
                Text(p.displayName).lineLimit(1).truncationMode(.middle)
                Spacer(minLength:0)
                if p.rating > 0 { Text("\(p.rating) ★") }
            }.font(.caption)
        }.contentShape(Rectangle())
    }
}

struct MetadataView: View {
    @ObservedObject var studio: Studio
    @Environment(\.dismiss) private var dismiss
    @State private var name = ""
    private func field<T>(_ path: WritableKeyPath<Photograph,T>,_ fallback:T) -> Binding<T> {
        Binding(get:{ studio.photo?[keyPath:path] ?? fallback },set:{ val in studio.updatePhoto { $0[keyPath:path] = val } })
    }
    var body: some View {
        NavigationStack {
            Form {
                if let p = studio.photo {
                    Section("資訊與評等") {
                        Text(p.name); Text(p.info).font(.footnote).foregroundStyle(.secondary)
                        TextField("標題",text:field(\.title,""))
                        TextField("關鍵字",text:field(\.keywords,""))
                        Picker("評等",selection:field(\.rating,0)) {
                            Text("無").tag(0)
                            ForEach(1...5,id:\.self) { Text("\($0) ★").tag($0) }
                        }.pickerStyle(.segmented)
                        Picker("旗標",selection:field(\.flag,0)) {
                            Text("拒絕").tag(-1); Text("未標記").tag(0); Text("挑選").tag(1)
                        }.pickerStyle(.segmented)
                    }
                    Section("版本") {
                        TextField("版本名稱（選填）",text:$name)
                        Button("建立版本",systemImage:"plus") {
                            let title = name.isEmpty ? "版本 \(p.versions.count+1)" : name
                            studio.updatePhoto { $0.versions.append(NamedEdit(name:title,recipe:studio.recipe)) }
                            name = ""
                        }
                        ForEach(p.versions.reversed()) { version in
                            Button(version.name) { studio.edit(version.recipe,separate:true); dismiss() }
                        }
                    }
                    if !studio.catalog.presets.isEmpty {
                        Section("我的預設集") {
                            ForEach(studio.catalog.presets) { item in
                                Button(item.name) { studio.paste(item.recipe,all:false); dismiss() }
                            }.onDelete { indices in studio.catalog.presets.remove(atOffsets:indices); studio.save() }
                        }
                    }
                }
            }
            .navigationTitle("資訊與版本").navigationBarTitleDisplayMode(.inline)
            .toolbar { Button("完成") { dismiss() } }
        }
    }
}
