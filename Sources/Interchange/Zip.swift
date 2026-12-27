import Foundation
import zlib

public enum ArchiveError: LocalizedError, Equatable {
    case notAnArchive, damaged(String), unsafePath(String), tooLarge(String), encrypted(String), unsupported(String), missing(String)
    public var errorDescription: String? {
        switch self {
        case .notAnArchive: "This is not a valid archive, or it is cut off."
        case .damaged(let n): "“\(n)” inside the archive is damaged."
        case .unsafePath(let n): "The archive tries to write outside its own folder (“\(n.prefix(80))”), so it was not opened."
        case .tooLarge(let n): "“\(n)” unpacks to an unreasonable size, so it was not opened."
        case .encrypted(let n): "“\(n)” is protected with a password."
        case .unsupported(let n): "“\(n)” uses a compression method this app cannot read."
        case .missing(let n): "“\(n)” is missing from the archive."
        }
    }
}

/// Reads ZIP files without trusting them: sizes, offsets, paths and checksums are all verified, and links are refused.
public final class ZipReader {
    public struct Limits: Sendable {
        /// `ratio` applies to entries that unpack to more than 16 MB.
        public var entries = 50_000, memoryEntry: Int64 = 512 << 20, fileEntry: Int64 = 64 << 30, total: Int64 = 128 << 30, ratio: Int64 = 300
        public init() {}
    }
    public struct Entry: Sendable, Equatable {
        public let name: String, size: Int64, packed: Int64, crc: UInt32, method: UInt16, encrypted: Bool, isLink: Bool
        let offset: Int64
        public var isDirectory: Bool { name.hasSuffix("/") }
        /// The entry's path if it stays inside the folder it is unpacked to.
        public var safePath: String? { ZipReader.safePath(name) }
    }
    public let entries: [Entry]
    private let data: Data, limits: Limits
    private let index: [String: Int]

    public convenience init(url: URL, limits: Limits = Limits()) throws { try self.init(data: Data(contentsOf: url, options: .mappedIfSafe), limits: limits) }
    public init(data: Data, limits: Limits = Limits()) throws {
        self.data = data; self.limits = limits
        let n = Int64(data.count)
        func u16(_ at: Int64) -> Int64 { at >= 0 && at + 2 <= n ? Int64(data[data.startIndex + Int(at)]) | Int64(data[data.startIndex + Int(at) + 1]) << 8 : -1 }
        func u32(_ at: Int64) -> Int64 { let a = u16(at), b = u16(at + 2); return a < 0 || b < 0 ? -1 : a | b << 16 }
        func u64(_ at: Int64) -> Int64 { let a = u32(at), b = u32(at + 4); return a < 0 || b < 0 || b >= 1 << 31 ? -1 : a | b << 32 }
        // End record: the last one within the longest allowed comment.
        var end: Int64 = -1, p = n - 22
        while p >= 0, p >= n - 65_557 { if u32(p) == 0x0605_4b50 { end = p; break }; p -= 1 }
        guard end >= 0 else { throw ArchiveError.notAnArchive }
        var count = u16(end + 10), dirSize = u32(end + 12), dir = u32(end + 16)
        if u32(end - 20) == 0x0706_4b50 {
            var z = u64(end - 12)
            if u32(z) != 0x0606_4b50 { z = end - 20 - 56 } // some writers store a wrong offset
            if u32(z) == 0x0606_4b50 { count = u64(z + 32); dirSize = u64(z + 40); dir = u64(z + 48) }
        }
        guard count >= 0, count <= limits.entries else { throw ArchiveError.tooLarge("The list of files") }
        if count > 0, u32(dir) != 0x0201_4b50 { dir = end - dirSize }
        var list: [Entry] = [], total: Int64 = 0
        for _ in 0..<count {
            guard dir >= 0, u32(dir) == 0x0201_4b50 else { throw ArchiveError.notAnArchive }
            let flags = u16(dir + 8), nameLength = u16(dir + 28), extraLength = u16(dir + 30), commentLength = u16(dir + 32)
            guard dir + 46 + nameLength + extraLength + commentLength <= n else { throw ArchiveError.notAnArchive }
            let raw = data.subdata(in: data.startIndex + Int(dir + 46)..<data.startIndex + Int(dir + 46 + nameLength))
            let name = String(data: raw, encoding: .utf8) ?? String(data: raw, encoding: .init(rawValue: CFStringConvertEncodingToNSStringEncoding(CFStringEncoding(CFStringEncodings.dosLatinUS.rawValue)))) ?? ""
            var packed = u32(dir + 20), size = u32(dir + 24), offset = u32(dir + 42)
            var x = dir + 46 + nameLength; let xEnd = x + extraLength
            while x + 4 <= xEnd {
                let id = u16(x), length = u16(x + 2)
                if id == 1 {
                    var q = x + 4
                    if size == 0xFFFF_FFFF { size = u64(q); q += 8 }
                    if packed == 0xFFFF_FFFF { packed = u64(q); q += 8 }
                    if offset == 0xFFFF_FFFF { offset = u64(q) }
                }
                x += 4 + length
            }
            guard size >= 0, packed >= 0, offset >= 0, offset < n else { throw ArchiveError.damaged(name) }
            total += size
            guard size <= limits.fileEntry, total <= limits.total else { throw ArchiveError.tooLarge(name) }
            guard size < 16 << 20 || size / max(packed, 1) <= limits.ratio else { throw ArchiveError.tooLarge(name) }
            let madeByUnix = u16(dir + 4) >> 8 == 3 || u16(dir + 4) >> 8 == 19
            list.append(Entry(name: name, size: size, packed: packed, crc: UInt32(truncatingIfNeeded: u32(dir + 16)), method: UInt16(u16(dir + 10)), encrypted: flags & 1 != 0,
                              isLink: madeByUnix && (u32(dir + 38) >> 16) & 0xF000 == 0xA000, offset: offset))
            dir += 46 + nameLength + extraLength + commentLength
        }
        entries = list
        index = Dictionary(list.enumerated().map { ($1.name, $0) }, uniquingKeysWith: { a, _ in a })
    }
    public func entry(_ name: String) -> Entry? { index[name].map { entries[$0] } }
    /// Refuses archives with a path that leaves the folder, before anything is written.
    public func checkPaths() throws { for e in entries where e.safePath == nil || e.isLink { throw ArchiveError.unsafePath(e.name) } }

    public static func safePath(_ name: String) -> String? {
        let s = name.replacingOccurrences(of: "\\", with: "/")
        guard !s.isEmpty, s.utf8.count <= 1024, !s.hasPrefix("/"), !s.contains("\0") else { return nil }
        let parts = s.split(separator: "/").map(String.init).filter { $0 != "." }
        guard !parts.isEmpty, !parts.contains(".."), parts.allSatisfy({ $0.utf8.count <= 255 }), parts[0].range(of: "^[A-Za-z]:", options: .regularExpression) == nil else { return nil }
        return parts.joined(separator: "/")
    }

    public func data(_ name: String) throws -> Data {
        guard let e = entry(name) else { throw ArchiveError.missing(name) }
        return try data(e)
    }
    public func data(_ e: Entry) throws -> Data {
        guard e.size <= limits.memoryEntry else { throw ArchiveError.tooLarge(e.name) }
        var out = Data(); out.reserveCapacity(Int(min(e.size, 8 << 20)))
        try unpack(e) { out.append($0) }
        return out
    }
    /// Unpacks to a file; nothing is left behind if the entry turns out to be damaged.
    public func extract(_ e: Entry, to url: URL) throws {
        try FileManager.default.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
        let part = url.deletingLastPathComponent().appendingPathComponent(".amvon-\(UUID().uuidString).part")
        FileManager.default.createFile(atPath: part.path, contents: nil)
        do {
            let h = try FileHandle(forWritingTo: part)
            do { try unpack(e) { try h.write(contentsOf: $0) } } catch { try? h.close(); throw error }
            try h.close()
            if FileManager.default.fileExists(atPath: url.path) { _ = try FileManager.default.replaceItemAt(url, withItemAt: part) } else { try FileManager.default.moveItem(at: part, to: url) }
        } catch { try? FileManager.default.removeItem(at: part); throw error }
    }
    private func unpack(_ e: Entry, _ sink: (Data) throws -> Void) throws {
        guard !e.encrypted else { throw ArchiveError.encrypted(e.name) }
        let b = data.startIndex, n = Int64(data.count)
        guard e.offset + 30 <= n, data[b + Int(e.offset)] == 0x50, data[b + Int(e.offset) + 1] == 0x4b, data[b + Int(e.offset) + 2] == 3, data[b + Int(e.offset) + 3] == 4 else { throw ArchiveError.damaged(e.name) }
        func u16(_ at: Int64) -> Int64 { Int64(data[b + Int(at)]) | Int64(data[b + Int(at) + 1]) << 8 }
        let start = e.offset + 30 + u16(e.offset + 26) + u16(e.offset + 28)
        guard start + e.packed <= n else { throw ArchiveError.damaged(e.name) }
        var crc = crc32(0, nil, 0), written: Int64 = 0
        func emit(_ d: Data) throws {
            written += Int64(d.count)
            guard written <= e.size else { throw ArchiveError.tooLarge(e.name) } // unpacks to more than it declared
            crc = d.withUnsafeBytes { crc32(crc, $0.bindMemory(to: Bytef.self).baseAddress, uInt(d.count)) }
            try sink(d)
        }
        let chunk: Int64 = 1 << 20
        switch e.method {
        case 0:
            guard e.packed == e.size else { throw ArchiveError.damaged(e.name) }
            var p = start
            while p < start + e.packed { let q = min(p + chunk, start + e.packed); try emit(data.subdata(in: b + Int(p)..<b + Int(q))); p = q }
        case 8:
            var z = z_stream()
            guard inflateInit2_(&z, -15, ZLIB_VERSION, Int32(MemoryLayout<z_stream>.size)) == Z_OK else { throw ArchiveError.damaged(e.name) }
            defer { inflateEnd(&z) }
            var p = start, status = Z_OK, out = [UInt8](repeating: 0, count: Int(chunk))
            while status != Z_STREAM_END {
                guard p < start + e.packed else { throw ArchiveError.damaged(e.name) }
                let q = min(p + chunk, start + e.packed)
                var input = [UInt8](data.subdata(in: b + Int(p)..<b + Int(q)))
                p = q
                try input.withUnsafeMutableBufferPointer { inp in
                    z.next_in = inp.baseAddress; z.avail_in = uInt(inp.count)
                    repeat {
                        let got = out.withUnsafeMutableBufferPointer { o -> Int in
                            z.next_out = o.baseAddress; z.avail_out = uInt(o.count)
                            status = inflate(&z, Z_NO_FLUSH)
                            return o.count - Int(z.avail_out)
                        }
                        guard status == Z_OK || status == Z_STREAM_END || (status == Z_BUF_ERROR && got == 0) else { throw ArchiveError.damaged(e.name) }
                        if got > 0 { try emit(Data(out[0..<got])) }
                    } while status == Z_OK && (z.avail_in > 0 || z.avail_out == 0)
                }
            }
        default: throw ArchiveError.unsupported(e.name)
        }
        guard written == e.size, UInt32(truncatingIfNeeded: crc) == e.crc else { throw ArchiveError.damaged(e.name) }
    }
}

/// Writes a ZIP next to its destination and moves it into place only when it is complete.
public final class ZipWriter {
    private struct Record { let name: Data; let crc: UInt32; let packed, size, offset: Int64; let method: UInt16; let time: UInt32 }
    private let destination: URL, part: URL, handle: FileHandle
    private var records: [Record] = [], names: Set<String> = [], position: Int64 = 0, finished = false
    /// Already compressed kinds of file, which are stored as they are.
    private static let packedKinds: Set<String> = ["jpg", "jpeg", "png", "gif", "heic", "webp", "mp4", "mov", "m4v", "avi", "mkv", "mp3", "m4a", "aac", "flac", "zip", "pdf", "docx", "pptx"]

    public init(_ url: URL) throws {
        destination = url
        part = url.deletingLastPathComponent().appendingPathComponent(".amvon-\(UUID().uuidString).part")
        guard FileManager.default.createFile(atPath: part.path, contents: nil) else { throw CocoaError(.fileWriteNoPermission, userInfo: [NSFilePathErrorKey: url.path]) }
        handle = try FileHandle(forWritingTo: part)
    }
    deinit { if !finished { try? handle.close(); try? FileManager.default.removeItem(at: part) } }
    public func cancel() { guard !finished else { return }; finished = true; try? handle.close(); try? FileManager.default.removeItem(at: part) }

    public func add(_ data: Data, as name: String) throws {
        var rest = data[...]
        try add(name, size: Int64(data.count), date: Date()) { let d = rest.prefix(1 << 20); rest = rest.dropFirst(d.count); return Data(d) }
    }
    public func add(file: URL, as name: String) throws {
        let v = try file.resourceValues(forKeys: [.fileSizeKey, .contentModificationDateKey])
        let h = try FileHandle(forReadingFrom: file); defer { try? h.close() }
        try add(name, size: Int64(v.fileSize ?? 0), date: v.contentModificationDate ?? Date()) { try h.read(upToCount: 1 << 20) ?? Data() }
    }
    private func add(_ name: String, size expected: Int64, date: Date, _ next: () throws -> Data) throws {
        precondition(!finished)
        guard ZipReader.safePath(name) == name else { throw ArchiveError.unsafePath(name) }
        guard names.insert(name).inserted else { throw ArchiveError.damaged(name) }
        let method: UInt16 = expected == 0 || Self.packedKinds.contains((name as NSString).pathExtension.lowercased()) ? 0 : 8
        let nameData = Data(name.utf8), offset = position, time = Self.dos(date)
        // Room for 64-bit sizes is always reserved, so the header can be completed after the data is known.
        func header(_ crc: UInt32, _ packed: Int64, _ size: Int64) -> Data {
            var h = Data()
            h.le(UInt32(0x0403_4b50)); h.le(UInt16(45)); h.le(UInt16(0x0800)); h.le(method); h.le(time); h.le(crc)
            h.le(UInt32.max); h.le(UInt32.max); h.le(UInt16(nameData.count)); h.le(UInt16(20)); h.append(nameData)
            h.le(UInt16(1)); h.le(UInt16(16)); h.le(UInt64(size)); h.le(UInt64(packed))
            return h
        }
        let placeholder = header(0, 0, 0)
        try handle.write(contentsOf: placeholder); position += Int64(placeholder.count)
        var crc = crc32(0, nil, 0), size: Int64 = 0, packed: Int64 = 0
        var z = z_stream()
        if method == 8 { guard deflateInit2_(&z, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY, ZLIB_VERSION, Int32(MemoryLayout<z_stream>.size)) == Z_OK else { throw CocoaError(.fileWriteUnknown) } }
        defer { if method == 8 { deflateEnd(&z) } }
        var out = [UInt8](repeating: 0, count: 1 << 18), done = false
        while !done {
            let d = try next()
            done = d.isEmpty
            size += Int64(d.count)
            crc = d.withUnsafeBytes { crc32(crc, $0.bindMemory(to: Bytef.self).baseAddress, uInt(d.count)) }
            if method == 0 { try handle.write(contentsOf: d); packed += Int64(d.count); continue }
            var input = [UInt8](d)
            try input.withUnsafeMutableBufferPointer { inp in
                z.next_in = inp.baseAddress; z.avail_in = uInt(inp.count)
                repeat {
                    let got = out.withUnsafeMutableBufferPointer { o -> Int in
                        z.next_out = o.baseAddress; z.avail_out = uInt(o.count)
                        deflate(&z, done ? Z_FINISH : Z_NO_FLUSH)
                        return o.count - Int(z.avail_out)
                    }
                    if got > 0 { try handle.write(contentsOf: Data(out[0..<got])); packed += Int64(got) }
                } while z.avail_out == 0
            }
        }
        position += packed
        let c = UInt32(truncatingIfNeeded: crc)
        try handle.seek(toOffset: UInt64(offset)); try handle.write(contentsOf: header(c, packed, size)); try handle.seek(toOffset: UInt64(position))
        records.append(Record(name: nameData, crc: c, packed: packed, size: size, offset: offset, method: method, time: time))
    }
    public func finish() throws {
        let start = position
        var dir = Data()
        for r in records {
            let big = r.size >= 0xFFFF_FFFF || r.packed >= 0xFFFF_FFFF || r.offset >= 0xFFFF_FFFF
            dir.le(UInt32(0x0201_4b50)); dir.le(UInt16(45)); dir.le(UInt16(45)); dir.le(UInt16(0x0800)); dir.le(r.method); dir.le(r.time); dir.le(r.crc)
            dir.le(big ? UInt32.max : UInt32(r.packed)); dir.le(big ? UInt32.max : UInt32(r.size)); dir.le(UInt16(r.name.count)); dir.le(UInt16(big ? 28 : 0))
            dir.le(UInt16(0)); dir.le(UInt16(0)); dir.le(UInt16(0)); dir.le(UInt32(0)); dir.le(big ? UInt32.max : UInt32(r.offset)); dir.append(r.name)
            if big { dir.le(UInt16(1)); dir.le(UInt16(24)); dir.le(UInt64(r.size)); dir.le(UInt64(r.packed)); dir.le(UInt64(r.offset)) }
        }
        let size = Int64(dir.count), big = records.count >= 0xFFFF || start >= 0xFFFF_FFFF
        if big {
            dir.le(UInt32(0x0606_4b50)); dir.le(UInt64(44)); dir.le(UInt16(45)); dir.le(UInt16(45)); dir.le(UInt32(0)); dir.le(UInt32(0))
            dir.le(UInt64(records.count)); dir.le(UInt64(records.count)); dir.le(UInt64(size)); dir.le(UInt64(start))
            dir.le(UInt32(0x0706_4b50)); dir.le(UInt32(0)); dir.le(UInt64(start + size)); dir.le(UInt32(1))
        }
        let n = big ? UInt16.max : UInt16(records.count)
        dir.le(UInt32(0x0605_4b50)); dir.le(UInt16(0)); dir.le(UInt16(0)); dir.le(n); dir.le(n); dir.le(big ? UInt32.max : UInt32(size)); dir.le(big ? UInt32.max : UInt32(start)); dir.le(UInt16(0))
        try handle.write(contentsOf: dir); try handle.synchronize(); try handle.close()
        finished = true
        do {
            if FileManager.default.fileExists(atPath: destination.path) { _ = try FileManager.default.replaceItemAt(destination, withItemAt: part) } else { try FileManager.default.moveItem(at: part, to: destination) }
        } catch { try? FileManager.default.removeItem(at: part); throw error }
    }
    private static func dos(_ d: Date) -> UInt32 {
        let c = Calendar(identifier: .gregorian).dateComponents([.year, .month, .day, .hour, .minute, .second], from: d)
        let y = UInt32(min(max((c.year ?? 1980) - 1980, 0), 127))
        return (y << 9 | UInt32(c.month ?? 1) << 5 | UInt32(c.day ?? 1)) << 16 | UInt32(c.hour ?? 0) << 11 | UInt32(c.minute ?? 0) << 5 | UInt32(c.second ?? 0) / 2
    }
}
private extension Data {
    mutating func le<T: FixedWidthInteger>(_ v: T) { Swift.withUnsafeBytes(of: v.littleEndian) { append(contentsOf: $0) } }
}
