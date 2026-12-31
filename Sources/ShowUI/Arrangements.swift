import AppKit
import Core
import ProFormat
import Render
import SwiftUI
import UniformTypeIdentifiers

/// Chooses the order of groups in use.
struct ArrangementMenu: View {
    @ObservedObject var model: ShowModel
    var isShort = false
    var body: some View {
        let all = model.document?.content.arrangements ?? [], current = model.arrangementID, name = model.arrangementName
        Choice("Arrangement: the order in which groups are played", current: isShort ? "" : name, symbol: "arrow.triangle.swap", look: .pill) {
            choice("Group order", current == nil) { model.useArrangement(nil) }
            ForEach(all) { a in choice(a.name, a.id == current) { model.useArrangement(a.id) } }
            Divider()
            Button("New arrangement…") { model.askForArrangement() }
            Button(model.showsArrangements ? "Close editor" : "Edit arrangement") { model.showsArrangements.toggle() }
        }.accessibilityLabel("Arrangement: \(name)")
    }
    private func choice(_ t: String, _ on: Bool, _ f: @escaping () -> Void) -> some View { Button(action: f) { if on { Label(t, systemImage: "checkmark") } else { Text(t) } } }
}
extension ShowModel {
    var arrangementName: String { document?.content.arrangements.first { $0.id == arrangementID }?.name ?? "Group order" }
    func askForArrangement() {
        guard let d = document else { return }
        present(.name(NameRequest(title: "New arrangement", text: d.content.arrangements.isEmpty ? "Standard" : "Arrangement \(d.content.arrangements.count + 1)", button: "Create") { self.newArrangement($0); self.showsArrangements = true }))
    }
}

/// The order as a row of chips. Groups can repeat; slides are never copied.
struct ArrangementEditor: View {
    @ObservedObject var model: ShowModel
    @State private var dragging: Int?
    @State private var target: Int?
    var body: some View {
        let p = model.document?.content, a = p?.arrangement(model.arrangementID)
        VStack(alignment: .leading, spacing: DS.Space.l) {
            HStack(spacing: DS.Space.m) {
                Text(a?.name ?? "Group order").font(DS.title)
                Spacer()
                if let a {
                    Menu {
                        Button("Rename…") { model.present(.name(NameRequest(title: "Rename arrangement", text: a.name, button: "Rename") { n in model.edit("Rename arrangement") { $0.renameArrangement(a.id, n) } })) }
                        Button("Duplicate") { model.duplicateArrangement(a.name + " copy") }
                        Button("Start again from group order") { model.editArrangement("Reset arrangement") { $0 = p!.groups.map(\.id) } }
                        Divider()
                        Button("Delete arrangement", role: .destructive) { model.deleteArrangement() }
                    } label: { Image(systemName: "ellipsis").foregroundStyle(DS.ink2).frame(width: DS.Height.control, height: DS.Height.control).contentShape(.circle) }.menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).fixedSize().help("Arrangement actions").accessibilityLabel("Arrangement actions")
                }
                Button("New") { model.askForArrangement() }.buttonStyle(.ds(.outline))
                IconButton("xmark", "Close arrangement editor") { model.showsArrangements = false }
            }
            if let p, let a {
                let order = a.groupIDs
                Flow(spacing: DS.Space.s) {
                    ForEach(Array(order.enumerated()), id: \.offset) { i, id in
                        GroupChip(group: p.groups.first { $0.id.key == id.key }, playing: playing(i, p, order)) { model.editArrangement("Remove from arrangement") { $0.remove(at: i) } }
                            .overlay(alignment: .leading) { if target == i { Capsule().fill(DS.ink).frame(width: 2).offset(x: -4) } }
                            .opacity(dragging == i && target != nil ? 0.4 : 1)
                            .onDrag { dragging = i; return NSItemProvider(object: "\(i)" as NSString) }
                            .onDrop(of: [.text], delegate: ChipDrop(index: i, dragging: $dragging, target: $target) { from, to in model.editArrangement("Reorder arrangement") { $0.move([from], before: to) } })
                            .contextMenu {
                                Button("Repeat") { model.editArrangement("Repeat group") { $0.insert(id, at: i + 1) } }
                                Button("Move earlier") { model.editArrangement("Reorder arrangement") { $0.move([i], before: i - 1) } }.disabled(i == 0)
                                Button("Move later") { model.editArrangement("Reorder arrangement") { $0.move([i], before: i + 2) } }.disabled(i == order.count - 1)
                                Button("Remove") { model.editArrangement("Remove from arrangement") { $0.remove(at: i) } }
                            }
                    }
                    Color.clear.frame(width: 40, height: 28).overlay(alignment: .leading) { if target == order.count { Capsule().fill(DS.ink).frame(width: 2) } }
                        .contentShape(.rect).onDrop(of: [.text], delegate: ChipDrop(index: order.count, dragging: $dragging, target: $target) { from, to in model.editArrangement("Reorder arrangement") { $0.move([from], before: to) } })
                }
                SectionLabel("Add a group")
                Flow(spacing: DS.Space.s) {
                    ForEach(p.groups) { g in Button { model.editArrangement("Add to arrangement") { $0.append(g.id) } } label: { AddChip(group: g) }.buttonStyle(.plain).help("Add “\(g.name)” at the end") }
                }
            } else {
                Text("Repeat, skip or reorder groups without copying slides.").font(DS.small).foregroundStyle(DS.ink3)
            }
        }.padding(.horizontal, DS.Space.xl).padding(.vertical, DS.Space.l)
    }
    private func playing(_ i: Int, _ p: ProPresentation, _ order: [String]) -> Bool {
        guard let now = model.entries.first(where: { $0.id == model.currentID })?.group.occurrence else { return false }
        return order.indices.filter { p.groupIndex(order[$0]) != nil }.dropFirst(now).first == i
    }
}
private struct GroupChip: View {
    let group: ProGroup?, playing: Bool, remove: () -> Void
    @State private var hovering = false
    var body: some View {
        HStack(spacing: 0) {
            Circle().fill(group?.color?.ui ?? DS.ink4).frame(width: 7, height: 7)
            Text(group?.name ?? "Missing group").font(DS.small).padding(.leading, DS.Space.s).foregroundStyle(group == nil ? DS.ink4 : DS.ink).lineLimit(1)
            Button(action: remove) { Image(systemName: "xmark").font(DS.text(8, .semibold)).foregroundStyle(DS.ink3).frame(width: 28, height: 28).contentShape(.rect) }.buttonStyle(.plain).opacity(hovering ? 1 : 0.35).help("Remove").accessibilityLabel("Remove \(group?.name ?? "group")")
        }.padding(.leading, DS.Space.l).frame(height: 28).background(DS.raised, in: .capsule).overlay { if playing { Capsule(style: .circular).strokeBorder(DS.live, lineWidth: 1.5) } }.contentShape(.capsule).onHover { hovering = $0 }
    }
}
private struct AddChip: View {
    let group: ProGroup
    @State private var hovering = false
    var body: some View {
        HStack(spacing: DS.Space.s) { Image(systemName: "plus").font(DS.text(9, .semibold)).foregroundStyle(DS.ink3); Circle().fill(group.color?.ui ?? DS.ink4).frame(width: 7, height: 7); Text(group.name).font(DS.small).foregroundStyle(DS.ink2).lineLimit(1) }
            .padding(.horizontal, DS.Space.l).frame(height: 28).background(hovering ? DS.raised : .clear, in: .capsule).overlay { Capsule(style: .circular).strokeBorder(DS.line) }.contentShape(.capsule).onHover { hovering = $0 }
    }
}
private struct ChipDrop: DropDelegate {
    let index: Int
    @Binding var dragging: Int?
    @Binding var target: Int?
    let move: (Int, Int) -> Void
    func validateDrop(info: DropInfo) -> Bool { dragging != nil }
    func dropEntered(info: DropInfo) { target = index }
    func dropExited(info: DropInfo) { if target == index { target = nil } }
    func dropUpdated(info: DropInfo) -> DropProposal? { DropProposal(operation: .move) }
    func performDrop(info: DropInfo) -> Bool { defer { dragging = nil; target = nil }; guard let from = dragging, from != index else { return false }; move(from, index); return true }
}
/// Lays views out like words in a paragraph.
struct Flow: Layout {
    var spacing: Double
    func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize { place(subviews, proposal.width ?? .infinity).size }
    func placeSubviews(in b: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        for (s, p) in zip(subviews, place(subviews, b.width).points) { s.place(at: CGPoint(x: b.minX + p.x, y: b.minY + p.y), proposal: .unspecified) }
    }
    private func place(_ views: Subviews, _ width: Double) -> (size: CGSize, points: [CGPoint]) {
        var x = 0.0, y = 0.0, line = 0.0, widest = 0.0, points: [CGPoint] = []
        for v in views {
            let s = v.sizeThatFits(.unspecified)
            if x > 0, x + s.width > width { x = 0; y += line + spacing; line = 0 }
            points.append(CGPoint(x: x, y: y)); x += s.width + spacing; line = max(line, s.height); widest = max(widest, x - spacing)
        }
        return (CGSize(width: width.isFinite ? width : widest, height: y + line), points)
    }
}
