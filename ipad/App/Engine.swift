import Foundation
import CoreGraphics
import DarkroomCore

private enum RenderFailure: LocalizedError {
    case image, recipe, render
    var errorDescription: String? {
        switch self {
        case .image: return "影像尺寸無效或裝置沒有足夠記憶體。"
        case .recipe: return "無法讀取編輯參數，請檢查裁切、曲線和遮色片設定。"
        case .render: return "無法完成照片顯影。"
        }
    }
}

private typealias Values = [String: Double]

private func getField(_ context: UnsafeMutableRawPointer?, _ key: UnsafePointer<CChar>?,
                      _ fallback: Double) -> Double {
    guard let context, let key else { return fallback }
    return context.assumingMemoryBound(to: Values.self).pointee[String(cString: key)] ?? fallback
}

private func putField(_ context: UnsafeMutableRawPointer?, _ key: UnsafePointer<CChar>?, _ value: Double) {
    guard let context, let key else { return }
    context.assumingMemoryBound(to: Values.self).pointee[String(cString: key)] = value
}

private final class Prepared {
    let handle: OpaquePointer
    private init(_ handle: OpaquePointer) { self.handle = handle }
    deinit { dd_release_recipe(handle) }

    static func make(_ recipe: Recipe, photo: OpaquePointer) throws -> Prepared {
        var values = recipe.values
        guard let ptr = withUnsafeMutablePointer(to: &values, { dd_recipe($0, getField) }) else {
            throw RenderFailure.recipe
        }
        let prepared = Prepared(ptr)
        for (channel, curve) in recipe.points.enumerated() where !curve.isEmpty {
            let xy = try packed(curve, limit: 16)
            guard channel < 5, dd_curve(ptr, Int32(channel), xy, Int32(curve.count)) != 0 else {
                throw RenderFailure.recipe
            }
        }
        for g in recipe.guides {
            guard g.count == 2, g[0].count == 2, g[1].count == 2,
                  dd_guide(ptr, g[0][0], g[0][1], g[1][0], g[1][1]) != 0 else {
                throw RenderFailure.recipe
            }
        }
        func add(_ mask: BrushMask, child: Bool) throws {
            var values = mask.values
            let xy = try packed(mask.path, limit: 512)
            let valid = withUnsafeMutablePointer(to: &values) {
                dd_mask(photo, ptr, child ? 1 : 0, $0, getField, xy, Int32(mask.path.count))
            }
            guard valid != 0, !child || mask.parts.isEmpty else { throw RenderFailure.recipe }
        }
        for mask in recipe.masks {
            try add(mask, child: false)
            for part in mask.parts { try add(part, child: true) }
        }
        return prepared
    }

    private static func packed(_ points: [[Double]], limit: Int) throws -> [Float] {
        guard points.count <= limit, points.allSatisfy({ $0.count == 2 }) else {
            throw RenderFailure.recipe
        }
        return points.flatMap { [Float($0[0]), Float($0[1])] }
    }
}

// Load all rows on the decoder queue before sharing the image. The C++ source
// and prepared settings then stay immutable during simultaneous reads.
final class Engine: @unchecked Sendable {
    let width: Int
    let height: Int
    private let photo: OpaquePointer
    private let lock = NSLock()
    private var cached: (Recipe, Prepared)?

    init(width: Int, height: Int) throws {
        guard let w = Int32(exactly: width), let h = Int32(exactly: height),
              let p = dd_photo(w, h) else { throw RenderFailure.image }
        self.width = width
        self.height = height
        photo = p
    }

    deinit { dd_release_photo(photo) }

    func load(_ rgba: UnsafePointer<Float>, row: Int, count: Int) {
        precondition(row >= 0 && count > 0 && count <= height && row <= height-count)
        _ = dd_load(photo, rgba, Int32(row), Int32(count))
    }

    // Export requests many consecutive row groups from the same recipe.
    // Keep one prepared copy and let an in-flight render retain its own.
    private func withSettings<T>(_ recipe: Recipe, _ body: (OpaquePointer) throws -> T) throws -> T {
        let prepared: Prepared = try lock.withLock {
            if let cached, cached.0 == recipe { return cached.1 }
            let new = try Prepared.make(recipe, photo: photo)
            cached = (recipe, new)
            return new
        }
        return try withExtendedLifetime(prepared) { try body(prepared.handle) }
    }

    private func dimensions(_ settings: OpaquePointer) throws -> (Int, Int) {
        var w: Int32 = 0, h: Int32 = 0
        guard dd_size(photo, settings, &w, &h) != 0 else { throw RenderFailure.recipe }
        return (Int(w), Int(h))
    }

    func size(_ recipe: Recipe) -> (Int, Int) {
        (try? withSettings(recipe, dimensions)) ?? (0, 0)
    }

    func preview(_ recipe: Recipe) throws -> CGImage {
        try withSettings(recipe) { settings in
            let (w, h) = try dimensions(settings)
            let bitmap = CGImageAlphaInfo.noneSkipLast.rawValue | CGBitmapInfo.byteOrder32Big.rawValue
            guard let color = CGColorSpace(name: CGColorSpace.sRGB),
                  let context = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8,
                                          bytesPerRow: w*4, space: color, bitmapInfo: bitmap),
                  let pixels = context.data?.assumingMemoryBound(to: UInt8.self) else {
                throw RenderFailure.image
            }
            for y in stride(from: 0, to: h, by: 16) {
                try Task.checkCancellation()
                guard dd_preview(photo, settings, Int32(y), Int32(min(16, h-y)), pixels + 4*w*y) != 0 else {
                    throw RenderFailure.render
                }
            }
            guard let image = context.makeImage() else { throw RenderFailure.image }
            return image
        }
    }

    func rows(_ recipe: Recipe, start: Int, count: Int, hdr: Bool,
              into output: UnsafeMutablePointer<Float>) throws {
        try withSettings(recipe) { settings in
            guard let start = Int32(exactly: start), let count = Int32(exactly: count),
                  dd_rows(photo, settings, start, count, hdr ? 1 : 0, output) != 0 else {
                throw RenderFailure.render
            }
        }
    }

    func adjusted(_ recipe: Recipe, action: String, amount: Double = 100, x: Double = 0.5,
                  y: Double = 0.5) -> Recipe {
        (try? withSettings(recipe) { settings -> Recipe in
            var result = recipe
            let success = withUnsafeMutablePointer(to: &result.values) {
                dd_adjust(photo, settings, action, amount, x, y, $0, putField)
            }
            return success != 0 ? result : recipe
        }) ?? recipe
    }

    private func position(_ recipe: Recipe, x: Double, y: Double, toOutput: Bool) -> [Double] {
        (try? withSettings(recipe) { settings -> [Double] in
            var u = x, v = y
            guard dd_position(photo, settings, toOutput ? 1 : 0, x, y, &u, &v) != 0 else { return [x,y] }
            return [u,v]
        }) ?? [x,y]
    }

    func source(_ recipe: Recipe, x: Double, y: Double) -> [Double] {
        position(recipe, x: x, y: y, toOutput: false)
    }

    func output(_ recipe: Recipe, x: Double, y: Double) -> [Double] {
        position(recipe, x: x, y: y, toOutput: true)
    }

    func sample(x: Double, y: Double) -> [Double] {
        var rgb = [Float](repeating: 0, count: 3)
        guard dd_sample(photo, x, y, &rgb) != 0 else { return [] }
        return rgb.map { Double($0) }
    }

    func band(_ recipe: Recipe, x: Double, y: Double) -> Int {
        (try? withSettings(recipe) { Int(dd_band(photo, $0, x, y)) }) ?? -1
    }
}
