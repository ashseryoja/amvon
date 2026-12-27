import Core
import ProFormat
import Render
import SwiftUI

extension Core.Transition.Kind {
    var name: String {
        switch self { case .cut: "Cut"; case .dissolve: "Dissolve"; case .fadeThroughBlack: "Through black"; case .slideLeft: "Push left"; case .slideRight: "Push right"; case .slideUp: "Push up"; case .slideDown: "Push down"; case .zoom: "Zoom"; case .wipe: "Wipe" }
    }
}
struct TransitionFields: View {
    let transition: Core.Transition, inherits: String?, isInherited: Bool, set: (Core.Transition?) -> Void
    init(_ t: Core.Transition, inherits: String? = nil, isInherited: Bool = false, set: @escaping (Core.Transition?) -> Void) { transition = t; self.inherits = inherits; self.isInherited = isInherited; self.set = set }
    var body: some View {
        HStack(spacing: DS.Space.s) {
            MenuField("Transition", isInherited ? inherits ?? "" : transition.kind.name) {
                if let inherits { Button { set(nil) } label: { if isInherited { Label(inherits, systemImage: "checkmark") } else { Text(inherits) } }; Divider() }
                ForEach(Core.Transition.Kind.allCases, id: \.self) { k in
                    Button { set(Core.Transition(k, duration: k == .cut ? 0 : transition.duration > 0 ? transition.duration : 0.5)) } label: { if !isInherited, k == transition.kind { Label(k.name, systemImage: "checkmark") } else { Text(k.name) } }
                }
            }
            if !isInherited, transition.kind != .cut { NumberField("", label: "Duration", transition.duration, unit: "s", in: 0.05...60, step: 0.1, digits: 2) { set(Core.Transition(transition.kind, duration: $0)) }.frame(width: 76) }
        }
    }
}

/// How the selected objects come and go, and the order in which the slide builds up.
struct BuildInspector: View {
    @ObservedObject var editor: SlideEditor
    private struct Step: Identifiable { var id: String, element: ProElement, isIn: Bool, build: ProBuild }

    private var steps: [Step] {
        let all = editor.elements.flatMap { e in [e.buildIn.map { Step(id: $0.id, element: e, isIn: true, build: $0) }, e.buildOut.map { Step(id: $0.id, element: e, isIn: false, build: $0) }].compactMap { $0 } }
        let order = editor.slide.buildOrder
        return order.compactMap { id in all.first { $0.id.caseInsensitiveCompare(id) == .orderedSame } } + all.filter { s in !order.contains { $0.caseInsensitiveCompare(s.id) == .orderedSame } }
    }
    var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.xl) {
            if editor.selection.isEmpty { Text("Select an object to choose how it appears.").font(DS.small).foregroundStyle(DS.ink3) } else { side("Appear", true); Hairline(); side("Disappear", false); Hairline() }
            order
        }
    }
    @ViewBuilder private func side(_ title: String, _ isIn: Bool) -> some View {
        let first = editor.selected.lazy.compactMap { isIn ? $0.buildIn : $0.buildOut }.first
        SwitchGroup(title, first != nil) { on in Self.setBuilds(editor, isIn, on) } content: {
            if let b = first {
                TransitionFields(b.transition) { t in if let t { change(isIn, title) { $0.transition = t } } }
                Choice("Start", b.start, [(.onClick, "On click"), (.withPrevious, "With the one before"), (.afterPrevious, "After the one before"), (.withSlide, "With the slide")]) { v in change(isIn, title) { $0.start = v } }
                NumberField("Delay", b.delay, unit: "s", in: 0...600, step: 0.1, digits: 2) { v in change(isIn, title) { $0.delay = v } }
            }
        }
    }
    private func change(_ isIn: Bool, _ name: String, _ f: @escaping (inout ProBuild) -> Void) {
        editor.applySelected(name, includingLocked: true) { e in if isIn { if var b = e.buildIn { f(&b); e.buildIn = b } } else if var b = e.buildOut { f(&b); e.buildOut = b } }
    }
    /// Adds or removes builds and keeps the slide's order list in step.
    static func setBuilds(_ editor: SlideEditor, _ isIn: Bool, _ on: Bool) {
        let ids = editor.selection
        editor.apply(on ? "Add build" : "Remove build") { s in
            var order = Self.fullOrder(s), list = s.elements
            for i in list.indices where ids.contains(list[i].id) {
                let old = isIn ? list[i].buildIn : list[i].buildOut
                if on, old == nil { let b = ProBuild(); if isIn { list[i].buildIn = b } else { list[i].buildOut = b }; order.append(b.id) }
                if !on, let old { if isIn { list[i].buildIn = nil } else { list[i].buildOut = nil }; order.removeAll { $0 == old.id } }
            }
            s.elements = list; s.buildOrder = order
        }
    }
    /// The stored order, completed with builds it does not mention.
    static func fullOrder(_ s: ProSlide) -> [String] {
        let all = s.elements.flatMap { [$0.buildIn?.id, $0.buildOut?.id].compactMap { $0 } }, known = s.buildOrder.filter(all.contains)
        return known + all.filter { !known.contains($0) }
    }
    static func move(_ editor: SlideEditor, _ id: String, before target: String?) {
        editor.apply("Build order") { s in
            var o = fullOrder(s); guard id != target, let i = o.firstIndex(of: id) else { return }
            o.remove(at: i); o.insert(id, at: target.flatMap { o.firstIndex(of: $0) } ?? o.count); s.buildOrder = o
        }
    }
    @ViewBuilder private var order: some View {
        let list = steps
        PropertyGroup("Order") {
            if list.isEmpty { Text("Everything appears with the slide.").font(DS.small).foregroundStyle(DS.ink3) }
            VStack(spacing: 2) {
                ForEach(Array(list.enumerated()), id: \.element.id) { i, s in
                    Button { editor.selection = [s.element.id] } label: {
                        HStack(spacing: DS.Space.s) {
                            Text("\(i + 1)").font(DS.caption.monospacedDigit()).foregroundStyle(DS.ink4).frame(width: 16)
                            Image(systemName: s.isIn ? "arrow.right.to.line" : "arrow.left.to.line").font(DS.caption).foregroundStyle(DS.ink3)
                            Text(s.element.title).lineLimit(1); Spacer(minLength: 4)
                            Image(systemName: [.onClick: "cursorarrow.click", .withPrevious: "equal", .afterPrevious: "arrow.turn.down.right", .withSlide: "rectangle.on.rectangle"][s.build.start]!).font(DS.caption).foregroundStyle(DS.ink3)
                        }.dsRow(selected: editor.selection.contains(s.element.id))
                    }.buttonStyle(.plain).accessibilityLabel("\(i + 1). \(s.element.title) \(s.isIn ? "appears" : "disappears")")
                        .draggable("build:" + s.id).dropDestination(for: String.self) { d, _ in guard let id = d.first?.dropPrefix("build:") else { return false }; Self.move(editor, id, before: s.id); editor.commit(); return true }
                        .contextMenu {
                            Button("Move up") { if i > 0 { Self.move(editor, s.id, before: list[i - 1].id) } }.disabled(i == 0)
                            Button("Move down") { Self.move(editor, s.id, before: i + 2 < list.count ? list[i + 2].id : nil) }.disabled(i == list.count - 1)
                        }
                }
            }
        }
    }
}
extension String { func dropPrefix(_ p: String) -> String? { hasPrefix(p) ? String(dropFirst(p.count)) : nil } }
