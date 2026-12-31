import AppKit
import Combine
import Core
import ProFormat
import Render
import SwiftUI

/// Main mode “Edit”: slides, canvas, inspector.
struct EditMode: View {
    let context: AppContext
    @StateObject private var keeper: EditorKeeper
    @AppStorage("editor.slidesWidth") private var width = 190.0
    init(_ c: AppContext) { context = c; _keeper = StateObject(wrappedValue: EditorKeeper(c)) }
    var body: some View {
        Group {
            if let e = keeper.editor {
                HStack(spacing: 0) {
                    SlideColumn(editor: e).frame(width: width)
                    Hairline(vertical: true).overlay { ResizeGap($width, in: 140...320) }.zIndex(1)
                    EditorPanes(editor: e)
                }.id(ObjectIdentifier(e))
            } else { EmptyState("square.and.pencil", "No presentation open", hint: "Choose one in Show, then come back to edit it.") { Button("Go to Show") { context.ui.mode = "show" }.buttonStyle(.ds(.primary)) } }
        }.onDisappear {
            keeper.leave()
            // Show mode opens on the slide that was being edited.
            if let e = keeper.editor, let id = e.slideID, e.host.document === context.documents.current, !context.documents.selectedCues.contains(id) { context.documents.selectedCues = [id] }
        }
    }
}
/// The editor for the open presentation, starting on the slide chosen in show mode.
@MainActor final class EditorKeeper: ObservableObject {
    @Published private(set) var editor: SlideEditor?
    private var bag: AnyCancellable?
    init(_ c: AppContext) {
        bag = c.documents.$current.sink { [weak self] d in
            guard let self, d.map({ $0 !== self.editor?.host.document }) ?? (self.editor != nil) else { return }
            self.leave()
            self.editor = d.map { d in SlideEditor(c, DocumentHost(d), slide: d.sequence().map(\.cue.id).first(where: c.documents.selectedCues.contains)) }
        }
    }
    func leave() { editor?.finish() }
}

/// Canvas with its tools, and the inspector with the list of objects.
struct EditorPanes: View {
    @ObservedObject var editor: SlideEditor
    var extra: AnyView?
    @AppStorage("editor.inspectorWidth") private var width = 292.0
    var body: some View {
        HStack(spacing: 0) {
            VStack(spacing: 0) { CanvasBar(editor: editor, extra: extra); Hairline(); CanvasHost(editor: editor) }.frame(minWidth: 360).layoutPriority(1)
            Hairline(vertical: true).overlay { ResizeGap($width, in: 270...420, inverted: true) }.zIndex(1)
            InspectorColumn(editor: editor).frame(width: width)
        }
    }
}

/// Adding objects on the left, help for the canvas on the right.
struct CanvasBar: View {
    @ObservedObject var editor: SlideEditor
    var extra: AnyView?
    @State private var showsOptions = false
    var body: some View {
        HStack(spacing: 2) {
            IconButton("textformat", "Add text") { editor.insertText() }
            Menu { ShapeMenu { editor.insertShape($0, name: $1); editor.commit() }; Divider(); Button { editor.insertLine(); editor.commit() } label: { Label("Line", systemImage: "line.diagonal") } } label: { BarIcon("square.on.circle") }.menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).help("Add a shape").accessibilityLabel("Add a shape")
            IconButton("point.topleft.down.to.point.bottomright.curvepath", "Draw with points", active: editor.tool == .pen) { editor.tool = editor.tool == .pen ? .select : .pen }
            IconButton("scribble", "Draw freehand", active: editor.tool == .freehand) { editor.tool = editor.tool == .freehand ? .select : .freehand }
            IconButton("photo.badge.plus", "Add image or video") { MediaPicker.choose(into: editor) }
            if editor.tool == .pen { Text("Click for corners, drag for curves. Return finishes.").font(DS.small).foregroundStyle(DS.ink3).lineLimit(1).padding(.leading, DS.Space.m) }
            Spacer(minLength: DS.Space.m)
            if let extra { extra.padding(.trailing, DS.Space.s) }
            ZoomMenu(editor: editor)
            IconButton("grid", "Grid, guides and rulers", active: showsOptions) { showsOptions = true }.popover(isPresented: $showsOptions, arrowEdge: .bottom) { CanvasSettings(editor: editor) }
        }.padding(.horizontal, DS.Space.m).frame(height: 44)
    }
}
struct BarIcon: View {
    let symbol: String
    @State private var hovering = false
    init(_ s: String) { symbol = s }
    var body: some View { Image(systemName: symbol).font(.system(size: DS.Height.control * 0.45)).foregroundStyle(hovering ? DS.ink : DS.ink2).frame(width: DS.Height.control, height: DS.Height.control).background(hovering ? DS.pressed : .clear, in: .circle).contentShape(.circle).onHover { hovering = $0 } }
}
struct ZoomMenu: View {
    @ObservedObject var editor: SlideEditor
    @State private var zoom = 0.5
    var body: some View {
        Menu {
            Button("Fit slide") { editor.zoomRequest.send(nil) }; Divider()
            ForEach([0.25, 0.5, 0.75, 1, 1.5, 2, 4], id: \.self) { z in Button("\(Int(z * 100)) %") { editor.zoomRequest.send(z) } }
        } label: { Text("\(Int((zoom * 100).rounded())) %").font(DS.small.monospacedDigit()).foregroundStyle(DS.ink2).frame(minWidth: 44, minHeight: DS.Height.control).contentShape(.rect) }
            .menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden).help("Zoom").accessibilityLabel("Zoom").onReceive(editor.zoomed) { zoom = $0 }.onAppear { zoom = editor.currentZoom }
    }
}
struct CanvasSettings: View {
    @ObservedObject var editor: SlideEditor
    @ObservedObject private var o = CanvasOptions.shared
    var body: some View {
        VStack(alignment: .leading, spacing: DS.Space.m) {
            Toggle("Snap into place", isOn: $o.snaps).help("Hold ⌘ while dragging to move freely"); Toggle("Rulers", isOn: $o.showsRulers); Toggle("Guides", isOn: $o.showsGuides); Toggle("Grid", isOn: $o.showsGrid)
            if o.showsGrid { NumberField("Grid step", o.gridStep, caption: "Grid step", in: 2...500) { o.gridStep = $0 } }
            if o.showsGuides {
                Hairline()
                HStack(spacing: DS.Space.s) {
                    Button("Add guides at the middle") { let s = editor.slide.size; editor.apply("Add guides") { $0.guides += [ProGuide(isVertical: true, position: s.width / 2), ProGuide(isVertical: false, position: s.height / 2)] }; editor.commit() }.buttonStyle(.ds(.outline))
                }
                if !editor.slide.guides.isEmpty {
                    HStack(spacing: DS.Space.s) {
                        Button("Remove guides") { editor.apply("Remove guides") { $0.guides = [] }; editor.commit() }.buttonStyle(.ds())
                        if let d = editor.host.document, d.content.cues.count > 1 { Button("Use on all slides") { let g = editor.slide.guides; d.step("Guides on all slides") { SlideTools.eachSlide(&$0) { $0.guides = g } } }.buttonStyle(.ds()) }
                    }
                }
                Text("Drag from a ruler to add a guide.").font(DS.caption).foregroundStyle(DS.ink3).fixedSize(horizontal: false, vertical: true)
            }
        }.toggleStyle(.ds).padding(DS.Space.xl).frame(width: 268).preferredColorScheme(.dark).foregroundStyle(DS.ink)
    }
}

// MARK: Slides
struct SlideColumn: View {
    @ObservedObject var editor: SlideEditor
    var rename: ((String, String) -> Void)?
    var move: ((String, Int) -> Void)?
    @State private var renaming: String?
    @State private var newName = ""
    var body: some View {
        VStack(spacing: 0) {
            PanelHeader("Slides", detail: "\(editor.slides.count)") { if editor.host.canAddSlides { IconButton("plus", "Add slide") { editor.addSlide() } } }
            ScrollViewReader { r in
                ScrollView {
                    LazyVStack(alignment: .leading, spacing: DS.Space.m) {
                        ForEach(Array(editor.slides.enumerated()), id: \.element.id) { i, s in
                            if i == 0 || editor.slides[i - 1].sectionID != s.sectionID, !s.section.isEmpty { HStack(spacing: DS.Space.s) { if let c = s.color { Circle().fill(c.ui).frame(width: 7, height: 7) }; Text(s.section).font(DS.small).foregroundStyle(DS.ink2).lineLimit(1) }.padding(.top, i == 0 ? 0 : DS.Space.s) }
                            cell(i, s).id(s.id)
                        }
                    }.padding(.horizontal, DS.Space.l).padding(.bottom, DS.Space.l)
                }.onAppear { r.scrollTo(editor.slideID, anchor: .center) }.onChange(of: editor.slideID) { withAnimation(DS.Motion.base) { r.scrollTo(editor.slideID) } }
            }
        }
        .alert("Slide name", isPresented: Binding(get: { renaming != nil }, set: { if !$0 { renaming = nil } })) { TextField("Name", text: $newName); Button("Cancel", role: .cancel) {}; Button("Rename") { if let r = renaming { rename?(r, newName) } } }
    }
    private func cell(_ i: Int, _ s: HostSlide) -> some View {
        Button { editor.show(s.id) } label: {
            VStack(alignment: .leading, spacing: 3) {
                SlidePicture(slide: LiveValues(editor.context).withTimers(s.id == editor.slideID ? editor.slide : s.slide), width: 200, media: editor.context.workspace.mediaURL).dsCard(selected: s.id == editor.slideID).opacity(s.isEnabled ? 1 : 0.32)
                HStack(spacing: DS.Space.xs) {
                    Text("\(i + 1)").font(DS.caption.monospacedDigit()).foregroundStyle(DS.ink3); if !s.name.isEmpty { Text(s.name).font(DS.caption).foregroundStyle(DS.ink2).lineLimit(1) }; Spacer(minLength: 0)
                    if s.slide.elements.contains(where: { !$0.isHidden && RichText.overflows($0) }) { Image(systemName: "exclamationmark.triangle").font(DS.caption).foregroundStyle(DS.warn).help("Text does not fit its box").accessibilityLabel("Text does not fit its box") }
                }
            }
        }.buttonStyle(.plain).accessibilityLabel("Slide \(i + 1) \(s.name)").accessibilityAddTraits(s.id == editor.slideID ? .isSelected : [])
            .contextMenu {
                if editor.host.canAddSlides {
                    Button("Add slide after") { editor.show(s.id); editor.addSlide() }; Button("Duplicate slide") { editor.show(s.id); editor.addSlide(copying: true) }
                    SlideClipButtons(editor: editor, id: s.id)
                    if rename != nil { Button("Rename…") { newName = s.name; renaming = s.id } }
                    if let move { Button("Move up") { move(s.id, -1) }.disabled(i == 0); Button("Move down") { move(s.id, 1) }.disabled(i == editor.slides.count - 1) }
                    Divider(); Button("Delete slide", role: .destructive) { editor.show(s.id); editor.deleteSlide() }.disabled(editor.slides.count < 2)
                }
            }
    }
}

/// Looks at the pasteboard only when the menu opens.
private struct SlideClipButtons: View {
    let editor: SlideEditor, id: String
    var body: some View {
        if editor.host.document != nil { Button("Copy slide") { editor.copySlide(id) } }
        Button("Paste after") { editor.show(id); editor.pasteSlides() }.disabled(!SlideClip.isOn())
    }
}

// MARK: Inspector
enum InspectorTab: String, Hashable { case text, shape, build, slide }
struct InspectorColumn: View {
    @ObservedObject var editor: SlideEditor
    @State var tab: InspectorTab = .slide
    /// What the operator looked at last for an object: Text or Shape. The next one opens on it.
    @AppStorage("editor.objectTab") private var last = InspectorTab.text
    private var chosen: Binding<InspectorTab> { Binding { tab } set: { tab = $0; if $0 == .text || $0 == .shape { last = $0 } } }
    @AppStorage("editor.objectsHeight") private var height = 180.0
    var body: some View {
        VStack(spacing: 0) {
            let empty = editor.selection.isEmpty
            Group {
                if empty { Segments(chosen, [.init(.slide, "Slide", symbol: "rectangle"), .init(.build, "Builds", symbol: "sparkles.rectangle.stack")]) }
                else { Segments(chosen, [.init(.text, "Text", symbol: "textformat"), .init(.shape, "Shape", symbol: "square.on.circle"), .init(.build, "Builds", symbol: "sparkles.rectangle.stack")], iconsOnly: false) }
            }.frame(height: 44)
            Hairline()
            ScrollView {
                Group {
                    switch tab {
                    case .text: TextInspector(editor: editor)
                    case .shape: ShapeInspector(editor: editor)
                    case .build: BuildInspector(editor: editor)
                    case .slide: SlideInspector(editor: editor)
                    }
                }.frame(maxWidth: .infinity, alignment: .leading).padding(DS.Space.l).disabled(editor.slideID == nil || !empty && editor.selected.allSatisfy(\.isLocked) && tab != .shape && tab != .build)
            }
            Hairline().overlay { ResizeGap($height, in: 90...520, vertical: false, inverted: true) }.zIndex(1)
            ObjectList(editor: editor).frame(height: height)
        }.environment(\.leaving, editor.leaving).onAppear { settle() }.onChange(of: editor.selection) { settle() }
    }
    /// Shows the inspector that fits what is selected, unless the chosen one still does.
    private func settle() {
        let s = editor.selected, words = s.contains(where: \.isTextBox)
        if s.isEmpty { if tab == .text || tab == .shape { tab = .slide } } else if tab == .slide { tab = words ? last : .shape } else if tab == .text, !words { tab = .shape }
    }
}

/// Objects of the slide, front first.
struct ObjectList: View {
    @ObservedObject var editor: SlideEditor
    var body: some View {
        VStack(spacing: 0) {
            HStack { SectionLabel("Objects"); Text("\(editor.elements.count)").font(DS.caption.monospacedDigit()).foregroundStyle(DS.ink4) }.padding(.horizontal, DS.Space.l).frame(height: 30)
            if editor.elements.isEmpty { Text("Nothing on this slide yet.").font(DS.small).foregroundStyle(DS.ink3).frame(maxWidth: .infinity, maxHeight: .infinity) }
            ScrollView { LazyVStack(spacing: 1) { ForEach(editor.elements.reversed()) { e in Row(editor: editor, e: e) } }.padding(.horizontal, DS.Space.s).padding(.bottom, DS.Space.s) }
        }
    }
    private struct Row: View {
        @ObservedObject var editor: SlideEditor
        let e: ProElement
        @State private var hovering = false
        private func flip(_ name: String, _ f: @escaping (inout ProElement) -> Void) { editor.apply(name) { $0.edit(e.id, f) }; editor.commit() }
        var body: some View {
            let on = editor.selection.contains(e.id)
            HStack(spacing: DS.Space.m) {
                Image(systemName: e.symbol).font(DS.small).foregroundStyle(DS.ink3).frame(width: 16)
                Text(e.title).lineLimit(1).opacity(e.isHidden ? 0.4 : 1); Spacer(minLength: 0)
                if !e.bounds.intersects(CGRect(x: 0, y: 0, width: editor.slide.size.width, height: editor.slide.size.height)) { Image(systemName: "rectangle.portrait.and.arrow.right").font(DS.caption).foregroundStyle(DS.warn).help("Outside the slide, so nobody sees it").accessibilityLabel("Outside the slide") }
                if e.isLocked || hovering { IconButton(e.isLocked ? "lock.fill" : "lock.open", e.isLocked ? "Unlock" : "Lock", size: 24) { flip(e.isLocked ? "Unlock" : "Lock") { $0.isLocked.toggle() } } }
                if e.isHidden || hovering { IconButton(e.isHidden ? "eye.slash" : "eye", e.isHidden ? "Show" : "Hide", size: 24) { flip(e.isHidden ? "Show" : "Hide") { $0.isHidden.toggle() } } }
            }.dsRow(selected: on).onHover { hovering = $0 }
                .onTapGesture { let m = NSEvent.modifierFlags; editor.endTyping(); if m.contains(.command) || m.contains(.shift) { if on { editor.selection.remove(e.id) } else { editor.selection.insert(e.id) } } else { editor.selection = [e.id] } }
                .draggable("object:" + e.id).dropDestination(for: String.self) { d, _ in guard let id = d.first?.dropPrefix("object:") else { return false }; editor.move(id, before: e.id); editor.commit(); return true }
                .accessibilityElement(children: .combine).accessibilityAddTraits(on ? [.isButton, .isSelected] : .isButton).accessibilityAction { editor.selection = [e.id] }
                .contextMenu { ForEach(Array((EditorCommand.arrange.prefix(8) + EditorCommand.style).enumerated()), id: \.offset) { _, i in Button(i.title) { if !on { editor.selection = [e.id] }; if i.isEnabled(editor) { i.run(editor); editor.commit() } } } }
        }
    }
}
