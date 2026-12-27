import Combine
import Foundation
import Testing
@testable import Core

@MainActor @Suite struct Parts {
    @Test func onlyItsOwnPartIsRepublished() async throws {
        let live = LiveState(), part = Part(live) { $0.audienceEnabled }; var times = 0
        let bag = part.objectWillChange.sink { times += 1 }; defer { bag.cancel() }
        live.videoRemaining = 5; live.timecode = "1"; live.stageEnabled = true
        try await Task.sleep(for: .milliseconds(30)); #expect(times == 0)
        live.audienceEnabled = true; #expect(!part.value)
        try await Task.sleep(for: .milliseconds(30)); #expect(part.value); #expect(times == 1)
        // Back and forth within one turn is no change.
        live.audienceEnabled = false; live.audienceEnabled = true
        try await Task.sleep(for: .milliseconds(30)); #expect(times == 1)
    }
}
