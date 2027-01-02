import Foundation

let root = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString, isDirectory:true)
try FileManager.default.createDirectory(at:root, withIntermediateDirectories:true)
defer { try? FileManager.default.removeItem(at:root) }
precondition((try? PrintRows((0,10),limit:20)) == nil)
precondition((try? PrintRows((20000,12000),limit:1)) == nil)
precondition((try? PrintRows((20,30),limit:-1)) == nil)

let tasks = [(1, 1, 2048), (1, 200, 120), (301, 1, 210), (109, 75, 86), (809, 608, 813), (1024, 752, 43), (1000,1000,1)]
for (w,h,edge) in tasks {
 let size = try PrintRows((w,h), limit: edge)
 for sharp in [0,1,3] {
    var rowsRead = 0, rowsWritten = 0
    try size.forEach(sharpen:sharp, read:{ start, count, ptr in
        precondition(start == rowsRead)
        rowsRead += count
        for y in 0..<count {
            for x in 0..<w {
                let p=ptr.advanced(by:(y*w+x)*4)
                p[0] = Float(x)/Float(w); p[1] = Float(y+start)/Float(h); p[2] = 0.32; p[3]=1
            }
        }
    },write:{y,row in
        precondition(y == rowsWritten)
        precondition(row.count == size.width)
        for x in 0..<row.count {
            precondition(abs(row[x].z - 0.32) < 0.0001)
            if sharp == 0 {
                let cx = Float(x) / Float(size.width) + (1 / Float(size.width) - 1 / Float(w)) / 2
                let cy = Float(y) / Float(size.height) + (1 / Float(size.height) - 1 / Float(h)) / 2
                precondition(abs(row[x].x - cx) < 0.5 / Float(w) + 0.0001)
                precondition(abs(row[x].y - cy) < 0.5 / Float(h) + 0.0001)
            }
        }
        row[0].z = -1
        rowsWritten += 1
    })
    precondition(rowsRead == h && rowsWritten == size.height)
 }
}
for bits:UInt16 in [16,32] {
 for h in [1,32,163] {
    let size = try PrintRows((113,h), limit:0)
    let url = root.appendingPathComponent("\(bits)x\(h).tiff")
    try Data().write(to:url)
    let fh = try FileHandle(forWritingTo:url)
    var t = try PrintTIFF(handle:fh)
    for row in stride(from:0, to:h, by:32) {
        let bands = min(32,h-row)
        if bits == 32 {
            let data = [Float](repeating:3.75, count:113*3*bands)
            try t.strip(data.withUnsafeBytes{Data($0)})
        } else {
            let data = [UInt16](repeating:49152, count:113*3*bands)
            try t.strip(data.withUnsafeBytes{Data($0)})
        }
    }
    var m=PrintIFD(),e=PrintIFD(),g=PrintIFD()
    m.string(272,"DD test")
    e.numbers(33434,[0.008])
    g.string(1,"N");g.numbers(2,[23,5,13.67])
    let profile = Data("opaque ICC payload".utf8)
    try t.finish(size,bits:bits,compressed:false,profile:profile,tags:m,capture:e,gps:g)
    try fh.close()
    let bytes = try Data(contentsOf:url)
    func read<T: FixedWidthInteger>(_ offset: Int, _: T.Type) -> T {
        T(littleEndian:bytes.withUnsafeBytes { $0.loadUnaligned(fromByteOffset:offset,as:T.self) })
    }
    precondition(bytes.prefix(4) == Data([73,73,42,0]))
    let dir = Int(read(4,UInt32.self))
    var tags = [Int:Int]()
    for i in 0..<Int(read(dir,UInt16.self)) {
        let entry = dir + 2 + i*12
        tags[Int(read(entry,UInt16.self))] = entry
    }
    func field(_ tag:Int, _ index:Int = 0) -> Int {
        let offset = tags[tag]!
        let count = Int(read(offset+4,UInt32.self))
        let values = count == 1 ? offset+8 : Int(read(offset+8,UInt32.self))
        return Int(read(values+4*index, UInt32.self))
    }
    precondition(field(256) == 113 && field(257) == h)
    let samples = Int(read(tags[339]!+8,UInt32.self))
    precondition(read(samples,UInt16.self) == (bits == 32 ? 3 : 1))
    let icc = Int(read(tags[34675]!+8,UInt32.self))
    precondition(bytes[icc..<icc+profile.count] == profile)
    precondition(read(field(34665),UInt16.self)==1 && read(field(34853),UInt16.self)==2)
    for strip in 0..<((h+31)/32) {
        let base = field(273,strip)
        precondition(field(279,strip) == min(h-32*strip,32)*113*3*Int(bits)/8)
        if bits == 32 { precondition(Float(bitPattern:read(base,UInt32.self))==3.75) }
        else { precondition(read(base,UInt16.self)==49152) }
    }
 }
}
let source = root.appendingPathComponent("Foo.jpeg")
var opts = ExportSettings()
precondition((try? opts.outputURL(source,in:root,index:1))?.lastPathComponent == "Foo-001.jpg")
opts.prefix="../stolen"
precondition((try? opts.outputURL(source,in:root,index:1)) == nil)
opts.prefix="Duplicate"
try Data().write(to:root.appendingPathComponent("Duplicate-001.jpg"))
precondition((try? opts.outputURL(source,in:root,index:1)) == nil)
print("DDCHECK 21 resize/sharpen checks, six TIFFs and filename safeguards passed")

// JPEG APP2 profiles are optional in the ImageIO result, mandatory in the
// exported file. Replacing an existing multi-part profile must be idempotent.
let jpegIn = root.appendingPathComponent("encoded.jpg")
let jpegOut = root.appendingPathComponent("output.jpg")
let jpegAgain = root.appendingPathComponent("repeat.jpg")
let head = Data([0xff,0xd8, 0xff,0xe0,0,4,4,5, 0xff,0xe1,0,6,69,120,105,102, 0xff,0xe2,0,5,9,8,7])
let scan = Data([0xff,0xdb,0,4,33,44, 0xff,0xda,0,4,1,2, 0xff,0x00]) + Data(repeating:13,count:300_000) + Data([0xff,0xd9])
let label = Data("ICC_PROFILE\0".utf8)
try (head + scan).write(to:jpegIn)
let largeICC = Data(repeating:0xab, count:65519) + Data([22,33])
try PrintJPEG.embed(largeICC, from:jpegIn, to:jpegOut)
let firstICC = Data([0xff,0xe2,255,255]) + label + Data([1,2]) + largeICC.prefix(65519)
let lastICC = Data([0xff,0xe2,0,18]) + label + Data([2,2,22,33])
let firstRead = try Data(contentsOf:jpegOut)
precondition(firstRead == head + firstICC + lastICC + scan)
try PrintJPEG.embed(Data([3,4,5]), from:jpegOut, to:jpegAgain)
let secondRead = try Data(contentsOf:jpegAgain)
let replacement = Data([0xff,0xe2,0,19]) + label + Data([1,1,3,4,5])
precondition(secondRead == head + replacement + scan)
try (head + Data([0xff,0xe2,0,12])).write(to:jpegIn)
let broken = root.appendingPathComponent("broken.jpg")
precondition((try? PrintJPEG.embed(label,from:jpegIn,to:broken)) == nil)
precondition(!FileManager.default.fileExists(atPath:broken.path))
print("DDCHECK JPEG ICC insertion, replacement, EXIF, scan and truncation passed")
