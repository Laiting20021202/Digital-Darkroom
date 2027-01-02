import CoreGraphics
import CoreText
import Compression
import Foundation
import ImageIO
import UniformTypeIdentifiers
import DarkroomCore

extension PhotoIO {
    static func export(_ url: URL, recipe: Recipe, options: ExportSettings, directory: URL, index: Int) throws -> URL {
        let target = try options.outputURL(url, in: directory, index: index)
        let scratch = directory.appendingPathComponent(".\(UUID().uuidString).pixels")
        let pending = directory.appendingPathComponent(".\(UUID().uuidString).output")
        let files = FileManager.default
        defer { try? files.removeItem(at: scratch); try? files.removeItem(at: pending) }
        try Task.checkCancellation()
        if options.format == .original {
            try files.copyItem(at: url, to: pending)
        } else {
            let names = [CGColorSpace.sRGB, CGColorSpace.displayP3, CGColorSpace.adobeRGB1998]
            guard names.indices.contains(options.space), let base = CGColorSpace(name: names[options.space]),
                  let space = options.format == .hdr ? CGColorSpaceCreateLinearized(base) : base,
                  let profile = space.copyICCData() else { throw PhotoIOError("無法建立輸出色域。") }
            let properties = source(url).map { self.properties($0) } ?? [:]
            let tags = PrintMetadata(properties, options)
            let jpeg = options.format == .jpeg
            let size = try autoreleasepool {
                let photo = try load(url, limit: 0)
                let size = try PrintRows(photo.size(recipe), limit: options.maxEdge)
                let path = jpeg ? scratch : pending
                try Data().write(to: path, options: .withoutOverwriting)
                let file = try FileHandle(forWritingTo: path)
                defer { try? file.close() }
                var tiff = jpeg ? nil : try PrintTIFF(handle: file)
                let mark = try PrintMark(size, options)
                let bits = options.format.bits
                let ceiling = bits == 32 ? Float(exp2(recipe["headroom"])) : 1
                let rowBytes = size.width * 3 * bits / 8
                var strip = Data(count: rowBytes * PrintTIFF.rows)
                try size.forEach(sharpen: options.sharpen, read: { start, n, buffer in
                    try photo.rows(recipe, start: start, count: n, hdr: bits == 32, into: buffer)
                }, write: { y, row in
                    mark?.blend(y, &row)
                    let band = y % PrintTIFF.rows
                    let ok = strip.withUnsafeMutableBytes { (dst: UnsafeMutableRawBufferPointer) in
                        row.withUnsafeBytes { src in
                            dd_encode(src.bindMemory(to: Float.self).baseAddress, Int32(size.width),
                                      Int32(options.space), ceiling, Int32(bits), dst.baseAddress! + band * rowBytes)
                        }
                    }
                    guard ok != 0 else { throw PhotoIOError("無法轉換輸出色彩。") }
                    if band + 1 == PrintTIFF.rows || y + 1 == size.height {
                        let payload = strip.prefix((band+1) * rowBytes)
                        if jpeg { try file.write(contentsOf: payload) }
                        else { try tiff?.strip(options.compression ? try deflate(payload) : payload) }
                    }
                })
                try tiff?.finish(size, bits: UInt16(bits), compressed: options.compression, profile: profile as Data,
                                 tags: tags.main, capture: tags.exif, gps: tags.gps)
                try file.synchronize()
                return size
            }
            if jpeg {
                // Encode from the staged scanlines only after releasing the full linear input.
                let encoded = directory.appendingPathComponent(".\(UUID().uuidString).jpeg")
                defer { try? files.removeItem(at: encoded) }
                guard let data = CGDataProvider(url: scratch as CFURL),
                      let rgb = CGImage(width: size.width, height: size.height, bitsPerComponent: 8, bitsPerPixel: 24,
                                        bytesPerRow: size.width * 3, space: space, bitmapInfo: CGBitmapInfo(rawValue: 0),
                                        provider: data, decode: nil, shouldInterpolate: false, intent: .relativeColorimetric),
                      let out = CGImageDestinationCreateWithURL(encoded as CFURL, UTType.jpeg.identifier as CFString, 1, nil)
                else { throw PhotoIOError("無法建立 JPEG 檔案。") }
                var properties = tags.jpeg
                properties[kCGImageDestinationLossyCompressionQuality] = max(0.01, min(1, options.quality/100))
                CGImageDestinationAddImage(out, rgb, properties as CFDictionary)
                guard CGImageDestinationFinalize(out) else { throw PhotoIOError("JPEG 寫入失敗，請確認剩餘儲存空間。") }
                try PrintJPEG.embed(profile as Data, from: encoded, to: pending)
            }
        }
        try Task.checkCancellation()
        try files.moveItem(at: pending, to: target)
        return target
    }

    // TIFF compression tag 8 requires RFC 1950. Compression supplies RFC 1951
    // raw DEFLATE, so write a zlib header and big-endian Adler-32 trailer.
    private static func deflate(_ data: Data) throws -> Data {
        let capacity = data.count + data.count/16 + 1024
        var encoded = Data(count: capacity + 6)
        let n = encoded.withUnsafeMutableBytes { (dst: UnsafeMutableRawBufferPointer) in
            data.withUnsafeBytes { (src: UnsafeRawBufferPointer) in
                compression_encode_buffer(dst.bindMemory(to: UInt8.self).baseAddress! + 2, capacity,
                                          src.bindMemory(to: UInt8.self).baseAddress!, data.count, nil, COMPRESSION_ZLIB)
            }
        }
        guard n > 0 else { throw PhotoIOError("TIFF 壓縮失敗，請關閉壓縮再試。") }
        encoded[0] = 0x78
        encoded[1] = 0x5e
        encoded.count = n + 2
        var a: UInt32 = 1, b: UInt32 = 0
        data.withUnsafeBytes { (src: UnsafeRawBufferPointer) in
            for block in stride(from: 0, to: src.count, by: 5552) {
                for k in block..<min(block + 5552, src.count) { a += UInt32(src[k]); b += a }
                a %= 65521
                b %= 65521
            }
        }
        withUnsafeBytes(of: ((b << 16) | a).bigEndian) { encoded.append(contentsOf: $0) }
        return encoded
    }
}

private struct PrintMark {
    let x: Int, y: Int, w: Int, h: Int
    let ink: [SIMD4<Float>]
    init?(_ size: PrintRows, _ o: ExportSettings) throws {
        guard o.mark != 0, o.opacity > 0 else { return nil }
        let width = CGFloat(size.width), height = CGFloat(size.height)
        var image: CGImage?, line: CTLine?, baseline: CGFloat = 0
        var natural: CGSize
        if o.mark == 2 {
            guard let png = o.logo, let source = CGImageSourceCreateWithData(png as CFData, nil),
                  let type = CGImageSourceGetType(source), type as String == UTType.png.identifier else {
                throw PhotoIOError("請先選擇 PNG 浮水印。")
            }
            let p = PhotoIO.properties(source)
            guard let iw = p[kCGImagePropertyPixelWidth] as? Int, let ih = p[kCGImagePropertyPixelHeight] as? Int,
                  iw > 0, ih > 0, iw <= 16_000_000 / ih, let logo = CGImageSourceCreateImageAtIndex(source, 0, nil)
            else { throw PhotoIOError("請選取 1600 萬像素以下的 PNG 浮水印。") }
            image = logo
            natural = CGSize(width: width * o.size/100, height: width * o.size/100 * CGFloat(ih)/CGFloat(iw))
        } else {
            guard !o.text.isEmpty, o.text.utf8.count <= 2048 else { throw PhotoIOError("請輸入較短的浮水印文字。") }
            let font = CTFontCreateWithName("HelveticaNeue-Bold" as CFString, max(2, min(width,height) * o.size/100), nil)
            let text = NSAttributedString(string: o.text, attributes: [
                NSAttributedString.Key(kCTFontAttributeName as String): font,
                NSAttributedString.Key(kCTForegroundColorAttributeName as String): CGColor(gray: 1, alpha: 1)
            ])
            let label = CTLineCreateWithAttributedString(text as CFAttributedString)
            line = label
            var ascent: CGFloat = 0
            let extent = CTLineGetTypographicBounds(label, &ascent, &baseline, nil)
            natural = CGSize(width: ceil(extent) + 2, height: ceil(ascent + baseline) + 2)
        }
        let scale = min(1, width / natural.width, height / natural.height)
        let mw = max(1, Int((natural.width * scale).rounded()))
        let mh = max(1, Int((natural.height * scale).rounded()))
        guard mw*mh <= 8_000_000 else { throw PhotoIOError("浮水印過大，請調低比例。") }
        func position(_ edge: Int, _ extent: Int, _ align: Int, _ offset: Double) -> Int {
            let gap = min(edge - extent, max(0, Int((Double(edge) * offset/100).rounded())))
            return align == 0 ? gap : align == 1 ? (edge - extent)/2 : edge - extent - gap
        }
        x = position(size.width, mw, o.anchor%3, o.horizontal)
        y = position(size.height, mh, o.anchor/3, o.vertical)
        w = mw; h = mh
        var pixels = [SIMD4<Float>](repeating: .zero, count: mw*mh)
        try pixels.withUnsafeMutableBytes { raw in
            guard let ctx = CGContext(data: raw.baseAddress, width: mw, height: mh, bitsPerComponent: 32,
                                      bytesPerRow: mw*16, space: PhotoIO.linear, bitmapInfo: PhotoIO.floatInfo)
            else { throw PhotoIOError("無法建立浮水印。") }
            ctx.setAlpha(o.opacity/100)
            if let image { ctx.draw(image, in: CGRect(x: 0, y: 0, width: mw, height: mh)) }
            if let line {
                ctx.scaleBy(x: scale, y: scale)
                ctx.textPosition = CGPoint(x: 1, y: baseline + 1)
                CTLineDraw(line, ctx)
            }
        }
        ink = pixels
    }
    func blend(_ row: Int, _ pixels: inout PrintRows.Row) {
        guard row >= y && row < y+h else { return }
        for i in 0..<w {
            let c = ink[(row-y)*w+i]
            pixels[x+i] = pixels[x+i] * (1 - c.w) + c
        }
    }
}

// Only the selected fields cross into a new image. Never hand ImageIO the
// entire source dictionary, which may contain a thumbnail, GPS or MakerNotes.
private struct PrintMetadata {
    var main = PrintIFD(), exif = PrintIFD(), gps = PrintIFD()
    var jpeg: [CFString: Any] = [:]
    init(_ source: [CFString: Any], _ options: ExportSettings) {
        typealias Tags = [CFString: Any]
        let t = source[kCGImagePropertyTIFFDictionary] as? Tags ?? [:]
        let e = source[kCGImagePropertyExifDictionary] as? Tags ?? [:]
        let g = source[kCGImagePropertyGPSDictionary] as? Tags ?? [:]
        var photo = Tags(), camera = Tags()
        if options.copyright {
            photo[kCGImagePropertyTIFFCopyright] = t[kCGImagePropertyTIFFCopyright]
            main.string(33432, t[kCGImagePropertyTIFFCopyright] as? String)
        }
        if options.description {
            photo[kCGImagePropertyTIFFImageDescription] = t[kCGImagePropertyTIFFImageDescription]
            main.string(270, t[kCGImagePropertyTIFFImageDescription] as? String)
        }
        if options.capture {
            for key in [kCGImagePropertyTIFFMake, kCGImagePropertyTIFFModel, kCGImagePropertyTIFFDateTime] {
                photo[key] = t[key]
            }
            for key in [kCGImagePropertyExifLensModel, kCGImagePropertyExifDateTimeOriginal, kCGImagePropertyExifISOSpeedRatings,
                        kCGImagePropertyExifFNumber, kCGImagePropertyExifFocalLength, kCGImagePropertyExifExposureTime] {
                camera[key] = e[key]
            }
            main.string(271, t[kCGImagePropertyTIFFMake] as? String)
            main.string(272, t[kCGImagePropertyTIFFModel] as? String)
            main.string(306, t[kCGImagePropertyTIFFDateTime] as? String)
            exif.string(36867, e[kCGImagePropertyExifDateTimeOriginal] as? String)
            exif.string(42036, e[kCGImagePropertyExifLensModel] as? String)
            if let iso = (e[kCGImagePropertyExifISOSpeedRatings] as? [NSNumber])?.first {
                exif.shorts(34855, UInt16(clamping: iso.intValue))
            }
            if let n = e[kCGImagePropertyExifFNumber] as? NSNumber { exif.numbers(33437, [n.doubleValue]) }
            if let n = e[kCGImagePropertyExifFocalLength] as? NSNumber { exif.numbers(37386, [n.doubleValue]) }
            if let n = e[kCGImagePropertyExifExposureTime] as? NSNumber { exif.numbers(33434, [n.doubleValue]) }
        }
        if !photo.isEmpty { jpeg[kCGImagePropertyTIFFDictionary] = photo }
        if !camera.isEmpty { jpeg[kCGImagePropertyExifDictionary] = camera }
        if options.location, let lat = (g[kCGImagePropertyGPSLatitude] as? NSNumber)?.doubleValue,
           let lon = (g[kCGImagePropertyGPSLongitude] as? NSNumber)?.doubleValue, abs(lat) <= 90, abs(lon) <= 180 {
            let ns = lat < 0 || (g[kCGImagePropertyGPSLatitudeRef] as? String) == "S" ? "S" : "N"
            let ew = lon < 0 || (g[kCGImagePropertyGPSLongitudeRef] as? String) == "W" ? "W" : "E"
            jpeg[kCGImagePropertyGPSDictionary] = [kCGImagePropertyGPSLatitude: abs(lat), kCGImagePropertyGPSLatitudeRef: ns,
                                                  kCGImagePropertyGPSLongitude: abs(lon), kCGImagePropertyGPSLongitudeRef: ew] as Tags
            func dms(_ value: Double) -> [Double] {
                let degrees = floor(abs(value))
                let m = (abs(value)-degrees)*60
                return [degrees, floor(m), (m-floor(m))*60]
            }
            gps.add(0, type: 1, count: 4, bytes: Data([2,3,0,0]))
            gps.string(1, ns); gps.numbers(2, dms(lat))
            gps.string(3, ew); gps.numbers(4, dms(lon))
        }
    }
}
