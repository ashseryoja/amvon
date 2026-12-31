import Core
import SwiftUI

/// The message for the operator, floating at the foot of a window. It covers a little and moves nothing.
public struct NoticeView: View {
    @ObservedObject var notices: Notices
    @Environment(\.accessibilityReduceMotion) private var still
    public init(_ n: Notices) { notices = n }
    public var body: some View {
        ZStack(alignment: .bottom) {
            if let n = notices.current {
                HStack(spacing: DS.Space.m) {
                    Image(systemName: n.isError ? "exclamationmark.triangle" : "checkmark.circle").foregroundStyle(n.isError ? DS.bad : DS.good)
                    Text(n.text).foregroundStyle(DS.ink).lineLimit(4).multilineTextAlignment(.leading).frame(maxWidth: 560, alignment: .leading).fixedSize()
                    if let b = n.button { Button(b) { notices.current = nil; n.action?() }.buttonStyle(.ds(.outline)) }
                    IconButton("xmark", "Dismiss", size: 28) { notices.current = nil }
                }.font(DS.body).padding(.leading, DS.Space.l).padding(.trailing, DS.Space.s).padding(.vertical, DS.Space.s).frame(minHeight: 44)
                    .dsFloat().padding(DS.Space.xxl).id(n.id).transition(.move(edge: .bottom).combined(with: .opacity)).accessibilityElement(children: .contain)
            }
        }.frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .bottom).animation(still ? nil : DS.Motion.base, value: notices.current?.id)
    }
}
