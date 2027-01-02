import Foundation

@main struct ModelChecks {
    static func main() throws {
        let root = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        defer { try? FileManager.default.removeItem(at: root) }
        var photo = Photograph(id:UUID(), name:"fixture.png", info:"")
        var recipe = Recipe()
        precondition(recipe["curves.1.2"] == 0.5 && recipe["right"] == 1 && recipe["process"] == 11)
        recipe["look"] = 16
        recipe["film_print"] = 1
        recipe["paper_ev"] = -0.4
        recipe["angle"] = 7
        recipe["exposure"] = 1.4
        recipe["exposure"] = .infinity
        var mask = BrushMask()
        mask.path = [[0.1,0.9],[0.15,0.8]]
        mask.parts = [BrushMask()]
        recipe.masks.append(mask)
        photo.recipe = recipe
        photo.versions = [NamedEdit(name:"版本 1",recipe:recipe)]
        var catalog = Catalog()
        catalog.photos = [photo]
        catalog.cameraDefaults = ["Demo":recipe.profileOnly]
        try catalog.save(in:root)
        let after = try Catalog.open(root)
        precondition(after.photos == [photo])
        let profile = after.cameraDefaults!["Demo"]!
        precondition(profile["film_print"] == 1 && profile["paper_ev"] == -0.4 && profile["look"] == 16)
        precondition(profile.masks.isEmpty && profile["exposure"] == 0 && profile["angle"] == 0)
        let copy = recipe.copyingTone(onto:Recipe())
        precondition(copy.masks.isEmpty && copy["angle"] == 0 && copy["look"] == 16 && copy["exposure"] == 1.4)
        precondition(recipe.comparison["angle"] == 7 && recipe.comparison["look"] == 0)
        let manifest = root.appendingPathComponent("Catalog.json")
        try Data("bad".utf8).write(to:manifest)
        do { _ = try Catalog.open(root); fatalError("damaged catalog accepted") } catch is DecodingError {}
        print("Offline library, version, mask and copy checks passed")
    }
}
