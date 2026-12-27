import Testing
@testable import Interchange

@Test @MainActor func moduleHasTitle() { #expect(!InterchangeModule.title.isEmpty) }
