import Foundation
import Core

/// What the module remembers besides the lists of the workspace.
struct ScreensPreferences: Codable, Equatable {
    var turnsOnAudience = false, turnsOnStage = false
    /// Keys on an output window: Escape turns outputs off, arrows and Space change slides.
    var controlsSlidesFromOutputs = true
    var hasStartingLayouts = false
    var lookID: UUID?, editedLook: LookSpec?
    init() {}
    init(from d: Decoder) throws {
        let c = try d.container(keyedBy: CodingKeys.self)
        turnsOnAudience = try c.decodeIfPresent(Bool.self, forKey: .turnsOnAudience) ?? false; turnsOnStage = try c.decodeIfPresent(Bool.self, forKey: .turnsOnStage) ?? false
        controlsSlidesFromOutputs = try c.decodeIfPresent(Bool.self, forKey: .controlsSlidesFromOutputs) ?? true; hasStartingLayouts = try c.decodeIfPresent(Bool.self, forKey: .hasStartingLayouts) ?? false
        lookID = try c.decodeIfPresent(UUID.self, forKey: .lookID); editedLook = try c.decodeIfPresent(LookSpec.self, forKey: .editedLook)
    }
}
