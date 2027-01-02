import SwiftUI
import UniformTypeIdentifiers

struct ExportPanel: View {
    @Binding var options: ExportSettings
    let count: Int
    let run: () -> Void
    @State private var showLogoPicker = false
    @State private var logoFailure = ""
    @State private var customLength = false

    var body: some View {
        Form {
            Section {
                Picker("檔案類型", selection: $options.format) {
                    ForEach(ExportSettings.Format.allCases, id: \.self) { item in Text(item.rawValue).tag(item) }
                }
                if options.format == .original {
                    Label("原始檔複本包含完整拍攝資訊及可能的 GPS 定位，不含本次修圖。", systemImage: "exclamationmark.triangle")
                        .foregroundStyle(.orange)
                } else {
                    Picker("輸出色彩空間", selection: $options.space) {
                        Text("sRGB").tag(0)
                        Text("Adobe RGB").tag(2)
                        Text("Display P3").tag(1)
                    }.pickerStyle(.segmented)
                    if options.format == .jpeg {
                        slider("品質", $options.quality, 1...100)
                    } else {
                        Toggle("無損壓縮", isOn: $options.compression)
                        if options.format == .hdr {
                            Text("32 位元浮點 TIFF 使用線性 ICC，保留參考白以上的亮部。").font(.footnote)
                        }
                    }
                }
                TextField("檔名前綴（留白使用原檔名）", text: $options.prefix)
                    .textInputAutocapitalization(.never).autocorrectionDisabled()
                Text("自動附加序號，由 001 開始。").font(.footnote).foregroundStyle(.secondary)
            }
            if options.format != .original {
                sizing
                watermark
                Section("選擇保留的中繼資料") {
                    Toggle("拍攝資訊", isOn: $options.capture)
                    Toggle("版權", isOn: $options.copyright)
                    Toggle("影像說明", isOn: $options.description)
                    Toggle("GPS 定位", isOn: $options.location)
                }
            }
        }
        .scrollDismissesKeyboard(.interactively)
        .safeAreaInset(edge: .bottom) {
            Button(action: run) {
                Label("匯出 \(count) 張相片", systemImage: "square.and.arrow.up")
                    .frame(maxWidth: .infinity, minHeight: 34)
            }
            .buttonStyle(.borderedProminent).padding().background(.regularMaterial)
            .disabled(count < 1 || (options.format != .original &&
                ((options.mark == 1 && options.text.isEmpty) || (options.mark == 2 && options.logo == nil))))
        }
        .fileImporter(isPresented: $showLogoPicker, allowedContentTypes: [.png]) { result in
            do {
                let url = try result.get()
                let allowed = url.startAccessingSecurityScopedResource()
                defer { if allowed { url.stopAccessingSecurityScopedResource() } }
                let bytes = try url.resourceValues(forKeys: [.fileSizeKey]).fileSize ?? 0
                guard bytes > 0, bytes <= 32*1024*1024 else { throw PhotoIOError("請選擇 32 MB 以下的 PNG。") }
                options.logo = try Data(contentsOf: url)
                logoFailure = ""
            } catch { logoFailure = error.localizedDescription }
        }
    }

    private var sizing: some View {
        Section("尺寸與銳利化") {
            Picker("尺寸", selection: Binding(get: {
                customLength || ![0, 2048, 4096].contains(options.maxEdge) ? -1 : options.maxEdge
            }, set: { v in
                customLength = v == -1
                options.maxEdge = customLength ? max(320, options.maxEdge) : v
            })) {
                Text("每張原尺寸").tag(0)
                Text("長邊 2048 像素").tag(2048)
                Text("長邊 4096 像素").tag(4096)
                Text("自訂長邊上限").tag(-1)
            }
            if customLength || ![0, 2048, 4096].contains(options.maxEdge) {
                Stepper("長邊 \(options.maxEdge) 像素", value: $options.maxEdge, in: 1...65535)
                Slider(value: Binding(get: { Double(options.maxEdge) }, set: { options.maxEdge = Int($0) }),
                       in: 1...65535, step: 1).accessibilityLabel("長邊上限")
            }
            Picker("輸出銳利化", selection: $options.sharpen) {
                Text("關閉").tag(0)
                Text("低").tag(1)
                Text("標準").tag(2)
                Text("高").tag(3)
            }
        }
    }

    private var watermark: some View {
        Section("浮水印") {
            Picker("來源", selection: $options.mark) {
                Text("關閉").tag(0)
                Text("文字").tag(1)
                Text("PNG").tag(2)
            }.pickerStyle(.segmented)
            if options.mark == 1 { TextField("浮水印文字", text: $options.text) }
            if options.mark == 2 {
                Button(options.logo == nil ? "選擇 PNG" : "更換 PNG") { showLogoPicker = true }
                if !logoFailure.isEmpty { Text(logoFailure).foregroundStyle(.red) }
            }
            if options.mark != 0 {
                Picker("位置", selection: $options.anchor) {
                    let anchors = ["左上", "上方", "右上", "左側", "中央", "右側", "左下", "下方", "右下"]
                    ForEach(0..<9, id: \.self) { i in Text(anchors[i]).tag(i) }
                }
                slider("尺寸", $options.size, 1...100)
                slider("不透明度", $options.opacity, 0...100)
                if options.anchor % 3 != 1 { slider("水平邊距", $options.horizontal, 0...50) }
                if options.anchor / 3 != 1 { slider("垂直邊距", $options.vertical, 0...50) }
            }
        }
    }
    private func slider(_ name: String, _ value: Binding<Double>, _ range: ClosedRange<Double>) -> some View {
        VStack(alignment: .leading) {
            Text("\(name)  \(Int(value.wrappedValue))%").monospacedDigit()
            Slider(value: value, in: range, step: 1).accessibilityLabel(name)
        }
    }
}
