// swift-tools-version: 5.9
import PackageDescription
import AppleProductTypes

let package = Package(
    name: "DigitalDarkroom",
    platforms: [.iOS("17.0")],
    products: [
        .iOSApplication(
            name: "DigitalDarkroom",
            targets: ["AppModule"],
            bundleIdentifier: "io.github.Laiting20021202.DigitalDarkroom",
            displayVersion: "0.23.0",
            bundleVersion: "23",
            appIcon: .placeholder(icon: .camera),
            accentColor: .presetColor(.orange),
            supportedDeviceFamilies: [.pad],
            supportedInterfaceOrientations: [
                .portrait, .landscapeLeft, .landscapeRight,
                .portraitUpsideDown(.when(deviceFamilies: [.pad]))
            ]
        )
    ],
    targets: [
        .executableTarget(name: "AppModule", dependencies: ["DarkroomCore"], path: "App"),
        .target(name: "DarkroomCore", path: "Engine", publicHeadersPath: "include",
                cxxSettings: [.headerSearchPath("core")])
    ],
    cxxLanguageStandard: .cxx20
)
