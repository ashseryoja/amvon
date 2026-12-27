import Testing
@testable import EditorUI

@Test @MainActor func moduleHasTitle() { #expect(!EditorUIModule.title.isEmpty) }
