import Foundation
import CoreGraphics
import CoreImage
import ImageIO
import UniformTypeIdentifiers
#if canImport(os.proc)
import os.proc
#else
import os
#endif

enum PhotoIO {
    static let linear = CGColorSpace(name: CGColorSpace.extendedLinearSRGB)!
    static let floatInfo = CGBitmapInfo.byteOrder32Little.rawValue | CGBitmapInfo.floatComponents.rawValue |
        CGImageAlphaInfo.premultipliedLast.rawValue
    private static let context = CIContext(options: [
        .useSoftwareRenderer: true, .cacheIntermediates: false, .workingColorSpace: linear,
        .workingFormat: NSNumber(value: CIFormat.RGBAf.rawValue)
    ])
    private static let rawExtensions = Set("3fr arw cr2 cr3 crw dcr dng erf fff iiq kdc mef mos mrw nef nrw orf pef raf raw rw2 rwl sr2 srf srw x3f".split(separator: " ").map(String.init))

    static func source(_ url: URL) -> CGImageSource? {
        CGImageSourceCreateWithURL(url as CFURL, [kCGImageSourceShouldCache: false] as CFDictionary)
    }
    static func properties(_ source: CGImageSource) -> [CFString: Any] {
        CGImageSourceCopyPropertiesAtIndex(source, 0, [kCGImageSourceShouldCache: false] as CFDictionary)
            as? [CFString: Any] ?? [:]
    }

    static func info(_ url: URL) -> String {
        guard let source = source(url) else { return url.pathExtension.uppercased() }
        let p = properties(source)
        let tiff = p[kCGImagePropertyTIFFDictionary] as? [CFString: Any]
        let exif = p[kCGImagePropertyExifDictionary] as? [CFString: Any]
        var fields = [url.pathExtension.uppercased()]
        if let w = p[kCGImagePropertyPixelWidth] as? Int, let h = p[kCGImagePropertyPixelHeight] as? Int {
            let rotated = (p[kCGImagePropertyOrientation] as? Int ?? 1) >= 5
            fields.append("\(rotated ? h : w) × \(rotated ? w : h)")
        }
        if let model = tiff?[kCGImagePropertyTIFFModel] as? String { fields.append(model) }
        if let lens = exif?[kCGImagePropertyExifLensModel] as? String { fields.append(lens) }
        if let mm = exif?[kCGImagePropertyExifFocalLength] as? NSNumber { fields.append("\(mm) mm") }
        if let f = exif?[kCGImagePropertyExifFNumber] as? NSNumber { fields.append("ƒ/\(f)") }
        if let t = (exif?[kCGImagePropertyExifExposureTime] as? NSNumber)?.doubleValue, t > 0 {
            fields.append(t < 0.5 ? String(format: "1/%.0f s", 1 / t) : String(format: "%.2g s", t))
        }
        if let iso = (exif?[kCGImagePropertyExifISOSpeedRatings] as? [NSNumber])?.first { fields.append("ISO \(iso)") }
        if let date = exif?[kCGImagePropertyExifDateTimeOriginal] as? String { fields.append(date) }
        return fields.joined(separator: "  ·  ")
    }

    private static func checkSize(_ w: Int, _ h: Int, full: Bool) throws {
        guard w > 0, h > 0, w <= 65535, h <= 65535, w*h <= 120_000_000 else {
            throw PhotoIOError("影像尺寸無效或超過 1.2 億像素。")
        }
        // os/proc.h exposes this for iOS processes, not native macOS.
        #if os(iOS) && !targetEnvironment(macCatalyst)
        let available = os_proc_available_memory()
        if full && available > 0 && w*h*20 + 48*1024*1024 > available {
            throw PhotoIOError("裝置可用記憶體不足，請關閉其他 App 再試。")
        }
        #endif
    }

    private static func decode(_ url: URL, limit: Int) throws -> CIImage {
        let source = source(url)
        let type = source.flatMap { CGImageSourceGetType($0) }.flatMap { UTType($0 as String) }
        let ext = url.pathExtension.lowercased()
        if type?.conforms(to: .rawImage) == true || rawExtensions.contains(ext) {
            guard let raw = CIRAWFilter(imageURL: url) else {
                throw PhotoIOError("此 iPadOS 版本無法顯影這款相機的 RAW。")
            }
            let size = raw.nativeSize
            guard size.width.isFinite, size.height.isFinite, max(size.width, size.height) <= 65535,
                  min(size.width, size.height) >= 1 else { throw PhotoIOError("RAW 尺寸無效。") }
            try checkSize(Int(size.width), Int(size.height), full: limit == 0)
            raw.boostAmount = 0
            raw.boostShadowAmount = 0
            raw.isGamutMappingEnabled = false
            if limit > 0 { raw.scaleFactor = min(1, Float(limit) / Float(max(size.width, size.height))) }
            guard let image = raw.outputImage else { throw PhotoIOError("無法解碼 RAW 像素。") }
            // CIRAWFilter already honours the camera orientation and as-shot white balance.
            return image
        }
        guard let source, CGImageSourceGetCount(source) > 0 else { throw PhotoIOError("檔案不是可讀取的相片。") }
        let p = properties(source)
        let width = p[kCGImagePropertyPixelWidth] as? Int ?? 0
        let height = p[kCGImagePropertyPixelHeight] as? Int ?? 0
        try checkSize(width, height, full: limit == 0)
        var options = [kCGImageSourceShouldCache: false, kCGImageSourceShouldAllowFloat: true] as [CFString: Any]
        if limit > 0, max(width, height) > limit, (p[kCGImagePropertyDepth] as? Int ?? 8) <= 8 {
            options[kCGImageSourceCreateThumbnailFromImageAlways] = true
            options[kCGImageSourceCreateThumbnailWithTransform] = true
            options[kCGImageSourceThumbnailMaxPixelSize] = limit
            if let bitmap = CGImageSourceCreateThumbnailAtIndex(source, 0, options as CFDictionary) {
                return CIImage(cgImage: bitmap)
            }
        }
        guard let image = CGImageSourceCreateImageAtIndex(source, 0, options as CFDictionary) else {
            throw PhotoIOError("相片解碼失敗，請確認檔案完整。")
        }
        let orientation = (p[kCGImagePropertyOrientation] as? NSNumber)?.int32Value ?? 1
        return CIImage(cgImage: image).oriented(forExifOrientation: orientation)
    }

    static func load(_ url: URL, limit: Int) throws -> Engine {
        try Task.checkCancellation()
        var image = try decode(url, limit: limit)
        let rect = image.extent
        guard !rect.isInfinite, !rect.isEmpty, max(rect.width, rect.height) <= 65535 else {
            throw PhotoIOError("相片的影像範圍無效。")
        }
        let scale = limit > 0 ? min(1, CGFloat(limit) / max(rect.width, rect.height)) : 1
        let w = max(1, Int((rect.width * scale).rounded()))
        let h = max(1, Int((rect.height * scale).rounded()))
        try checkSize(w, h, full: limit == 0)
        if rect.origin != .zero { image = image.transformed(by: .init(translationX: -rect.minX, y: -rect.minY)) }
        if scale < 1 {
            image = image.transformed(by: .init(scaleX: CGFloat(w)/rect.width, y: CGFloat(h)/rect.height),
                                      highQualityDownsample: true)
        }
        let engine = try Engine(width: w, height: h)
        let block = min(h, max(16, min(256, 1_048_576 / w)))
        var buffer = [Float](repeating: 0, count: block * w * 4)
        // Core Image uses a lower-left origin. Each CGImage strip has top-first
        // scanlines, matching the shared engine even for the final short strip.
        for start in stride(from: 0, to: h, by: block) {
            try Task.checkCancellation()
            let count = min(block, h - start)
            try autoreleasepool {
                let band = CGRect(x: 0, y: h-start-count, width: w, height: count)
                guard let pixels = context.createCGImage(image, from: band, format: .RGBAf, colorSpace: linear, deferred: false)
                else { throw PhotoIOError("無法顯影相片，請確認格式與裝置可用記憶體。") }
                try buffer.withUnsafeMutableBufferPointer { target in
                    guard let dst = target.baseAddress,
                          let canvas = CGContext(data: dst, width: w, height: count, bitsPerComponent: 32,
                                                 bytesPerRow: w*16, space: linear, bitmapInfo: floatInfo)
                    else { throw PhotoIOError("無法建立高精度顯影緩衝區。") }
                    let bounds = CGRect(x: 0, y: 0, width: w, height: count)
                    canvas.setFillColor(gray: 1, alpha: 1)
                    canvas.fill(bounds)
                    canvas.draw(pixels, in: bounds)
                    engine.load(dst, row: start, count: count)
                }
            }
        }
        return engine
    }
}
