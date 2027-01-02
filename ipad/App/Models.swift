import Foundation

struct BrushMask: Codable, Equatable, Identifiable {
    var id = UUID()
    var name = ""
    var values: [String:Double] = [:]
    var path: [[Double]] = []
    var parts: [BrushMask] = []
    static let defaults: [String:Double] = [
        "radius":0.06, "feather":0.5, "flow":1, "range":0.18, "opacity":1,
        "enabled":1, "color.0":1, "color.1":0.5
    ]
    subscript(_ key: String) -> Double {
        get { values[key] ?? Self.defaults[key] ?? 0 }
        set { if newValue.isFinite { values[key] = newValue } }
    }
}

struct Recipe: Codable, Equatable {
    var values: [String:Double] = [:]
    var masks: [BrushMask] = []
    var points: [[[Double]]] = Array(repeating: [], count: 5)
    var guides: [[[Double]]] = []
    static let defaults: [String:Double] = [
        "film_paper":1, "paper_ev":-0.15, "film_grain":24, "film_halo":25,
        "process":11, "recover":1, "modern":1, "v3":1, "look_amount":100,
        "scale":100, "right":1, "bottom":1, "constrain":1, "optics":1, "blend":50,
        "radius":1, "headroom":2, "splits.0":25, "splits.1":50, "splits.2":75,
        "sharpen_detail":25, "luma_detail":50, "color_detail":50,
        "vig_mid":50, "vig_feather":50, "grain_size":25, "grain_rough":50,
        "glow_threshold":70, "glow_radius":25
    ]
    subscript(_ key: String) -> Double {
        get {
            if let v = values[key] { return v }
            if key.hasPrefix("curves."), let i = key.last?.wholeNumberValue { return Double(i)/4 }
            return Self.defaults[key] ?? 0
        }
        set { if newValue.isFinite { values[key] = newValue } }
    }
    static let framing = ["turns","angle","left","right","top","bottom","vertical","horizontal",
                          "aspect","scale","shift_x","shift_y","flip_x","flip_y","constrain"]
    static let lens = ["distortion","optics","ca_red","ca_blue","defringe","shading"]
    func copyingTone(onto other: Recipe) -> Recipe {
        var result = self
        for key in Self.framing { result.values[key] = other.values[key] }
        result.masks = other.masks
        result.guides = other.guides
        return result
    }
    static let profileKeys = ["look","look_amount","film_print","film_stock","film_paper",
                              "film_ev","paper_ev","film_grain","film_halo"]
    var profileOnly: Recipe {
        Recipe(values: values.filter { Self.profileKeys.contains($0.key) })
    }
    var comparison: Recipe {
        var neutral = Recipe()
        for key in Self.framing + Self.lens { neutral.values[key] = values[key] }
        return neutral
    }
}
struct NamedEdit: Codable, Identifiable, Equatable {
    var id = UUID()
    var name: String
    var recipe: Recipe
}
struct Photograph: Codable, Identifiable, Equatable {
    var id: UUID
    var name: String
    var info: String
    var title = ""
    var keywords = ""
    var camera: String?
    var rating = 0
    var flag = 0
    var albums: [String] = []
    var recipe = Recipe()
    var versions: [NamedEdit] = []
    func folder(in root: URL) -> URL { root.appendingPathComponent(id.uuidString, isDirectory:true) }
    func url(in root: URL) -> URL { folder(in:root).appendingPathComponent("Original",isDirectory:true).appendingPathComponent(name) }
    func thumbnail(in root: URL) -> URL { folder(in:root).appendingPathComponent(".dd-preview.jpg") }
    var displayName: String { title.isEmpty ? name : title }
}
struct Catalog: Codable {
    var photos: [Photograph] = []
    var presets: [NamedEdit] = []

    var albums: [String] = []
    var cameraDefaults: [String:Recipe]?
    func save(in directory: URL) throws {
        try FileManager.default.createDirectory(at:directory, withIntermediateDirectories:true)
        try JSONEncoder().encode(self).write(to:directory.appendingPathComponent("Catalog.json"), options:.atomic)
    }
    static func open(_ directory: URL) throws -> Catalog {
        let url = directory.appendingPathComponent("Catalog.json")
        guard FileManager.default.fileExists(atPath:url.path) else { return Catalog() }
        return try JSONDecoder().decode(Catalog.self, from:Data(contentsOf:url))
    }
}
