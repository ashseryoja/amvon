// swift-tools-version:6.0
import Foundation
import PackageDescription

// One module per area of responsibility. Feature modules depend on Core and Render, never on each other.
let all = ["ShowUI", "EditorUI", "Screens", "MediaAudio", "LiveTools", "Automation", "Interchange"]
// AMVON_ONLY=ShowUI builds the app with that module alone, so unfinished work elsewhere cannot break it.
let only = ProcessInfo.processInfo.environment["AMVON_ONLY"]?.split(separator: ",").map(String.init)
let features = all.filter { only?.contains($0) ?? true }

let package = Package(
    name: "Amvon",
    platforms: [.macOS(.v14)],
    products: [.executable(name: "Amvon", targets: ["Amvon"])],
    targets: [
        .target(name: "ProFormat"),
        // Declarations of the NDI library, which is opened while the app runs.
        .target(name: "NDIBridge"),
        .target(name: "Core", dependencies: ["ProFormat"]),
        .target(name: "Render", dependencies: ["Core"], resources: [.copy("Resources")]),
    ] + features.map { .target(name: $0, dependencies: ["Core", "Render", "ProFormat"] + ($0 == "Screens" ? ["NDIBridge"] : [])) } + [
        .executableTarget(name: "Amvon", dependencies: ["Core", "Render"] + features.map { .init(stringLiteral: $0) }),
        .testTarget(name: "ProFormatTests", dependencies: ["ProFormat"]),
        // Drags with made-up events, for the tests alone.
        .target(name: "DragRig", path: "Tests/DragRig"),
        .testTarget(name: "CoreTests", dependencies: ["Core", "Render", "DragRig"]),
    ] + features.map { .testTarget(name: $0 + "Tests", dependencies: [.init(stringLiteral: $0), "Core", "Render", "DragRig"] + ($0 == "Screens" ? ["NDIBridge"] : [])) },
    swiftLanguageModes: [.v5]
)
