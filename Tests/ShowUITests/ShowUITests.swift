import Testing
@testable import ShowUI

@Test @MainActor func moduleHasTitle() { #expect(!ShowUIModule.title.isEmpty) }
