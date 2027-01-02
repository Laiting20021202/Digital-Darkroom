import SwiftUI

extension View {
    @ViewBuilder func panelGlass() -> some View {
        #if compiler(>=6.2)
        if #available(iOS 26.0, *) {
            glassEffect(.regular.interactive(), in: .capsule)
        } else {
            background(.thinMaterial, in: Capsule())
        }
        #else
        background(.thinMaterial, in: Capsule())
        #endif
    }
}

struct PanelDial: View {
    let label: String
    @Binding var value: Double
    let limits: ClosedRange<Double>
    let step: Double
    let neutral: Double
    let tint: Color

    init(_ title: String, _ binding: Binding<Double>, _ bounds: ClosedRange<Double>,
         step: Double = 1, neutral: Double = 0, tint: Color = .accentColor) {
        label = title
        _value = binding
        limits = bounds
        self.step = step
        self.neutral = neutral
        self.tint = tint
    }

    private func bounded(_ x: Double) -> Double {
        min(limits.upperBound, max(limits.lowerBound, x))
    }

    private func change(_ x: Double) {
        let amount = bounded(x)
        if amount != value { value = amount }
    }

    private func nudge(_ up: Bool) -> some View {
        Button {
            change(((value / step).rounded() + (up ? 1 : -1)) * step)
        } label: {
            Image(systemName: up ? "plus" : "minus")
                .font(.body.weight(.medium)).frame(width: 44, height: 44)
                .contentShape(Rectangle())
        }
        .accessibilityLabel((up ? "增加" : "減少") + label)
        .disabled(up ? value >= limits.upperBound : value <= limits.lowerBound)
    }

    var body: some View {
        VStack(spacing: 0) {
            Button { change(neutral) } label: {
                HStack {
                    Text(label).foregroundStyle(Color.primary)
                    Spacer(minLength: 4)
                    if abs(value - neutral) >= step / 2 {
                        Image(systemName: "arrow.uturn.backward").font(.caption2).foregroundStyle(.secondary)
                    }
                    Text(value, format: .number.precision(.fractionLength(step < 0.1 ? 2 : step < 1 ? 1 : 0)))
                        .monospacedDigit().foregroundStyle(abs(value-neutral) >= step/2 ? Color.accentColor : Color.secondary)
                }.font(.subheadline.weight(.medium)).frame(minHeight: 44).contentShape(Rectangle())
            }.accessibilityHint("點兩下重設")
            HStack(spacing: 3) {
                nudge(false)
                if limits.upperBound - limits.lowerBound >= step - 1e-9 {
                    Slider(value: Binding(get: { bounded(value) }, set: { change(($0 / step).rounded() * step) }),
                           in: limits)
                        .accessibilityLabel(label)
                        .accessibilityAdjustableAction { direction in
                            change(value + (direction == .increment ? step : -step))
                        }
                        .tint(tint).frame(minHeight: 44)
                } else {
                    Divider().frame(maxWidth: .infinity)
                }
                nudge(true)
            }
        }
    }
}

struct GradingWheel: View {
    let hue: Double
    let saturation: Double
    let set: (Double, Double) -> Void
    private static let spectrum: [Color] = (0...24).map { Color(hue: Double($0)/24, saturation: 1, brightness: 1) }

    var body: some View {
        GeometryReader { geo in
            let side = min(geo.size.width, geo.size.height)
            let radius = max(1, side / 2 - 11)
            let angle = hue * Double.pi / 180
            let distance = CGFloat(saturation / 100) * radius
            ZStack {
                Circle().fill(AngularGradient(colors: Self.spectrum, center: .center))
                    .overlay(Circle().fill(RadialGradient(colors: [.white, .white.opacity(0)], center: .center,
                                                         startRadius: 0, endRadius: radius)))
                    .padding(11)
                Circle().stroke(.white, lineWidth: 3).frame(width: 19, height: 19)
                    .shadow(color: .black, radius: 2)
                    .offset(x: distance * CGFloat(cos(angle)), y: distance * CGFloat(sin(angle)))
            }
            .frame(width: side, height: side)
            .contentShape(Circle())
            .gesture(DragGesture(minimumDistance: 0).onChanged { event in
                let dx = Double(event.location.x - side/2), dy = Double(event.location.y - side/2)
                let degrees = atan2(dy, dx) * 180 / Double.pi
                let level = min(100, hypot(dx, dy) * 100 / Double(radius))
                set(level < 1 ? hue : (degrees < 0 ? degrees + 360 : degrees).rounded(), level.rounded())
            })
            .accessibilityHidden(true)
            .position(x: geo.size.width / 2, y: geo.size.height / 2)
        }.frame(height: 202)
    }
}
