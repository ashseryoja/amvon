import SwiftUI
import Core
import Render

/// Shows a command in plain words and opens the list to pick another.
struct CommandField: View {
    let context: AppContext
    @Binding var command: Command?
    @State private var isOpen = false
    var body: some View {
        let title = command?.title(in: context)
        Button { isOpen = true } label: {
            HStack(spacing: DS.Space.m) {
                Image(systemName: command?.symbol ?? "plus").font(DS.small).foregroundStyle(DS.ink3).frame(width: 18)
                Text(title ?? "Choose an action…").lineLimit(1).truncationMode(.middle).foregroundStyle(command == nil ? DS.ink3 : DS.ink)
                Spacer(minLength: 0); Image(systemName: "chevron.down").font(DS.caption).imageScale(.small).foregroundStyle(DS.ink4)
            }.font(DS.body).padding(.horizontal, DS.Space.m).frame(minHeight: DS.Height.control).background(DS.raised, in: .rect(cornerRadius: DS.Radius.s, style: .continuous)).contentShape(.rect)
        }.buttonStyle(.plain).help(title ?? "Choose what happens").accessibilityLabel("Action").accessibilityValue(title ?? "Not chosen")
            .popover(isPresented: $isOpen, arrowEdge: .bottom) { CommandPicker(context: context) { command = $0; isOpen = false } }
    }
}
