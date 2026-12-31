import DragRig
import SwiftUI
import Testing
@testable import Render

/// Drags items of a list with made-up events, in a window nobody sees: from the click to where they land.
@Suite(.serialized) @MainActor struct Dropping {
    @MainActor final class Box: ObservableObject { @Published var list = ["a", "b", "c"]; var joined: String? }
    struct Page: View {
        @ObservedObject var box: Box
        var body: some View {
            VStack(spacing: 0) {
                Color.gray.frame(height: 30).takesDragged("row") { box.joined = $0 }
                VStack(spacing: 10) {
                    ForEach(box.list, id: \.self) { r in
                        Button(action: {}) { Text(r).frame(width: 200, height: 30).background(.gray) }.buttonStyle(.plain)
                            .reorderable("row", r, among: box.list, gap: 10) { id, next in guard id != next else { return }; box.list.removeAll { $0 == id }; box.list.insert(id, at: next.flatMap(box.list.firstIndex) ?? box.list.count) }
                    }
                }.padding(.top, 10)
                Color.gray.frame(width: 200, height: 30).onTapGesture {}.reorderable("timer", "t", among: ["t"]) { _, _ in }.padding(.top, 10)
            }.frame(width: 200, height: 200, alignment: .top)
        }
    }
    /// The heading takes 0…30, the rows 40…70, 80…110 and 120…150, and something of another kind 160…190.
    @Test func itemsLandWhereTheLineIs() async throws {
        let box = Box(), rig = DragRig(Page(box: box), CGSize(width: 200, height: 200)); defer { rig.close() }
        func drag(_ from: Double, to y: Double) async -> Bool { await rig.drag(CGPoint(x: 60, y: from), to: CGPoint(x: 100, y: y)) }
        await rig.rest(80)
        #expect(await drag(55, to: 145)); #expect(box.list == ["b", "c", "a"], "the lower half of the last one: last")
        #expect(await drag(135, to: 45)); #expect(box.list == ["a", "b", "c"], "the upper half of the first one: first")
        #expect(await drag(135, to: 73)); #expect(box.list == ["a", "c", "b"], "the gap belongs to the rows beside it")
        #expect(await drag(95, to: 90)); #expect(box.list == ["a", "c", "b"], "on itself nothing changes")
        #expect(await drag(135, to: 15)); #expect(box.joined == "b" && box.list == ["a", "c", "b"])
        #expect(await !drag(175, to: 95), "something else does not belong here"); #expect(box.list == ["a", "c", "b"])
    }
}
