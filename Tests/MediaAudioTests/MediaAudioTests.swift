import Testing
@testable import MediaAudio

@Test @MainActor func moduleHasTitle() { #expect(!MediaAudioModule.title.isEmpty) }
