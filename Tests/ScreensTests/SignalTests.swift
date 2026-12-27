import AppKit
import Metal
import Testing
import NDIBridge
import ProFormat
@testable import Core
@testable import Render
@testable import Screens

/// What needs no NDI on the Mac.
@Suite @MainActor struct SignalSetupTests {
    @Test func aScreenTakesTheSizeOfItsOutput() {
        var s = ScreenSpec(name: "A")
        s.send(0, to: .ndi(SignalFormat.all.last!, name: "x"))
        #expect(s.size == ProSize(3840, 2160) && s.outputs[0].kind == .ndi(name: "x") && s.outputs[0].ndi?.rate == 60)
        s.outputs[0].ndi?.sendsSound = true; s.send(0, to: .ndi(.all[0], name: "x"))
        #expect(s.size == ProSize(1280, 720) && s.outputs[0].ndi?.rateN == 50 && s.outputs[0].ndi?.sendsSound == true, "another format keeps the other settings")
        s.send(0, to: .display(DisplayInfo.built)); #expect(s.size == ProSize(3024, 1964) && s.outputs[0].displayUUID == "A")
        s.outputs[0].frame = DisplayPart.halves.cell(1); s.fit(0, to: DisplayInfo.built); #expect(s.size == ProSize(1512, 1964))
        s.rearrange(.grid(rows: 1, columns: 2)); s.outputs[0].frame = DisplayPart.full.cell(0); s.send(0, to: .display(DisplayInfo.projector)); #expect(s.size == ProSize(3840, 1080), "two of them side by side")
        s.send(1, to: .nowhere); s.send(7, to: .window); #expect(s.size == ProSize(3840, 1080) && s.outputs[1].kind == .none)
    }
    @Test func partsOfADisplayAreRecognised() {
        for p in DisplayPart.allCases where p != .own { for i in 0..<p.grid.columns * p.grid.rows { let r = DisplayPart.of(p.cell(i)); #expect(r.part == p && r.cell == i) } }
        #expect(DisplayPart.of(ProRect(0.1, 0, 0.5, 1)).part == .own)
    }
    @Test func newSignalsGetNamesOfTheirOwn() {
        let c = temporaryContext(), m = ScreensModel(c, outputs: OutputController(c, source: FakeDisplays([]), presenter: FakePresenter()))
        m.addScreen(isStage: false, to: .ndi(.usual, name: m.freeSignalName())); m.addScreen(isStage: true, to: .ndi(.usual, name: m.freeSignalName()))
        let s = c.workspace.screens.items.suffix(2)
        #expect(s.map { $0.outputs[0].kind } == [.ndi(name: "Amvon"), .ndi(name: "Amvon 2")] && s.map(\.isStage) == [false, true] && Set(s.map(\.name)).count == 2 && m.screen == s.last?.id)
        m.addScreen(isStage: false, to: .nowhere, arrangement: .grid(rows: 1, columns: 3)); #expect(c.workspace.screens.items.last?.outputs.count == 3 && c.workspace.screens.items.last?.size == ProSize(5760, 1080))
        m.addScreen(isStage: false, to: .window, size: ProSize(1280, 720)); #expect(c.workspace.screens.items.last?.size == ProSize(1280, 720))
    }
    @Test func settingsSurviveSavingAndOlderFilesStayReadable() throws {
        var t = OutputTarget(); t.kind = .ndi(name: "x")
        let old = try JSONEncoder().encode(t); #expect(try JSONDecoder().decode(OutputTarget.self, from: old).ndi == nil)
        var s = NDISignal(rateN: 60000, rateD: 1001); s.alpha = .straight; s.sendsSound = true; s.groups = "a,b"; t.ndi = s
        #expect(try JSONDecoder().decode(OutputTarget.self, from: JSONEncoder().encode(t)) == t)
        let odd = try JSONDecoder().decode(NDISignal.self, from: Data(#"{"rateN":0,"alpha":"later"}"#.utf8)); #expect(odd.rateN == 1 && odd.alpha == .none && odd.rate == 1)
    }
    @Test func coloursBecomeStudioVideo() async throws {
        let d = try #require(MTLCreateSystemDefaultDevice()), q = try #require(d.makeCommandQueue()), c = try #require(SignalConverter(d))
        let t = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: 8, height: 2, mipmapped: false); t.usage = .shaderRead; t.storageMode = .shared
        let x = try #require(d.makeTexture(descriptor: t))
        // Red, white, black and half see-through green, two pixels each.
        let row: [UInt8] = [[0, 0, 255, 255], [255, 255, 255, 255], [0, 0, 0, 255], [0, 128, 0, 128]].flatMap { $0 + $0 }
        x.replace(region: MTLRegionMake2D(0, 0, 8, 2), mipmapLevel: 0, withBytes: row + row, bytesPerRow: 32)
        func bytes(_ a: NDISignal.Alpha) async -> [UInt8] { await withCheckedContinuation { k in c.convert(x, on: q, alpha: a) { f in k.resume(returning: Array(UnsafeBufferPointer(start: f.buffer.contents().assumingMemoryBound(to: UInt8.self), count: f.buffer.length))) } } }
        let plain = await bytes(.none)
        #expect(plain.count == 32 && Array(plain[0..<12]) == [102, 63, 240, 63, 128, 235, 128, 235, 128, 16, 128, 16] && plain[13] < 100 && Array(plain[16..<32]) == Array(plain[0..<16]))
        let straight = await bytes(.straight)
        #expect(straight.count == 48 && Array(straight[32..<40]) == [255, 255, 255, 255, 255, 255, 128, 128] && abs(Int(straight[13]) - 173) < 2, "full green again")
        let dark = await bytes(.premultiplied); #expect(dark[13] == plain[13] && dark[38] == 128)
    }
    @Test func soundWaitsAsLongAsThePicture() throws {
        let v = SignalSender.Voice(); #expect(v.take(waiting: 0) == nil)
        v.add([1, 2, 3, 4]); #expect(v.take(waiting: 0) == [1, 3, 2, 4], "one channel after the other")
        v.add([Float](repeating: 1, count: 9600)); #expect(v.take(waiting: 0.1) == nil); v.add([Float](repeating: 2, count: 960))
        let s = try #require(v.take(waiting: 0.1)); #expect(s.count == 960 && s.allSatisfy { $0 == 1 })
        v.empty(); #expect(v.take(waiting: 0) == nil)
    }
}

/// Real signals, sent and received on this Mac only.
@Suite(.serialized, .enabled(if: Receiver.isPossible, "NDI Tools are not installed")) @MainActor struct SignalTests {
    private func context(_ s: ProSlide? = nil) -> AppContext { let c = temporaryContext(); c.live.slideTransition = Core.Transition(.cut); if let s { c.live.slide = LiveSlide(document: nil, cueID: "a", slide: s) }; return c }
    private func item(_ c: AppContext, _ name: String, _ size: ProSize = ProSize(1920, 1080), delay: Int = 0, _ f: (inout NDISignal) -> Void = { _ in }) -> OutputPlan.Item {
        var t = OutputTarget(); t.kind = .ndi(name: name); t.delayFrames = delay; var s = NDISignal(); f(&s); t.ndi = s
        c.workspace.screens.items[0].size = size
        return OutputPlan.Item(key: .init(screen: c.workspace.screens.items[0].id, output: 0), place: .ndi, title: name, isStage: false, region: CGRect(x: 0, y: 0, width: 1, height: 1), size: size, target: t)
    }
    private func receiver(_ name: String, group: String? = nil) async throws -> Receiver { let full = try #require(await Receiver.find("(\(name))", group: group).first { $0.contains("(\(name))") }); return try #require(Receiver(full)) }
    private func last(_ r: Receiver, _ n: Int = 6) async throws -> Receiver.Picture { var p: Receiver.Picture?; for _ in 0..<n { p = await r.picture() }; return try #require(p) }
    private func near(_ a: [Double], _ b: [Double], _ d: Double = 0.012) -> Bool { zip(a, b).allSatisfy { abs($0 - $1) <= d } }

    @Test(arguments: [ProSize(720, 576), ProSize(1920, 1080), ProSize(3840, 2160)]) func coloursAndSizeArriveAsTheyAre(_ size: ProSize) async throws {
        let colours = [ProColor(1, 0, 0), ProColor(0, 1, 0), ProColor(0, 0, 1), ProColor(1, 1, 1), ProColor(0.5, 0.5, 0.5), ProColor(1, 0.5, 0.1)], w = size.width / 6
        var slide = makeSlide(colours.enumerated().map { colorBox(ProRect(Double($0) * w, 0, w, size.height), $1) }); slide.size = size
        let c = context(slide), name = "Test colours \(Int(size.height))"
        let o = SignalOutput(item(c, name, size) { $0.rateN = 30000; $0.rateD = 1001 }, context: c, states: SignalStates()); defer { o.closeAndWait() }
        let p = try await last(try await receiver(name)); #expect(p.width == Int(size.width) && p.height == Int(size.height) && abs(p.rate - 29.97) < 0.01)
        for (i, k) in colours.enumerated() { let got = p.colour((Double(i) + 0.5) / 6, 0.5); #expect(near(got, [k.r, k.g, k.b, 1]), "\(k) became \(got)") }
    }
    @Test func wordsStaySharp() async throws {
        let c = context(makeSlide([textBox("t", words("Small sharp words, 0123456789", "Helvetica", 48), ProRect(0, 0, 1920, 1080))])), i = item(c, "Test sharp")
        let o = SignalOutput(i, context: c, states: SignalStates()); defer { o.closeAndWait() }
        let p = try await last(try await receiver("Test sharp"), 12), s = OutputSurface(context: c, item: i); s.resize(to: CGSize(width: 960, height: 540), scale: 2); s.picture.refresh(animated: false)
        let own = [UInt8](try #require(FrameRenderer(s.root, size: CGSize(width: 1920, height: 1080), scale: 2)?.image()?.dataProvider?.data) as Data)
        var e = 0.0, n = 0.0; for k in stride(from: 0, to: min(own.count, p.bytes.count), by: 4) { for j in 0..<3 { let d = Double(own[k + j]) - Double(p.bytes[k + j]); e += d * d; n += 1 } }
        #expect(own.count == p.bytes.count && 10 * log10(65025 / max(e / n, 1e-9)) > 45)
    }
    @Test(arguments: [NDISignal.Alpha.straight, .premultiplied]) func theBackgroundCanStayAway(_ a: NDISignal.Alpha) async throws {
        let c = context(makeSlide([colorBox(ProRect(0, 0, 960, 1080), ProColor(1, 0.5, 0, 0.5))])), name = "Test alpha \(a.rawValue)"; c.workspace.screens.items[0].background = ProColor(0, 0, 1)
        let o = SignalOutput(item(c, name) { $0.alpha = a }, context: c, states: SignalStates()); defer { o.closeAndWait() }
        let r = try await receiver(name), p = try await last(r)
        #expect(near(p.colour(0.25, 0.5), a == .straight ? [1, 0.5, 0, 0.5] : [0.5, 0.25, 0, 0.5], 0.03) && p.colour(0.75, 0.5) == [0, 0, 0, 0])
        c.live.slide = LiveSlide(document: nil, cueID: "b", slide: makeSlide([colorBox(ProRect(960, 0, 960, 1080), ProColor(1, 1, 1))])); try await Task.sleep(for: .milliseconds(200))
        let q = try await last(r, 12); #expect(q.colour(0.25, 0.5) == [0, 0, 0, 0] && near(q.colour(0.75, 0.5), [1, 1, 1, 1]), "nothing of the slide before is left")
    }
    @Test func nobodyWatchingCostsNothing() async throws {
        let c = context(makeSlide([], background: ProColor(1, 1, 1))), states = SignalStates(), o = SignalOutput(item(c, "Test quiet"), context: c, states: states)
        try await Task.sleep(for: .milliseconds(500)); #expect(o.drawn == 0 && o.sender?.counts.sent == 0 && states.all.values.first?.receivers == 0)
        var r: Receiver? = try await receiver("Test quiet"); _ = try await last(try #require(r)); await soon { states.all.values.first?.receivers == 1 }
        #expect(states.all.values.first?.name?.contains("(Test quiet)") == true); let drawn = o.drawn; _ = try await last(try #require(r), 20); #expect(o.drawn - drawn <= 1, "a still picture is drawn once and sent again")
        r = nil; await soon { states.all.values.first?.receivers == 0 }; let sent = o.sender?.counts.sent; try await Task.sleep(for: .milliseconds(200)); #expect(o.sender?.counts.sent == sent)
        o.closeAndWait(); #expect(states.all.isEmpty)
    }
    @Test func aNewSlideArrivesAtOnceAndADelayHoldsItBack() async throws {
        for frames in [0, 30] {
            let c = context(makeSlide([])), name = "Test delay \(frames)", o = SignalOutput(item(c, name, ProSize(1280, 720), delay: frames), context: c, states: SignalStates()); defer { o.closeAndWait() }
            let r = try await receiver(name); _ = try await last(r, frames + 5)
            let start = CACurrentMediaTime(); c.live.slide = LiveSlide(document: nil, cueID: "b", slide: makeSlide([], background: ProColor(1, 1, 1)))
            var at = 0.0; while CACurrentMediaTime() - start < 2 { if let p = await r.picture(), p.colour(0.5, 0.5)[0] > 0.9 { at = p.at - start; break } }
            print("NDI: a slide arrived after \(Int(at * 1000)) ms with a delay of \(frames) frames"); #expect(at > Double(frames) / 60 && at < Double(frames) / 60 + 0.15)
        }
    }
    @Test func changesOfNameAndGroupTakeEffect() async throws {
        let c = context(makeSlide([])), o = SignalOutput(item(c, "Test first"), context: c, states: SignalStates()); defer { o.closeAndWait() }
        _ = try await receiver("Test first"); o.update(item(c, "Test second")); _ = try await receiver("Test second")
        o.update(item(c, "Test second") { $0.groups = "hidden" }); _ = try await receiver("Test second", group: "hidden")
        await soonFind(false, "Test second"); #expect(await Receiver.find("Test first", within: 0.5).allSatisfy { !$0.contains("Test first") })
    }
    private func soon(_ f: () -> Bool) async { for _ in 0..<100 where !f() { try? await Task.sleep(for: .milliseconds(20)) }; #expect(f()) }
    private func soonFind(_ there: Bool, _ n: String) async { for _ in 0..<20 { if await Receiver.find(n, within: 0.3).contains(where: { $0.contains(n) }) == there { return } }; Issue.record("“\(n)” is \(there ? "missing" : "still there")") }
    private final class Tone: SoundSource, @unchecked Sendable {
        final class Ear { let timer: DispatchSourceTimer; init(_ t: DispatchSourceTimer) { timer = t }; deinit { timer.cancel() } }
        func listen(_ receive: @escaping @Sendable ([Float]) -> Void) -> AnyObject {
            let t = DispatchSource.makeTimerSource(flags: .strict, queue: .global(qos: .userInteractive)); nonisolated(unsafe) var n = 0
            t.schedule(deadline: .now(), repeating: 0.02, leeway: .milliseconds(1)); t.setEventHandler { receive((0..<960).flatMap { i -> [Float] in let v = Float(sin(Double(n + i) * 2 * .pi * 1000 / 48000)) * 0.5; return [v, -v] }); n += 960 }; t.resume()
            return Ear(t)
        }
    }
    @Test func soundGoesAlongWithoutGaps() async throws {
        let c = context(makeSlide([])), tone = Tone(); c.sound = tone
        let o = SignalOutput(item(c, "Test sound") { $0.sendsSound = true }, context: c, states: SignalStates()); defer { o.closeAndWait() }
        let r = try await receiver("Test sound"); _ = await r.sound(for: 0.5); let s = await r.sound(for: 1.5)
        #expect(s.rate == 48000 && s.channels == 2 && s.samples.count > 65_000 && s.samples.count < 79_000)
        let peak = s.samples.map(abs).max() ?? 0; #expect(abs(peak - 0.5) < 0.02)
        // A gap would break the even wave: each sample follows from the two before it.
        let k = 2 * cos(2 * Float.pi * 1000 / 48000), breaks = (2..<max(s.samples.count, 2)).filter { abs(s.samples[$0] - (k * s.samples[$0 - 1] - s.samples[$0 - 2])) > 0.02 }.count
        #expect(breaks == 0); withExtendedLifetime(tone) {}
    }
    @Test func motionIsEven() async throws {
        let c = context(makeSlide([])); c.live.slideTransition = Core.Transition(.dissolve, duration: 3)
        let o = SignalOutput(item(c, "Test pace"), context: c, states: SignalStates()); defer { o.closeAndWait() }
        let r = try await receiver("Test pace"); _ = try await last(r); let d = o.drawn, before = try #require(o.sender?.counts)
        c.live.slide = LiveSlide(document: nil, cueID: "b", slide: makeSlide([textBox("t", words("Moving", "Helvetica", 300), ProRect(0, 0, 1920, 1080))], background: ProColor(0.2, 0.3, 0.6)))
        var t: [Double] = []; let start = CACurrentMediaTime(); while CACurrentMediaTime() - start < 2.5 { if let p = await r.picture(copies: false) { t.append(p.at) } }
        let after = try #require(o.sender?.counts), gaps = zip(t.dropFirst(), t).map { ($0 - $1) * 1000 }.sorted()
        print("NDI: \(t.count) pictures in 2.5 s, drawn \(o.drawn - d), late \(after.late - before.late), gaps \(gaps[gaps.count / 2].rounded()) ms, longest \(gaps.last!.rounded()) ms")
        #expect(t.count >= 145 && after.late - before.late <= 3 && gaps[gaps.count * 95 / 100] < 30)
    }
}
