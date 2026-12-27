import Testing
@testable import Screens

@Test @MainActor func moduleHasTitle() { #expect(!ScreensModule.title.isEmpty) }
