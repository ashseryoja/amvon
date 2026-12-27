import Testing
@testable import LiveTools

@Test @MainActor func moduleHasTitle() { #expect(!LiveToolsModule.title.isEmpty) }
