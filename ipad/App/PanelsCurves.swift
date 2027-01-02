import SwiftUI

struct ToneCurves: View {
    @Binding var recipe: Recipe
    @State private var parametric = false
    @State private var channel = 0
    @State private var selected = 0
    @State private var drag: (index: Int, x: Double, y: Double)?
    private let names = ["RGB", "紅", "綠", "藍", "明度"]
    private let inks: [Color] = [.primary, .red, .green, .blue, .secondary]
    private let labels = ["陰影", "暗部", "光線", "亮部", "陰影分界", "中間調分界", "亮部分界"]

    private var nodes: [[Double]] {
        let saved = recipe.points[channel]
        if saved.count >= 2 && saved.allSatisfy({ $0.count == 2 }) { return saved }
        if channel < 4 {
            let knots = (0...4).map { [Double($0) / 4, recipe["curves.\(channel).\($0)"]] }
            if knots.contains(where: { $0[0] != $0[1] }) { return knots }
        }
        return [[0,0],[1,1]]
    }
    private var boundaries: [Double] { (0..<3).map { recipe["splits.\($0)"] } }

    private func save(_ new: [[Double]]) {
        var copy = recipe
        copy.points[channel] = new
        if channel < 4 {
            for i in 0...4 { copy.values["curves.\(channel).\(i)"] = nil }
        }
        recipe = copy
    }

    private func move(_ index: Int, x: Double, y: Double) {
        var p = nodes
        guard p.indices.contains(index) else { return }
        if index > 0 && index < p.count-1 {
            p[index][0] = min(p[index+1][0] - 0.004, max(p[index-1][0] + 0.004, x))
        }
        p[index][1] = min(1, max(0, y))
        save(p)
    }

    private func start(at touch: CGPoint, size: CGSize) {
        let u = min(1, max(0, Double(touch.x - 10) / max(1, Double(size.width - 20))))
        let v = min(1, max(0, 1 - Double(touch.y - 10) / max(1, Double(size.height - 20))))
        if parametric {
            let zone = boundaries.filter { $0 <= u * 100 }.count
            drag = (zone, 0, recipe["parametric.\(zone)"])
            return
        }
        var p = nodes
        var distance = 18.0, hit: Int?
        for i in p.indices {
            let dx = (u - p[i][0]) * Double(size.width - 20)
            let dy = (v - p[i][1]) * Double(size.height - 20)
            let d = hypot(dx, dy)
            if d < distance { distance = d; hit = i }
        }
        if let i = hit {
            selected = i
            drag = (i, p[i][0], p[i][1])
        } else if p.count < 16, let i = p.firstIndex(where: { $0[0] >= u }),
                  i > 0, u - p[i-1][0] >= 0.004, p[i][0] - u >= 0.004 {
            p.insert([u,v], at: i)
            selected = i
            drag = (i,u,v)
            save(p)
        }
    }

    private func draw(_ context: inout GraphicsContext, size: CGSize) {
        let width = max(1, Double(size.width - 20))
        let height = max(1, Double(size.height - 20))
        func point(_ x: Double, _ y: Double) -> CGPoint {
            CGPoint(x: 10 + x * width, y: 10 + (1-y) * height)
        }
        var grid = Path()
        for i in 0...4 {
            let t = Double(i) / 4
            grid.move(to: point(0,t)); grid.addLine(to: point(1,t))
            if !parametric { grid.move(to: point(t,0)); grid.addLine(to: point(t,1)) }
        }
        if parametric {
            for split in boundaries {
                grid.move(to: point(split / 100, 0)); grid.addLine(to: point(split / 100, 1))
            }
        }
        grid.move(to: point(0,0)); grid.addLine(to: point(1,1))
        context.stroke(grid, with: .color(.secondary.opacity(0.3)), lineWidth: 1)
        let ink = parametric ? Color.primary : inks[channel]
        let samples = parametric ? CurvePlot.parametric(recipe) : CurvePlot.points(nodes)
        var path = Path()
        path.move(to: point(0,samples[0]))
        for i in 1..<samples.count {
            path.addLine(to: point(Double(i)/Double(samples.count-1), samples[i]))
        }
        context.stroke(path, with: .color(ink), lineWidth: 2)
        if !parametric {
            for (i, node) in nodes.enumerated() {
                let p = point(node[0], node[1])
                let r: CGFloat = i == selected ? 8 : 5
                let dot = Path(ellipseIn: CGRect(x: p.x-r, y: p.y-r, width: 2*r, height: 2*r))
                context.fill(dot, with: .color(ink))
                context.stroke(dot, with: .color(.white), lineWidth: 1.5)
            }
        }
    }

    private var chart: some View {
        GeometryReader { geo in
            Canvas { context, size in draw(&context, size: size) }
                .background(Color.primary.opacity(0.05), in: RoundedRectangle(cornerRadius: 12))
                .contentShape(Rectangle())
                .gesture(DragGesture(minimumDistance: 0).onChanged { event in
                    if drag == nil { start(at: event.startLocation, size: geo.size); return }
                    guard let origin = drag else { return }
                    if parametric {
                        recipe["parametric.\(origin.index)"] = min(100, max(-100, origin.y - Double(event.translation.height)))
                    } else {
                        let dx = Double(event.translation.width) / max(1, Double(geo.size.width - 20))
                        let dy = Double(event.translation.height) / max(1, Double(geo.size.height - 20))
                        move(origin.index, x: origin.x + dx, y: origin.y - dy)
                    }
                }.onEnded { _ in drag = nil })
        }.frame(height: 214)
    }

    @ViewBuilder private var pointControls: some View {
        let p = nodes
        let i = min(selected, p.count - 1)
        let interior = i > 0 && i < p.count - 1
        HStack {
            Button("刪除點") {
                guard interior else { return }
                var updated = p
                updated.remove(at: i)
                selected = i - 1
                save(updated)
            }.disabled(!interior).frame(minHeight: 44)
            Spacer()
            Button("重設此色版") { selected = 0; save([]) }.frame(minHeight: 44)
        }
        PanelDial("輸入 %", Binding(get: { p[i][0] * 100 }, set: { move(i,x: $0 / 100,y: p[i][1]) }),
                  0...100, step: 0.1, neutral: p[i][0] * 100).disabled(!interior)
        PanelDial("輸出 %", Binding(get: { p[i][1] * 100 }, set: { move(i,x: p[i][0],y: $0 / 100) }),
                  0...100, step: 0.1, neutral: p[i][0] * 100)
    }

    @ViewBuilder private var zoneControls: some View {
        ForEach([3,2,1,0,4,5,6], id: \.self) { i in
            let key = i < 4 ? "parametric.\(i)" : "splits.\(i-4)"
            let data = Binding<Double>(get: { recipe[key] }, set: { recipe[key] = $0 })
            if i < 4 {
                PanelDial(labels[i], data, -100...100)
            } else {
                let low = i == 4 ? 1 : recipe["splits.\(i-5)"] + 1
                let high = i == 6 ? 99 : recipe["splits.\(i-3)"] - 1
                PanelDial(labels[i], data, low...max(low, high), neutral: Recipe()[key])
            }
        }
    }

    var body: some View {
        Picker("曲線", selection: $parametric) {
            Text("點曲線").tag(false); Text("參數型曲線").tag(true)
        }.pickerStyle(.segmented).frame(minHeight: 44)
        if !parametric {
            HStack(spacing: 4) {
                ForEach(names.indices, id: \.self) { i in
                    Button {
                        selected = 0
                        channel = i
                    } label: {
                        Text(names[i]).font(.footnote.bold()).foregroundStyle(inks[i])
                            .frame(maxWidth: .infinity, minHeight: 44)
                            .background(inks[i].opacity(channel == i ? 0.18 : 0.045), in: Capsule())
                    }.accessibilityAddTraits(channel == i ? .isSelected : [])
                }
            }
        }
        chart
        Text(parametric ? "上下拖曳調整四個區域的明暗。" : "點一下新增控制點，拖曳可調整位置。")
            .foregroundStyle(.secondary).font(.footnote)
        if parametric { zoneControls } else { pointControls }
    }
}
