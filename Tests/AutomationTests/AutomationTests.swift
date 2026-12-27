import Testing
@testable import Automation

@Test @MainActor func moduleHasTitle() { #expect(!AutomationModule.title.isEmpty) }
