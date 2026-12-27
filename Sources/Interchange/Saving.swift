import Foundation
import Core
import ProFormat

extension Workspace {
    /// Writes a new presentation into a library of this workspace. An existing file is never replaced: the new one gets a number.
    @discardableResult func add(_ p: ProPresentation, to library: String) throws -> URL {
        let folder = libraries.first { $0.name == library }?.url ?? librariesURL.appendingPathComponent(FileName.safe(library, fallback: "Default"))
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        let u = FileName.free(folder, FileName.safe(p.name), "pro")
        try p.encoded().write(to: u, options: .atomic)
        reloadLibraries()
        return u
    }
}
