import Foundation

struct PhotoIOError: LocalizedError {
    let message: String
    init(_ message: String) { self.message = message }
    var errorDescription: String? { message }
}

struct ExportSettings: Equatable, Sendable {
    enum Format: String, CaseIterable, Sendable {
        case jpeg = "JPEG", tiff = "TIFF 16", hdr = "HDR TIFF 32", original = "原始檔複本"
        var bits: Int { self == .hdr ? 32 : self == .tiff ? 16 : 8 }
    }
    var format = Format.jpeg
    var space = 0
    var quality = 95.0
    var maxEdge = 0
    var compression = true
    var sharpen = 0
    var prefix = ""
    var capture = false
    var copyright = false
    var description = false
    var location = false
    var mark = 0
    var text = ""
    var logo: Data?
    var anchor = 8
    var size = 5.0
    var opacity = 70.0
    var horizontal = 3.0
    var vertical = 3.0

    func outputURL(_ source: URL, in directory: URL, index: Int) throws -> URL {
        let name = prefix.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !name.contains("/"), !name.contains(":"), !name.contains("\0"),
              name.utf8.count <= 180, index >= 1 else {
            throw PhotoIOError("請縮短檔名前綴，並移除斜線及冒號。")
        }
        let ext = format == .original ? source.pathExtension : format == .jpeg ? "jpg" : "tif"
        let stem = name.isEmpty ? source.deletingPathExtension().lastPathComponent : name
        let number = String(format: "%03ld", index)
        let output = directory.appendingPathComponent(stem + "-" + number).appendingPathExtension(ext)
        guard output.lastPathComponent.utf8.count <= 255 else { throw PhotoIOError("請改用較短的檔名前綴。") }
        guard !FileManager.default.fileExists(atPath: output.path) else {
            throw PhotoIOError("目的地已有同名檔案，請改用其他檔名前綴。")
        }
        return output
    }
}

// Match the desktop's linear-light area reduction. A source row may straddle
// two output rows. Keep only that row, the current sum and the sharpening halo.
struct PrintRows {
    typealias Pixel = SIMD4<Float>
    typealias Row = [Pixel]
    let sourceWidth: Int, sourceHeight: Int, width: Int, height: Int

    init(_ source: (Int, Int), limit: Int) throws {
        let (w, h) = source
        guard w > 0, h > 0, w <= 65535, h <= 65535, w*h <= 120_000_000,
              (0...65535).contains(limit) else { throw PhotoIOError("匯出影像尺寸超出範圍。") }
        sourceWidth = w
        sourceHeight = h
        let edge = max(w, h)
        let scaled = limit > 0 ? min(limit, edge) : edge
        width = max(1, (w * scaled + edge/2) / edge)
        height = max(1, (h * scaled + edge/2) / edge)
    }

    func forEach(sharpen: Int, read: (Int, Int, UnsafeMutablePointer<Float>) throws -> Void,
                 write: (Int, inout Row) throws -> Void) throws {
        let block = min(48, sourceHeight)
        var pixels = Row(repeating: .zero, count: block * sourceWidth)
        var scan = Row(repeating: .zero, count: width)
        var last = -1, prior = [Pixel](), current = [Pixel]()
        var adjusted = Row(repeating: .zero, count: width)
        func emit(_ y: Int, _ next: Row) throws {
            for x in 0..<width {
                let sides = current[max(0, x-1)] + current[min(width-1, x+1)]
                let delta = current[x] - (prior[x] + next[x] + sides) * 0.25
                let divisor = Pixel(abs(delta.x), abs(delta.y), abs(delta.z), 0) * 5 + 1
                adjusted[x] = current[x] + delta * (0.23 * Float(sharpen)) / divisor
            }
            try write(y, &adjusted)
        }
        var result = Row(repeating: .zero, count: width)
        for y in 0..<height {
            let start = y * sourceHeight, end = start + sourceHeight
            for sy in (start / height)...((end - 1) / height) {
                if sy != last {
                    if sy % block == 0 {
                        try Task.checkCancellation()
                        try pixels.withUnsafeMutableBytes {
                            try read(sy, min(block, sourceHeight-sy), $0.bindMemory(to: Float.self).baseAddress!)
                        }
                    }
                    let offset = (sy % block) * sourceWidth
                    if width == sourceWidth {
                        scan.replaceSubrange(0..<width, with: pixels[offset..<(offset+width)])
                    } else {
                        for x in 0..<width {
                            let left = x * sourceWidth, right = left + sourceWidth
                            var pixel = Pixel.zero
                            for sx in (left / width)...((right - 1) / width) {
                                let span = min(right, (sx+1)*width) - max(left, sx*width)
                                pixel += pixels[offset+sx] * Float(span)
                            }
                            scan[x] = pixel / Float(sourceWidth)
                        }
                    }
                    last = sy
                }
                let span = min(end, (sy+1)*height) - max(start, sy*height)
                let weight = Float(span) / Float(sourceHeight)
                if sy == start / height {
                    if span == sourceHeight { result = scan }
                    else { for x in 0..<width { result[x] = scan[x] * weight } }
                } else { for x in 0..<width { result[x] += scan[x] * weight } }
            }
            if sharpen == 0 { try write(y, &result) }
            else {
                if y > 0 { try emit(y-1, result) }
                prior = y == 0 ? result : current
                current = result
            }
        }
        if sharpen > 0 { try emit(height-1, current) }
    }
}

// Classic TIFF directory. Explicit SampleFormat=3 preserves values above 1 in
// float RGB output instead of allowing ImageIO to silently quantize the image.
struct PrintIFD {
    private var entries: [(UInt16, UInt16, UInt32, Data)] = []
    mutating func add(_ tag: UInt16, type: UInt16, count: Int, bytes: Data) {
        entries.append((tag, type, UInt32(count), bytes))
    }
    mutating func shorts(_ tag: UInt16, _ values: UInt16...) {
        add(tag, type: 3, count: values.count, bytes: values.withUnsafeBytes { Data($0) })
    }
    mutating func longs(_ tag: UInt16, _ values: [UInt32]) {
        add(tag, type: 4, count: values.count, bytes: values.withUnsafeBytes { Data($0) })
    }
    mutating func string(_ tag: UInt16, _ value: String?) {
        guard let value, !value.isEmpty, value.utf8.count < 8192, !value.contains("\0") else { return }
        let bytes = Data(value.utf8) + Data([0])
        add(tag, type: 2, count: bytes.count, bytes: bytes)
    }
    mutating func numbers(_ tag: UInt16, _ values: [Double]) {
        var parts = [UInt32]()
        for n in values {
            guard n.isFinite, n >= 0, n < 1_000_000 else { return }
            let scale = max(1, min(1_000_000, Double(UInt32.max) / max(1, n)).rounded(.down))
            parts += [UInt32((n * scale).rounded()), UInt32(scale)]
        }
        add(tag, type: 5, count: values.count, bytes: parts.withUnsafeBytes { Data($0) })
    }
    var isEmpty: Bool { entries.isEmpty }
    func data(offset: UInt32) -> Data {
        var header = Data(), extra = Data()
        let base = offset + UInt32(2 + entries.count*12 + 4)
        func put<T: FixedWidthInteger>(_ v: T) { withUnsafeBytes(of: v.littleEndian) { header.append(contentsOf: $0) } }
        put(UInt16(entries.count))
        for (tag, type, count, bytes) in entries.sorted(by: { $0.0 < $1.0 }) {
            put(tag); put(type); put(count)
            if bytes.count <= 4 {
                header += bytes + Data(count: 4 - bytes.count)
            } else {
                put(base + UInt32(extra.count))
                extra += bytes
                if extra.count % 2 != 0 { extra.append(0) }
            }
        }
        put(UInt32(0))
        return header + extra
    }
}

struct PrintTIFF {
    static let rows = 32
    private var offsets: [UInt32] = [], sizes: [UInt32] = []
    private var offset: UInt32 = 8
    private let handle: FileHandle
    init(handle: FileHandle) throws {
        self.handle = handle
        try handle.write(contentsOf: Data([0x49, 0x49, 42, 0, 0, 0, 0, 0]))
    }
    private mutating func append(_ data: Data) throws {
        guard data.count < Int(UInt32.max - offset) - 1 else { throw PhotoIOError("TIFF 檔案超出 4 GB。") }
        try handle.write(contentsOf: data)
        offset += UInt32(data.count)
        if offset % 2 != 0 { try handle.write(contentsOf: Data([0])); offset += 1 }
    }
    mutating func strip(_ data: Data) throws {
        offsets.append(offset)
        sizes.append(UInt32(data.count))
        try append(data)
    }
    mutating func finish(_ size: PrintRows, bits: UInt16, compressed: Bool, profile: Data,
                         tags: PrintIFD, capture: PrintIFD, gps: PrintIFD) throws {
        guard offsets.count == (size.height + Self.rows - 1)/Self.rows, !profile.isEmpty else {
            throw PhotoIOError("影像列或色彩描述檔不完整。")
        }
        var dir = tags
        dir.longs(256, [UInt32(size.width)])
        dir.longs(257, [UInt32(size.height)])
        dir.shorts(258, bits, bits, bits)
        dir.shorts(259, compressed ? 8 : 1)
        dir.shorts(262, 2)
        dir.longs(273, offsets)
        dir.shorts(274, 1)
        dir.shorts(277, 3)
        dir.longs(278, [UInt32(Self.rows)])
        dir.longs(279, sizes)
        dir.shorts(284, 1)
        let sample: UInt16 = bits == 32 ? 3 : 1
        dir.shorts(339, sample, sample, sample)
        dir.add(34675, type: 7, count: profile.count, bytes: profile)
        if !capture.isEmpty { dir.longs(34665, [offset]); try append(capture.data(offset: offset)) }
        if !gps.isEmpty { dir.longs(34853, [offset]); try append(gps.data(offset: offset)) }
        let first = offset.littleEndian
        try append(dir.data(offset: offset))
        try handle.seek(toOffset: 4)
        try handle.write(contentsOf: withUnsafeBytes(of: first) { Data($0) })
    }
}

// ImageIO can omit the profile for sRGB. Keep JFIF, EXIF, non-ICC APP2
// markers and the compressed scan byte-for-byte; replace only the ICC chunks.
enum PrintJPEG {
    static func embed(_ profile: Data, from source: URL, to destination: URL) throws {
        let signature = Data("ICC_PROFILE\0".utf8)
        let chunk = 65535 - 2 - signature.count - 2
        guard !profile.isEmpty, profile.count <= 255 * chunk else { throw PhotoIOError("JPEG 色彩描述檔大小無效。") }
        let parts = (profile.count + chunk - 1) / chunk
        let input = try FileHandle(forReadingFrom: source)
        defer { try? input.close() }
        let invalid = PhotoIOError("JPEG 檔案標記不完整。")
        func read(_ count: Int) throws -> Data {
            var bytes = Data()
            while bytes.count < count {
                guard let next = try input.read(upToCount: count - bytes.count), !next.isEmpty else { throw invalid }
                bytes.append(next)
            }
            return bytes
        }
        let soi = try read(2)
        guard soi == Data([0xff,0xd8]) else { throw invalid }
        try soi.write(to: destination, options: .withoutOverwriting)
        var complete = false
        defer { if !complete { try? FileManager.default.removeItem(at: destination) } }
        let output = try FileHandle(forWritingTo: destination)
        defer { try? output.close() }
        try output.seekToEnd()
        var inserted = false
        while true {
            try Task.checkCancellation()
            guard try read(1)[0] == 0xff else { throw invalid }
            var code = try read(1)[0]
            while code == 0xff {
                try output.write(contentsOf: Data([0xff]))
                code = try read(1)[0]
            }
            guard code != 0, !(0xd0...0xd9).contains(code), code != 1 else { throw invalid }
            let length = try read(2)
            let n = Int(length[0]) * 256 + Int(length[1])
            guard n >= 2 else { throw invalid }
            let payload = try read(n-2)
            if code == 0xe2 && payload.starts(with: signature) { continue }
            if !inserted && !(0xe0...0xef).contains(code) {
                for part in 0..<parts {
                    let offset = part * chunk
                    let bytes = profile.dropFirst(offset).prefix(chunk)
                    let size = bytes.count + signature.count + 4
                    var app = Data([0xff, 0xe2, UInt8(size >> 8), UInt8(size & 255)])
                    app.append(signature)
                    app.append(UInt8(part+1))
                    app.append(UInt8(parts))
                    app.append(bytes)
                    try output.write(contentsOf: app)
                }
                inserted = true
            }
            try output.write(contentsOf: Data([0xff,code]) + length + payload)
            if code == 0xda { break }
        }
        while let bytes = try input.read(upToCount: 256*1024), !bytes.isEmpty {
            try Task.checkCancellation()
            try output.write(contentsOf: bytes)
        }
        try output.synchronize()
        complete = true
    }
}
