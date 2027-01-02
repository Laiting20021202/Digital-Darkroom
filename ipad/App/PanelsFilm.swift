import SwiftUI

// Keep the order and sleeve palette in sync with desktop/film_profiles.hpp and dd::Look.
private struct FilmStock {
    let title, film, speed: String
    let base, accent, ink: Color

    init(_ title: String, _ film: String, _ speed: String, _ base: Int, _ accent: Int, _ ink: Int) {
        func color(_ rgb: Int) -> Color {
            Color(red: Double(rgb >> 16) / 255, green: Double((rgb >> 8) & 255) / 255, blue: Double(rgb & 255) / 255)
        }
        self.title = title; self.film = film; self.speed = speed
        self.base = color(base); self.accent = color(accent); self.ink = color(ink)
    }

    static let stocks: [FilmStock] = [
        FilmStock("柔光人像 160", "Portra", "160", 0xf7e4cb, 0xf9a372, 0x713d34),
        FilmStock("暖調人像 400", "Portra", "400", 0xffdfae, 0xe96554, 0x702737),
        FilmStock("暮色人像 800", "Portra", "800", 0x4c2f58, 0xf29b81, 0xffedce),
        FilmStock("清透人像 400H", "Pro", "400H", 0xe4f0ce, 0x58cfa0, 0x174c42),
        FilmStock("金色時光 200", "Gold", "200", 0xffdc4d, 0xf26632, 0x6b2825),
        FilmStock("活力日常 400", "UltraMax", "400", 0x163e82, 0xffad42, 0xfff6d8),
        FilmStock("翠綠日常 400", "Superia", "400", 0x008465, 0x8de8b5, 0xffffff),
        FilmStock("清新日光 200", "C200", "200", 0xe3f2d0, 0x8ccb66, 0x17493f),
        FilmStock("鮮明風景 100", "Ektar", "100", 0x9e192c, 0xff9460, 0xfff3d8),
        FilmStock("濃彩風景 50", "Velvia", "50", 0x4a1d63, 0xe8519a, 0xffe6fd),
        FilmStock("晴空風景 100F", "Provia", "100F", 0x184ca1, 0x41d0d4, 0xf3fafb),
        FilmStock("柔和風景 100F", "Astia", "100F", 0xf6e0f1, 0xbca5de, 0x493953),
        FilmStock("霓虹夜色 800T", "800T", "800", 0x092e40, 0xe75e4a, 0xbdfaf5),
        FilmStock("日光電影 250D", "Vision 3", "250D", 0x112a39, 0xfbbb5d, 0xffe4b0),
        FilmStock("鎢絲電影 500T", "Vision 3", "500T", 0x182137, 0x7ad2dc, 0xcbe8fc),
        FilmStock("復古電影 64", "Kodachrome", "64", 0x78272d, 0xffb347, 0xfbe4ac),
        FilmStock("經典銀鹽 400", "Tri-X", "400", 0x282928, 0xbfc2bf, 0xffedc2),
        FilmStock("街頭黑白 400", "HP5 Plus", "400", 0xf2eee4, 0x7da68b, 0x181e20),
        FilmStock("細緻黑白 100", "Acros", "100", 0x294044, 0x95b5b7, 0xe3efee),
        FilmStock("高感黑白 3200", "Delta", "3200", 0x202028, 0xae9acd, 0xe8e4f2),
    ]
}

private struct FilmCanister: View {
    let stock: FilmStock

    private var cap: some View {
        Capsule().fill(LinearGradient(colors: [.black, .gray, .black, .black.opacity(0.85), .gray, .black],
                                      startPoint: .leading, endPoint: .trailing))
    }
    var body: some View {
        VStack(spacing: -1) {
            cap.frame(width: 34, height: 13)
            cap.frame(width: 86, height: 7)
            ZStack {
                stock.base
                Circle().fill(stock.accent.opacity(0.65)).frame(width: 88, height: 88).offset(x: 57, y: 25)
                VStack(alignment: .leading, spacing: 1) {
                    Text("DIGITAL DARKROOM").font(.system(size: 8, weight: .bold)).tracking(0.8)
                    Text(stock.film).font(.system(size: 24, weight: .heavy, design: .serif))
                        .lineLimit(1).minimumScaleFactor(0.55)
                    Text(stock.speed).font(.system(size: 17, weight: .bold, design: .rounded))
                }.foregroundStyle(stock.ink).frame(width: 100, alignment: .leading)
                Rectangle().fill(stock.accent).frame(height: 7).offset(y: 35)
            }
            .frame(width: 124, height: 78).clipped()
            .rotationEffect(.degrees(90)).frame(width: 78, height: 124)
            .overlay(LinearGradient(colors: [.black.opacity(0.52), .clear, .white.opacity(0.23),
                                              .clear, .clear, .white.opacity(0.15), .black.opacity(0.42)],
                                     startPoint: .leading, endPoint: .trailing))
            cap.frame(width: 86, height: 7)
        }.shadow(color: .black.opacity(0.15), radius: 3, y: 3).accessibilityHidden(true)
    }
}

struct FilmLibrary: View {
    @Binding var selection: Double
    @Binding var amount: Double
    @AppStorage("dd.favorite-looks") private var favorites = 0
    @State private var group = 0
    private let sections = ["全部","人像","日常","風景","電影","黑白","最愛"]

    static func name(_ id: Int) -> String {
        if FilmStock.stocks.indices.contains(id - 3) { return FilmStock.stocks[id - 3].title }
        return id == 2 ? "單色" : id == 1 ? "彩色" : "中性"
    }

    private func star(_ id: Int) -> some View {
        let mask = 1 << id
        let favorite = favorites & mask != 0
        return Button { favorites ^= mask } label: {
            Image(systemName: favorite ? "star.fill" : "star")
                .foregroundStyle(favorite ? Color.orange : Color.secondary)
                .frame(width: 44, height: 44).contentShape(Rectangle())
        }.accessibilityLabel((favorite ? "取消收藏" : "收藏") + Self.name(id))
    }

    private func card(_ i: Int) -> some View {
        let active = Int(selection) == i + 3
        let stock = FilmStock.stocks[i]
        return VStack(spacing: 0) {
            Button { selection = Double(i + 3) } label: {
                VStack(spacing: 10) {
                    FilmCanister(stock: stock)
                    Text(stock.title).font(.footnote.weight(.medium)).foregroundStyle(Color.primary)
                        .lineLimit(1).minimumScaleFactor(0.7)
                }
                .frame(maxWidth: .infinity).padding(.top, 14).contentShape(Rectangle())
            }.accessibilityAddTraits(active ? .isSelected : [])
            star(i + 3)
        }
        .background(Color.primary.opacity(0.045), in: RoundedRectangle(cornerRadius: 14))
        .overlay(RoundedRectangle(cornerRadius: 14).stroke(active ? Color.accentColor : .clear, lineWidth: 2))
    }

    var body: some View {
        let id = Int(selection)
        let filtered = FilmStock.stocks.indices.filter { i in
            group == 0 || group == i / 4 + 1 || (group == 6 && favorites & (1 << (i + 3)) != 0)
        }
        HStack {
            Text(Self.name(id)).font(.headline)
            Spacer()
            if (0...22).contains(id) { star(id) }
        }
        PanelDial("總量", $amount, 0...200, neutral: 100).disabled(id == 0 || id == 2)
        HStack {
            ForEach(0..<3, id: \.self) { i in
                Button { selection = Double(i) } label: {
                    Text(Self.name(i)).frame(maxWidth: .infinity, minHeight: 44)
                        .background(Color.accentColor.opacity(id == i ? 0.17 : 0.04), in: Capsule())
                }.accessibilityAddTraits(id == i ? .isSelected : [])
            }
        }
        Picker("底片分類", selection: $group) {
            ForEach(sections.indices, id: \.self) { i in Text(sections[i]).tag(i) }
        }.pickerStyle(.menu).frame(minHeight: 44)
        if group == 6 {
            ForEach(0..<3, id: \.self) { i in
                if favorites & (1 << i) != 0 {
                    HStack { Button(Self.name(i)) { selection = Double(i) }; Spacer(); star(i) }
                }
            }
            if favorites == 0 { Text("點選星號收藏常用描述檔。").font(.footnote).foregroundStyle(.secondary) }
        }
        LazyVGrid(columns: [GridItem(.flexible()), GridItem(.flexible())], spacing: 12) {
            ForEach(filtered, id: \.self) { i in card(i) }
        }
    }
}
