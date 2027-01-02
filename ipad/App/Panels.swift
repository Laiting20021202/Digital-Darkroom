import SwiftUI

/// Single editing surface in both the inspector and the portrait bottom panel.
struct EditorPanels: View {
    @Binding var recipe: Recipe
    @Binding var tool: String
    @Binding var selectedMask: Int
    @Binding var space: Int
    var sourceAspect: Double = 0
    var camera: String?
    var hasDefault = false
    let action: (String, Double) -> Void

    enum Tab: String, CaseIterable {
        case light = "光線", profile = "描述檔", color = "顏色", curves = "曲線"
        case effects = "效果", details = "細節", optics = "光學", crop = "裁切與幾何"
        case mask = "遮色片", remove = "移除", presets = "精選"
        var icon: String {
            switch self {
            case .light: return "sun.max"
            case .profile: return "film"
            case .color: return "paintpalette"
            case .curves: return "chart.xyaxis.line"
            case .effects: return "sparkles"
            case .details: return "triangle"
            case .optics: return "camera.aperture"
            case .crop: return "crop.rotate"
            case .mask: return "circle.dashed"
            case .remove: return "bandage"
            case .presets: return "square.stack.3d.up"
            }
        }
    }
    @State private var tab: Tab = .light
    @State private var trial = ""
    @State private var amount = 100.0
    @State private var band = 0
    @State private var grade = 0
    @State private var colorMode = 0
    @State private var overlay = false
    @State private var part = 0
    @AppStorage("dd.lens-presets") private var lenses = Data()

    private func open(_ page: Tab) {
        if !trial.isEmpty { finish(true) }
        if overlay { action("overlay", 0); overlay = false }
        selectedMask = -1
        part = 0
        tool = page == .crop ? "crop" : ""
        tab = page
        action("profileView", page == .profile ? 1 : 0)
    }

    var body: some View {
        VStack(spacing: 4) {
            HStack {
                Menu {
                    ForEach(Tab.allCases, id: \.self) { page in
                        Button { open(page) } label: { Label(page.rawValue, systemImage: page.icon) }
                    }
                } label: {
                    HStack {
                        Image(systemName: tab.icon)
                        Text(tab.rawValue).font(.headline)
                        Image(systemName: "chevron.down").font(.caption.bold())
                    }.frame(minHeight: 44).padding(.horizontal, 13).panelGlass()
                }.accessibilityLabel("編輯工具，\(tab.rawValue)")
                Spacer(minLength: 2)
                if !tool.isEmpty || tab != .light {
                    Button("完成") { open(.light) }.frame(minWidth: 44, minHeight: 44)
                }
            }.padding(.horizontal, 12)
            ScrollView {
                VStack(alignment: .leading, spacing: 10) {
                    switch tab {
                    case .light: light
                    case .profile:
                        filmPrint
                        if let camera {
                            DisclosureGroup("相機預設 · " + camera) {
                                Button("將描述檔與沖印用於新匯入的 RAW") { action("camera", 100) }.frame(minHeight:44)
                                if hasDefault { Button("清除此機型的預設") { action("clearCamera", 0) }.frame(minHeight:44) }
                            }
                        }
                        FilmLibrary(selection: profileID, amount: value("look_amount"))
                    case .color: colors
                    case .curves: ToneCurves(recipe: $recipe)
                    case .effects: effects
                    case .details: details
                    case .optics: optics
                    case .crop: geometry
                    case .mask, .remove: masks
                    case .presets: featured
                    }
                }
                .frame(maxWidth: .infinity, alignment: .leading)
                .padding(.horizontal, 14).padding(.bottom, 30)
            }
            .id(tab)
            .scrollDismissesKeyboard(.interactively)
        }
        .buttonStyle(.borderless)
        .onChange(of: selectedMask) { _, _ in part = 0 }
        .onDisappear {
            if !trial.isEmpty { finish(false) }
            action("profileView", 0)
            if overlay { action("overlay", 0) }
            tool = ""
            selectedMask = -1
        }
    }

    private var profileID: Binding<Double> {
        Binding(get: { recipe["look"] }, set: { id in
            var updated = recipe
            updated["look"] = id
            if id == 0 { updated["look_amount"] = 100 }
            recipe = updated
        })
    }

    private func value(_ key: String) -> Binding<Double> {
        Binding(get: { recipe[key] }, set: { recipe[key] = $0 })
    }

    private func flag(_ title: String, _ key: String) -> some View {
        Toggle(title, isOn: Binding(get: { recipe[key] != 0 }, set: { recipe[key] = $0 ? 1 : 0 }))
            .frame(minHeight: 44)
    }

    private func adjust(_ label: String, _ key: String, _ limits: ClosedRange<Double> = -100...100,
                        step: Double = 1, tint: Color = .accentColor) -> some View {
        PanelDial(label, value(key), limits, step: step, neutral: Recipe()[key], tint: tint)
    }

    private func launch(_ page: Tab, subtitle: String = "") -> some View {
        Button { open(page) } label: {
            HStack {
                Label(page.rawValue, systemImage: page.icon).foregroundStyle(.primary)
                Spacer()
                Text(subtitle).font(.caption).foregroundStyle(.secondary)
                Image(systemName: "chevron.right").font(.caption.bold())
            }.frame(minHeight: 44).contentShape(Rectangle())
        }
    }

    private func run(_ title: String, _ key: String) -> some View {
        Button(title) { action(key, 100) }.frame(minHeight: 44)
    }

    private func mode(_ title: String, _ key: String) -> some View {
        Button {
            tool = tool == key ? "" : key
        } label: {
            HStack(spacing: 4) {
                if tool == key { Image(systemName: "checkmark.circle.fill") }
                Text(title).minimumScaleFactor(0.8)
            }.frame(maxWidth: .infinity, minHeight: 44)
                .background(Color.accentColor.opacity(tool == key ? 0.17 : 0.045), in: RoundedRectangle(cornerRadius: 11))
        }.accessibilityAddTraits(tool == key ? .isSelected : [])
    }

    @ViewBuilder private var light: some View {
        if trial == "natural" {
            trialControls("自然增強")
        } else {
            launch(.profile, subtitle: FilmLibrary.name(Int(recipe["look"])) + (recipe["film_print"] == 1 ? " · 沖印" : ""))
            HStack {
                run("自動", "auto").frame(maxWidth: .infinity)
                Button("自然增強") { begin("natural") }.frame(maxWidth: .infinity, minHeight: 44)
            }.buttonStyle(.bordered)
            adjust("曝光度", "exposure", -5...5, step: 0.01)
            adjust("對比", "contrast")
            adjust("亮部", "highlights")
            adjust("陰影", "shadows")
            adjust("白色", "whites")
            adjust("黑色", "blacks")
            launch(.curves)
            flag("HDR", "hdr")
            if recipe["hdr"] != 0 {
                adjust("亮部餘裕（EV）", "headroom", 1...4, step: 0.1)
            }
            Divider()
            ForEach([Tab.color, .effects, .details, .optics, .crop, .mask, .remove, .presets], id: \.self) { launch($0) }
        }
    }

    private func begin(_ id: String) {
        trial = id
        amount = 100
        action(id, amount)
    }

    private func finish(_ apply: Bool) {
        action(apply ? "accept" : "cancel", amount)
        trial = ""
    }

    @ViewBuilder private func trialControls(_ title: String) -> some View {
        Text(title).font(.headline)
        PanelDial("總量", Binding(get: { amount }, set: { amount = $0; action(trial, $0) }), 0...100, neutral: 100)
        HStack {
            Button("取消") { finish(false) }.frame(maxWidth: .infinity, minHeight: 44)
            Button("套用") { finish(true) }.frame(maxWidth: .infinity, minHeight: 44)
        }.buttonStyle(.bordered)
    }

    @ViewBuilder private var featured: some View {
        let names = ["清透日光","暖調底片","青橙暮色","薄霧森林","柔光人像","銀鹽黑白"]
        if let index = names.indices.first(where: { trial == "style\($0)" }) {
            trialControls(names[index])
        }
        ForEach(names.indices, id: \.self) { i in
            Button {
                begin("style\(i)")
            } label: {
                HStack {
                    Text(names[i])
                    Spacer()
                    if trial == "style\(i)" { Image(systemName: "checkmark") }
                }.padding(.horizontal).frame(minHeight: 54)
                    .background(.thinMaterial, in: RoundedRectangle(cornerRadius: 14))
            }
        }
    }

    @ViewBuilder private var colors: some View {
        Picker("顏色", selection: $colorMode) {
            Text("顏色").tag(0); Text("混合").tag(1); Text("分級").tag(2)
        }.pickerStyle(.segmented).frame(minHeight: 44)
            .onChange(of: colorMode) { _, _ in tool = "" }
        switch colorMode {
        case 1: mixer
        case 2: grading
        default:
            HStack {
                run("自動白平衡", "wb")
                mode("白平衡選擇器", "sample")
            }
            if tool == "sample" { Text("在相片上點選中性的灰色區域。").font(.footnote) }
            adjust("色溫", "temperature", tint: .orange)
            adjust("色調", "tint", tint: .purple)
            adjust("自然飽和度", "vibrance")
            adjust("飽和度", "saturation")
            flag("黑白", "monochrome")
            Divider()
            Text("輸出色彩空間").font(.headline)
            Picker("輸出色彩空間", selection: $space) {
                Text("sRGB").tag(0); Text("Adobe RGB").tag(2); Text("P3").tag(1)
            }.pickerStyle(.segmented).frame(minHeight: 44)
            Text("輸出色域不影響螢幕預覽。").font(.footnote).foregroundStyle(.secondary)
        }
    }

    @ViewBuilder private var mixer: some View {
        let labels = ["紅色","橙色","黃色","綠色","青色","藍色","紫色","洋紅"]
        let swatches: [Color] = [.red,.orange,.yellow,.green,.cyan,.blue,.purple,.pink]
        flag("黑白", "monochrome")
        LazyVGrid(columns: Array(repeating: GridItem(.flexible()), count: 4), spacing: 2) {
            ForEach(labels.indices, id: \.self) { i in
                Button { band = i } label: {
                    Circle().fill(swatches[i]).frame(width: 26, height: 26)
                        .padding(4).overlay(Circle().stroke(.primary.opacity(band == i ? 1 : 0), lineWidth: 2))
                        .frame(minWidth: 44, minHeight: 44)
                }.accessibilityLabel(labels[i]).accessibilityAddTraits(band == i ? .isSelected : [])
            }
        }
        let prefix = "hsl.\(band)."
        HStack {
            Text(labels[band]).font(.headline)
            Spacer()
            Button("重設此色系") {
                var copy = recipe
                if recipe["monochrome"] == 0 { copy[prefix + "hue"] = 0; copy[prefix + "saturation"] = 0 }
                copy[prefix + "luminance"] = 0
                recipe = copy
            }.frame(minHeight: 44)
        }
        if recipe["monochrome"] == 0 {
            adjust("色相", prefix + "hue", tint: swatches[band])
            adjust("飽和度", prefix + "saturation", tint: swatches[band])
        }
        adjust("明度", prefix + "luminance", tint: swatches[band])
        Text("目標調整").font(.headline)
        HStack {
            if recipe["monochrome"] == 0 {
                mode("色相", "target.hue")
                mode("飽和度", "target.saturation")
            }
            mode("明度", "target.luminance")
        }
        if tool.hasPrefix("target.") { Text("在照片的色彩區域按住並拖曳。").font(.footnote) }
    }

    @ViewBuilder private var grading: some View {
        let key = "grades.\(grade)."
        Picker("顏色分級", selection: $grade) {
            Text("陰影").tag(0); Text("中間調").tag(1); Text("亮部").tag(2); Text("全域").tag(3)
        }.pickerStyle(.segmented).frame(minHeight: 44)
        GradingWheel(hue: recipe[key + "hue"], saturation: recipe[key + "saturation"]) { hue, saturation in
            var updated = recipe
            updated[key + "hue"] = hue
            updated[key + "saturation"] = saturation
            recipe = updated
        }
        adjust("色相 °", key + "hue", 0...360)
        adjust("飽和度", key + "saturation", 0...100)
        adjust("明度", key + "luminance")
        if grade != 3 { adjust("混合", "blend", 0...100); adjust("平衡", "balance") }
    }

    @ViewBuilder private var effects: some View {
        adjust("紋理", "texture")
        adjust("清晰度", "clarity")
        adjust("去朦朧", "dehaze")
        Divider()
        adjust("暈映", "vignette")
        adjust("暈映中點", "vig_mid", 0...100)
        adjust("圓度", "vig_round")
        adjust("羽化", "vig_feather", 0...100)
        adjust("亮部保護", "vig_protect", 0...100)
        Divider()
        adjust("顆粒", "grain", 0...100)
        adjust("顆粒大小", "grain_size", 0...100)
        adjust("粗糙度", "grain_rough", 0...100)
        Divider()
        adjust("光暈總量", "glow", 0...100)
        adjust("亮度門檻", "glow_threshold", 0...100)
        adjust("擴散範圍", "glow_radius", 0...100)
        adjust("暖度", "glow_warmth")
        adjust("方向性", "glow_direction")
    }

    @ViewBuilder private var details: some View {
        adjust("銳化", "sharpening", 0...100)
        adjust("半徑", "radius", 0.5...3, step: 0.1)
        adjust("銳化細節", "sharpen_detail", 0...100)
        adjust("遮色片", "masking", 0...100)
        Divider()
        adjust("雜訊減少", "denoise", 0...100)
        adjust("明度細節", "luma_detail", 0...100)
        adjust("明度對比", "luma_contrast", 0...100)
        Divider()
        adjust("色彩雜訊減少", "color_noise", 0...100)
        adjust("色彩細節", "color_detail", 0...100)
        adjust("色彩平滑度", "color_smooth", 0...100)
    }

    @ViewBuilder private var filmPrint: some View {
        VStack(alignment: .leading, spacing: 6) {
            flag("Film Print · 底片沖印", "film_print").font(.headline)
            if recipe["film_print"] != 0 {
                Text("負片調性").font(.subheadline)
                Picker("負片調性", selection: value("film_stock")) {
                    Text("柔和日光").tag(0.0); Text("暖色日光").tag(1.0)
                }.pickerStyle(.segmented).frame(minHeight: 44)
                Text("相紙").font(.subheadline)
                Picker("相紙", selection: value("film_paper")) {
                    Text("柔調").tag(0.0); Text("高反差").tag(1.0)
                }.pickerStyle(.segmented).frame(minHeight: 44)
                adjust("底片曝光（EV）", "film_ev", -2...2, step: 0.05)
                adjust("相紙曝光（EV）", "paper_ev", -1...1, step: 0.05)
                adjust("顆粒", "film_grain", 0...100)
                adjust("光暈", "film_halo", 0...100)
                Text("相紙曝光越多，印出的照片越暗。可搭配下方描述檔，或選「中性」單獨試印。")
                    .font(.footnote).foregroundStyle(.secondary)
            }
        }.padding(12).background(.thinMaterial, in: RoundedRectangle(cornerRadius: 16))
        Divider()
    }

    private var savedLenses: [[String:Double]] {
        (try? JSONDecoder().decode([[String:Double]].self, from: lenses)) ?? []
    }
    private func saveLenses(_ entries: [[String:Double]]) {
        if let data = try? JSONEncoder().encode(entries) { lenses = data }
    }

    @ViewBuilder private var optics: some View {
        flag("啟用鏡頭校正", "optics")
        run("分析並移除色差", "aberration").buttonStyle(.bordered)
        adjust("紅色通道位移", "ca_red", tint: .red)
        adjust("藍色通道位移", "ca_blue", tint: .blue)
        adjust("移除紫綠邊", "defringe", 0...100)
        adjust("扭曲", "distortion")
        adjust("鏡頭邊緣亮度", "shading")
        Divider()
        Button("儲存鏡頭校正檔") {
            var entry: [String:Double] = [:]
            for key in Recipe.lens { entry[key] = recipe[key] }
            saveLenses(savedLenses + [entry])
        }.frame(minHeight: 44)
        let entries = savedLenses
        ForEach(entries.indices, id: \.self) { index in
            HStack {
                Button("鏡頭校正檔 \(index + 1)") {
                    var updated = recipe
                    for (key, value) in entries[index] { updated[key] = value }
                    recipe = updated
                }.frame(minHeight: 44)
                Spacer()
                Button(role: .destructive) {
                    var updated = entries
                    updated.remove(at: index)
                    saveLenses(updated)
                } label: {
                    Image(systemName: "trash").frame(width: 44, height: 44)
                }.accessibilityLabel("刪除鏡頭校正檔 \(index + 1)")
            }
        }
    }

    private func boundary(_ label: String, _ key: String, _ range: ClosedRange<Double>) -> some View {
        let b = Binding<Double>(get: { recipe[key] * 100 }, set: { recipe[key] = $0 / 100 })
        return PanelDial(label, b, range, step: 0.1, neutral: Recipe()[key] * 100)
    }

    private func cropRatio(_ label: String, _ w: Double, _ h: Double) -> some View {
        Button(label) {
            let upright = Int(recipe["turns"]).isMultiple(of: 2) ? sourceAspect : 1 / sourceAspect
            let ratio = (w / h) / upright
            let width = min(1, ratio), height = min(1, 1 / ratio)
            var updated = recipe
            updated["left"] = (1-width)/2
            updated["right"] = (1+width)/2
            updated["top"] = (1-height)/2
            updated["bottom"] = (1+height)/2
            recipe = updated
            tool = ""
        }
    }

    @ViewBuilder private var geometry: some View {
        HStack {
            run("向左旋轉", "rotateLeft")
            Spacer()
            run("向右旋轉", "rotateRight")
        }
        flag("水平翻轉", "flip_x")
        flag("垂直翻轉", "flip_y")
        mode("在相片上拖曳裁切", "crop")
        if sourceAspect > 0 && sourceAspect.isFinite {
            Menu("依比例置中裁切") {
                cropRatio("1 × 1", 1, 1)
                cropRatio("3 × 2", 3, 2)
                cropRatio("2 × 3", 2, 3)
                cropRatio("4 × 5", 4, 5)
                cropRatio("5 × 4", 5, 4)
                cropRatio("16 × 9", 16, 9)
                cropRatio("9 × 16", 9, 16)
            }.frame(minHeight: 44)
        }
        boundary("左緣 %", "left", 0...max(0, recipe["right"] * 100 - 0.1))
        boundary("上緣 %", "top", 0...max(0, recipe["bottom"] * 100 - 0.1))
        boundary("右緣 %", "right", min(100, recipe["left"] * 100 + 0.1)...100)
        boundary("下緣 %", "bottom", min(100, recipe["top"] * 100 + 0.1)...100)
        Button("重設裁切") {
            var updated = recipe
            for key in ["left","top","right","bottom"] { updated[key] = Recipe()[key] }
            recipe = updated
        }.frame(minHeight: 44)
        Divider()
        Text("幾何").font(.headline)
        HStack {
            run("自動", "upright")
            Spacer()
            run("水平", "level")
            Spacer()
            run("垂直", "vertical")
            Spacer()
            run("完整", "full")
        }
        mode("引導式", "guided")
        if tool == "guided" || !recipe.guides.isEmpty {
            Text("沿建物邊緣畫 2 至 4 條線。已畫 \(recipe.guides.count) 條。").font(.footnote)
            HStack {
                Button("清除參考線") { recipe.guides = [] }.frame(minHeight: 44)
                Spacer()
                run("套用", "guided").disabled(!(2...4).contains(recipe.guides.count))
            }
        }
        adjust("拉直 °", "angle", -45...45, step: 0.1)
        adjust("垂直", "vertical")
        adjust("水平", "horizontal")
        adjust("外觀比例", "aspect")
        adjust("縮放", "scale", 50...200)
        adjust("水平位移", "shift_x")
        adjust("垂直位移", "shift_y")
        flag("限制裁切", "constrain")
    }

    private static let maskTools = ["linear","radial","brush","clone","heal","color","luminance"]
    private static let maskNames = ["線性漸層","放射狀漸層","筆刷","仿製","修復","顏色範圍","明度範圍"]
    private func maskName(_ m: BrushMask) -> String {
        let kind = Int(m["kind"])
        return m.name.isEmpty && Self.maskNames.indices.contains(kind) ? Self.maskNames[kind] : m.name
    }

    @ViewBuilder private var masks: some View {
        let removal = tab == .remove
        let ids = recipe.masks.indices.filter { i in
            let kind = Int(recipe.masks[i]["kind"])
            return (kind == 3 || kind == 4) == removal
        }
        HStack {
            Button("新增") { selectedMask = -1; tool = removal ? "heal" : "brush" }
                .disabled(recipe.masks.count >= 32)
            Spacer()
            Text("\(recipe.masks.count) / 32").font(.caption.monospacedDigit())
            Button("檢視相片") { tool = "" }.frame(minHeight: 44)
        }
        if !ids.isEmpty {
            let layers = recipe.masks
            Picker("圖層", selection: Binding(get: { ids.contains(selectedMask) ? selectedMask : -1 }, set: {
                selectedMask = $0; tool = ""
            })) {
                Text("新增圖層").tag(-1)
                ForEach(ids, id: \.self) { i in
                    Text("\(i + 1) · \(maskName(layers[i]))").tag(i)
                }
            }.pickerStyle(.menu).frame(minHeight: 44)
        }
        let tools = removal ? [4,3] : [2,0,1,5,6]
        let hasLayer = ids.contains(selectedMask)
        let subtract = tool.hasSuffix("-") && hasLayer && !removal
        if hasLayer && !removal {
            Picker("遮色片操作", selection: Binding<Bool>(get: { subtract }, set: { minus in
                let base = tool.isEmpty ? "brush" : String(tool.prefix(while: { $0 != "-" }))
                tool = base + (minus ? "-" : "")
            })) {
                Text("新增至").tag(false); Text("減去").tag(true)
            }.pickerStyle(.segmented).frame(minHeight: 44)
        }
        LazyVGrid(columns: [GridItem(.flexible()), GridItem(.flexible())]) {
            ForEach(tools, id: \.self) { i in
                mode(Self.maskNames[i], Self.maskTools[i] + (subtract ? "-" : ""))
            }
            if hasLayer && removal { mode("指定來源", "source") }
        }
        if !tool.isEmpty {
            Text(tool == "source" ? "點一下相片以設定取樣來源。" :
                    tool.hasPrefix("color") || tool.hasPrefix("luminance")
                    ? "點選要調整的區域，再微調範圍。" : "在照片上拖曳繪製，完成後可調整參數。")
                .font(.footnote).foregroundStyle(.secondary)
        }
        if hasLayer {
            let i = selectedMask
            let layer = Binding<BrushMask>(get: {
                recipe.masks.indices.contains(i) ? recipe.masks[i] : BrushMask()
            }, set: { replacement in
                if recipe.masks.indices.contains(i) { recipe.masks[i] = replacement }
            })
            if !removal {
                Toggle("遮色片覆蓋", isOn: Binding(get: { overlay }, set: {
                    overlay = $0; action("overlay", $0 ? 1 : 0)
                })).frame(minHeight: 44)
            }
            MaskInspector(layer: layer, part: $part, removal: removal)
            Button("刪除圖層", role: .destructive) {
                guard recipe.masks.indices.contains(i) else { return }
                selectedMask = -1; tool = ""
                if overlay { overlay = false; action("overlay", 0) }
                recipe.masks.remove(at: i)
            }.frame(minHeight: 44)
        }
    }
}

private struct MaskInspector: View {
    @Binding var layer: BrushMask
    @Binding var part: Int
    let removal: Bool

    private func field(_ key: String, shape: Bool = false, factor: Double = 1) -> Binding<Double> {
        let index = part - 1
        return Binding(get: {
            if shape && layer.parts.indices.contains(index) { return layer.parts[index][key] * factor }
            return layer[key] * factor
        }, set: { value in
            if shape && layer.parts.indices.contains(index) { layer.parts[index][key] = value / factor }
            else { layer[key] = value / factor }
        })
    }

    private func slider(_ title: String,_ key: String,_ limits: ClosedRange<Double> = -100...100,
                        step: Double = 1, shape: Bool = false, factor: Double = 1) -> some View {
        PanelDial(title, field(key, shape: shape, factor: factor), limits,
                  step: step, neutral: BrushMask()[key] * factor)
    }

    private func check(_ name: String, _ key: String) -> some View {
        Toggle(name, isOn: Binding(get: { layer[key] != 0 }, set: { layer[key] = $0 ? 1 : 0 }))
            .frame(minHeight: 44)
    }

    var body: some View {
        Divider()
        TextField("圖層名稱", text: $layer.name).textFieldStyle(.roundedBorder).frame(minHeight: 44)
        check("啟用", "enabled")
        if !removal {
            check("反轉", "invert")
            if !layer.parts.isEmpty {
                let parts = layer.parts
                Picker("遮色片元件", selection: $part) {
                    Text("主元件").tag(0)
                    ForEach(parts.indices, id: \.self) { i in
                        Text("\(i + 2)  \(parts[i]["subtract"] != 0 ? "−" : "+")").tag(i + 1)
                    }
                }.frame(minHeight: 44)
                if layer.parts.indices.contains(part - 1) {
                    Button("刪除此元件", role: .destructive) {
                        let i = part - 1
                        part = 0
                        if layer.parts.indices.contains(i) { layer.parts.remove(at: i) }
                    }.frame(minHeight: 44)
                }
            }
        }
        let kind = Int(field("kind", shape: true).wrappedValue)
        if [2,3,4].contains(kind) { slider("大小（半徑 %）","radius",0.2...50,step: 0.1,shape: true,factor: 100) }
        slider("羽化 %","feather",0...100,shape: true,factor: 100)
        if kind == 2 { slider("流量 %","flow",0...100,shape: true,factor: 100) }
        if kind == 1 { slider("旋轉 °","angle",-180...180,shape: true) }
        if kind == 5 || kind == 6 { slider("範圍 %","range",0.1...100,step: 0.1,shape: true,factor: 100) }
        if [0,1,3,4].contains(kind) {
            DisclosureGroup(removal ? "來源位置" : "調整位置") {
                if removal {
                    slider("來源 X %","sx",0...100,step: 0.1,shape: true,factor: 100)
                    slider("來源 Y %","sy",0...100,step: 0.1,shape: true,factor: 100)
                } else {
                    slider("位置 X %","x",0...100,step: 0.1,shape: true,factor: 100)
                    slider("位置 Y %","y",0...100,step: 0.1,shape: true,factor: 100)
                    if kind == 0 || kind == 1 {
                        slider("終點 X %","bx",0...100,step: 0.1,shape: true,factor: 100)
                        slider("終點 Y %","by",0...100,step: 0.1,shape: true,factor: 100)
                    }
                }
            }.frame(minHeight: 44)
        }
        slider("不透明度 %","opacity",0...100,factor: 100)
        if !removal { adjustments }
    }

    @ViewBuilder private var adjustments: some View {
        Text("光線").font(.headline)
        slider("曝光度","exposure",-5...5,step: 0.01)
        slider("對比","contrast"); slider("亮部","highlights"); slider("陰影","shadows")
        slider("白色","whites"); slider("黑色","blacks")
        Text("顏色").font(.headline)
        slider("色溫","temperature"); slider("色調","tint"); slider("飽和度","saturation")
        slider("色相 °","hue",-180...180)
        ColorPicker("顏色", selection: Binding<Color>(get: {
            Color(red: layer["color.0"], green: layer["color.1"], blue: layer["color.2"])
        }, set: { color in
            var r: CGFloat = 0, g: CGFloat = 0, b: CGFloat = 0, a: CGFloat = 0
            if UIColor(color).getRed(&r, green: &g, blue: &b, alpha: &a) {
                var updated = layer
                for (i,n) in [r,g,b].enumerated() { updated["color.\(i)"] = min(1, max(0, Double(n))) }
                if updated["color_amount"] == 0 { updated["color_amount"] = 20 }
                layer = updated
            }
        }), supportsOpacity: false).frame(minHeight: 44)
        slider("顏色總量","color_amount",0...100)
        Text("效果").font(.headline)
        slider("紋理","texture"); slider("清晰度","clarity"); slider("去朦朧","dehaze")
        Text("細節").font(.headline)
        slider("銳利度","sharpness"); slider("雜訊","noise",0...100)
        slider("摩爾紋","moire",0...100); slider("修飾外緣","fringe",0...100)
    }
}
