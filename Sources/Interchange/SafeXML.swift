import Foundation

/// A small XML tree for documents of modest size. External entities are never loaded and custom ones are refused.
public final class XMLNode {
    /// Name without its namespace prefix.
    public let name: String
    public let attributes: [String: String]
    public private(set) var children: [XMLNode] = []
    public private(set) var text = ""
    public private(set) weak var parent: XMLNode?
    init(_ name: String, _ attributes: [String: String]) { self.name = name; self.attributes = attributes }

    public func first(_ name: String) -> XMLNode? { children.first { $0.name == name } }
    public func all(_ name: String) -> [XMLNode] { children.filter { $0.name == name } }
    public func at(_ path: String...) -> XMLNode? { path.reduce(self as XMLNode?) { $0?.first($1) } }
    public func descendants(_ name: String) -> [XMLNode] { children.flatMap { ($0.name == name ? [$0] : []) + $0.descendants(name) } }
    public subscript(_ attribute: String) -> String? { attributes[attribute] }

    public static func parse(_ data: Data) throws -> XMLNode {
        let b = Builder()
        try XMLStream.run(data, b)
        guard let root = b.root else { throw XMLStream.Failure.damaged }
        return root
    }
    private final class Builder: NSObject, XMLParserDelegate {
        var root: XMLNode?, stack: [XMLNode] = [], count = 0
        func parser(_ p: XMLParser, didStartElement name: String, namespaceURI: String?, qualifiedName: String?, attributes: [String: String]) {
            count += 1
            guard stack.count < 200, count < 2_000_000 else { p.abortParsing(); return }
            let n = XMLNode(XMLStream.local(name), Dictionary(attributes.map { (XMLStream.local($0.key, keeping: "r"), $0.value) }, uniquingKeysWith: { a, _ in a }))
            if let top = stack.last { top.children.append(n); n.parent = top } else if root == nil { root = n }
            stack.append(n)
        }
        func parser(_ p: XMLParser, didEndElement name: String, namespaceURI: String?, qualifiedName: String?) { if !stack.isEmpty { stack.removeLast() } }
        func parser(_ p: XMLParser, foundCharacters s: String) { stack.last?.text += s }
        func parser(_ p: XMLParser, foundCDATA d: Data) { stack.last?.text += String(data: d, encoding: .utf8) ?? "" }
    }
}

public enum XMLStream {
    public enum Failure: LocalizedError, Equatable {
        case damaged, customEntities
        public var errorDescription: String? {
            switch self { case .damaged: "The XML in this file is damaged."; case .customEntities: "This file defines its own XML entities, which can be used to attack a program, so it was not opened." }
        }
    }
    static func local(_ n: String, keeping prefix: String? = nil) -> String {
        guard let i = n.firstIndex(of: ":") else { return n }
        if let prefix, n[..<i] == prefix { return n }
        return String(n[n.index(after: i)...])
    }
    static func run(_ data: Data, _ delegate: XMLParserDelegate) throws {
        guard !definesEntities(data) else { throw Failure.customEntities }
        let p = XMLParser(data: data)
        p.shouldResolveExternalEntities = false; p.shouldProcessNamespaces = false
        p.delegate = delegate
        guard p.parse() else { throw Failure.damaged }
    }
    /// Looks in the encodings XML may use. The declaration can be hidden behind a long comment, so the whole file is searched.
    private static func definesEntities(_ head: Data) -> Bool {
        let mark = Array("<!ENTITY".utf8)
        return head.range(of: Data(mark)) != nil || head.range(of: Data(mark.flatMap { [$0, 0] })) != nil || head.range(of: Data(mark.flatMap { [0, $0] })) != nil
    }
}

/// Decodes text files of unknown origin: byte order marks first, then UTF-8, then whatever macOS recognises.
public enum TextFile {
    public static func decode(_ d: Data) -> String? {
        if d.isEmpty { return "" }
        if d.starts(with: [0xEF, 0xBB, 0xBF]) { return String(data: d.dropFirst(3), encoding: .utf8) }
        if d.starts(with: [0xFF, 0xFE]) || d.starts(with: [0xFE, 0xFF]) { return String(data: d, encoding: .utf16) }
        if let s = String(data: d, encoding: .utf8) { return s }
        var s: NSString?
        let options: [StringEncodingDetectionOptionsKey: Any] = [.suggestedEncodingsKey: [String.Encoding.windowsCP1251.rawValue, String.Encoding.utf16LittleEndian.rawValue, String.Encoding.windowsCP1252.rawValue], .allowLossyKey: false]
        return NSString.stringEncoding(for: d, encodingOptions: options, convertedString: &s, usedLossyConversion: nil) == 0 ? nil : s as String?
    }
}
