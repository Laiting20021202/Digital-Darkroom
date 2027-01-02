#if targetEnvironment(simulator)
import Foundation
import CoreGraphics
import ImageIO
import UniformTypeIdentifiers

// Simulator-only smoke test. This path needs neither photo library access nor
// external fixtures. The CI runner polls the atomically published report.
@MainActor enum CheckApp {
    private static let width = 373, height = 277
    private static var started = false

    static func run(_ active: Studio) async {
        guard !started else { return }
        started = true
        let fs = FileManager.default
        let documents = fs.urls(for: .documentDirectory, in: .userDomainMask)[0]
        let report = documents.appendingPathComponent("check.txt")
        let temp = fs.temporaryDirectory.appendingPathComponent(UUID().uuidString, isDirectory: true)
        defer { try? fs.removeItem(at: temp) }
        var phase = "prepare"
        let result: String
        do {
            try fs.createDirectory(at: documents, withIntermediateDirectories: true)
            try fs.createDirectory(at: temp, withIntermediateDirectories: true)
            let png = temp.appendingPathComponent("Orientation.png")
            phase = "PNG fixture"
            try fixture(png)
            let original = try Data(contentsOf: png)
            phase = "full-size source and preview orientation"
            let engine = try PhotoIO.load(png, limit: 0)
            try require(engine.width == width && engine.height == height, "source dimensions")
            try orientation(engine)
            let small = try PhotoIO.load(png, limit: 160)
            try require(small.width == 160 && small.height < 160, "thumbnail dimensions")
            try orientation(small)

            phase = "profile and local brush"
            let neutral = Recipe()
            var film = neutral
            film["look"] = 4
            film["look_amount"] = 100
            let baseline = try bytes(engine.preview(neutral))
            let profiled = try bytes(engine.preview(film))
            try require(baseline != profiled, "Portra 400 did not change pixels")
            film["film_print"] = 1
            film["film_stock"] = 1
            film["paper_ev"] = -0.25
            let developed = try bytes(engine.preview(film))
            try require(profiled != developed, "Film Print did not change pixels")
            var brush = BrushMask()
            brush["kind"] = 2
            brush["radius"] = 0.12
            brush["exposure"] = -1.5
            brush.path = [[0.25, 0.25], [0.75, 0.25]]
            var local = film
            local.masks = [brush]
            let changed = try bytes(engine.preview(local))
            try require(changed != developed, "brush made no change")
            try require(changed.suffix(width * 4) == developed.suffix(width * 4), "brush bled into bottom row")

            phase = "catalog import"
            let studio = active.root.path.hasPrefix(fs.temporaryDirectory.path + "/") && active.catalog.photos.isEmpty
                ? active : Studio(root: temp.appendingPathComponent("TestCatalog", isDirectory: true))
            studio.add(files: [png])
            for _ in 0..<400 {
                if let message = studio.message { throw PhotoIOError(message) }
                if studio.busy.isEmpty && studio.image != nil { break }
                try await Task.sleep(for: .milliseconds(50))
            }
            try require(studio.catalog.photos.count == 1 && studio.photo != nil &&
                        studio.engine != nil && studio.image != nil, "catalog import timed out")
            phase = "edit history"
            let initial = studio.recipe
            studio.edit(film, separate: true)
            studio.edit(local, separate: true)
            studio.undo()
            try require(studio.recipe == film, "undo local edit")
            studio.undo()
            try require(studio.recipe == initial, "undo film")
            studio.redo()
            studio.redo()
            try require(studio.recipe == local, "redo local edit")
            studio.save()
            let saved = try Catalog.open(studio.root)
            try require(saved.photos.first?.recipe == local, "saved recipe")
            await studio.renderTask?.value
            if let message = studio.message { throw PhotoIOError(message) }
            guard let frame = studio.image else { throw PhotoIOError("empty UI preview") }
            let actual = try bytes(frame)
            try require(actual == changed, "UI preview differs from shared engine")

            var options = ExportSettings()
            var profiles = Set<Data>()
            for space in 0..<3 {
                phase = "JPEG ICC space \(space)"
                options.space = space
                let url = try PhotoIO.export(png, recipe: local, options: options, directory: temp, index: 1 + space)
                let image = try output(url, bits: 8, w: width, h: height)
                let file = try Data(contentsOf: url)
                guard file.range(of: Data("ICC_PROFILE\0".utf8)) != nil,
                      let icc = image.colorSpace?.copyICCData() else { throw PhotoIOError("missing JPEG ICC") }
                profiles.insert(icc as Data)
                try orientation(PhotoIO.load(url, limit: 0))
            }
            try require(profiles.count == 3, "expected three distinct destination profiles")
            phase = "TIFF16 with watermark, sharpening and reduction"
            options.format = .tiff
            options.maxEdge = 201
            options.sharpen = 2
            options.mark = 1
            options.text = "Digital Darkroom"
            let tiff = try PhotoIO.export(png, recipe: local, options: options, directory: temp, index: 4)
            _ = try output(tiff, bits: 16, w: 201, h: (height * 201 + width / 2) / width)
            phase = "HDR TIFF32"
            options = ExportSettings()
            options.format = .hdr
            options.compression = false
            var hdr = local
            hdr["hdr"] = 1
            hdr["exposure"] = 2
            let floating = try PhotoIO.export(png, recipe: hdr, options: options, directory: temp, index: 5)
            let image = try output(floating, bits: 32, w: width, h: height)
            try require(image.bitmapInfo.contains(.floatComponents), "expected floating-point TIFF")
            phase = "original and overwrite protection"
            options.format = .original
            let copy = try PhotoIO.export(png, recipe: local, options: options, directory: temp, index: 6)
            var rejected = false
            do { _ = try PhotoIO.export(png, recipe: local, options: options, directory: temp, index: 6) }
            catch { rejected = true }
            let duplicate = try Data(contentsOf: copy)
            let source = try Data(contentsOf: png)
            try require(rejected && duplicate == original && source == original, "original or duplicate protection")
            result = "DDCHECK PASS PNG orientation, film, brush, catalog, undo/redo, JPEG 3 ICC, TIFF16, TIFF32, original"
        } catch {
            result = "DDCHECK FAIL \(phase) — \(error.localizedDescription)"
        }
        print(result)
        do { try Data((result + "\n").utf8).write(to: report, options: .atomic) }
        catch { print("DDCHECK FAIL report write: \(error)") }
    }

    private static func require(_ ok: Bool, _ detail: String) throws {
        if !ok { throw PhotoIOError(detail) }
    }

    private static func bytes(_ image: CGImage) throws -> Data {
        guard let data = image.dataProvider?.data else { throw PhotoIOError("missing bitmap data") }
        return data as Data
    }

    private static func orientation(_ engine: Engine) throws {
        let top = engine.sample(x: 0.5, y: 0.12)
        let bottom = engine.sample(x: 0.5, y: 0.96)
        try require(top.count == 3 && bottom.count == 3 && top[0] > top[2] && bottom[2] > bottom[0],
                    "expected red above blue, got \(top) / \(bottom)")
    }

    private static func output(_ url: URL, bits: Int, w: Int, h: Int) throws -> CGImage {
        let settings = [kCGImageSourceShouldAllowFloat: true, kCGImageSourceShouldCacheImmediately: true]
        guard let source = PhotoIO.source(url),
              let image = CGImageSourceCreateImageAtIndex(source, 0, settings as CFDictionary) else {
            throw PhotoIOError("ImageIO cannot read \(url.lastPathComponent)")
        }
        try require(image.width == w && image.height == h, "unexpected output size \(image.width) × \(image.height)")
        try require(image.bitsPerComponent == bits, "expected \(bits) bits, got \(image.bitsPerComponent)")
        try require(PhotoIO.properties(source)[kCGImagePropertyGPSDictionary] == nil, "unexpected GPS")
        return image
    }

    private static func fixture(_ url: URL) throws {
        var data = Data()
        for y in 0..<height {
            let p: [UInt8] = y < height/2 ? [194, 72, 33, 255] : [30, 86, 182, 255]
            for _ in 0..<width { data.append(contentsOf: p) }
        }
        guard let provider = CGDataProvider(data: data as CFData), let space = CGColorSpace(name: CGColorSpace.sRGB),
              let image = CGImage(width: width, height: height, bitsPerComponent: 8, bitsPerPixel: 32,
                                  bytesPerRow: width*4, space: space,
                                  bitmapInfo: CGBitmapInfo(rawValue: CGImageAlphaInfo.premultipliedLast.rawValue),
                                  provider: provider, decode: nil, shouldInterpolate: false, intent: .defaultIntent),
              let dest = CGImageDestinationCreateWithURL(url as CFURL, UTType.png.identifier as CFString, 1, nil)
        else { throw PhotoIOError("could not create PNG") }
        CGImageDestinationAddImage(dest, image, nil)
        try require(CGImageDestinationFinalize(dest), "PNG write failed")
    }
}
#endif
