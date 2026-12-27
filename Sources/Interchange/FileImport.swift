import Foundation
import Core
import ProFormat

/// Imports a mixed pile of files: documents, slides, pictures, presentations, bundles and Bibles.
@MainActor public enum FileImporter {
    public enum Kind: String, CaseIterable, Sendable {
        case text, powerPoint, pdf, picture, presentation, bundle, bible, backup, media, other
        public var title: String { switch self { case .text: "Text"; case .powerPoint: "PowerPoint"; case .pdf: "PDF"; case .picture: "Picture"; case .presentation: "Presentation"; case .bundle: "Bundle"; case .bible: "Bible"; case .backup: "Backup"; case .media: "Video or sound"; case .other: "Unknown" } }
        public var symbol: String { switch self { case .text: "text.alignleft"; case .powerPoint: "rectangle.on.rectangle"; case .pdf: "doc.richtext"; case .picture: "photo"; case .presentation: "doc"; case .bundle: "shippingbox"; case .bible: "book.closed"; case .backup: "clock.arrow.circlepath"; case .media: "film"; case .other: "questionmark.circle" } }
    }
    public struct Options: Sendable {
        public var library: String, lyrics = LyricOptions(), theme: ThemeReference?, powerPoint = PowerPoint.Mode.layout, fills = false, policy = ConflictPolicy.keepBoth
        public init(library: String) { self.library = library }
    }
    public nonisolated static func kind(_ u: URL) -> Kind {
        let e = u.pathExtension.lowercased()
        switch e {
        case "pptx", "ppt", "ppsx", "potx": return .powerPoint
        case "pdf": return .pdf
        case "pro": return .presentation
        case Backups.fileExtension: return .backup
        case "xml" where u.lastPathComponent.lowercased() == BibleModule.metadataName: return .other // read together with the module
        case "usfm", "sfm", "osis", "xml", "spb", BibleModule.fileExtension: return .bible
        case "zip":
            guard let z = try? ZipReader(url: u) else { return .other }
            return z.entries.contains { $0.name.lowercased().hasSuffix(".pro") } ? .bundle : z.entries.contains { ["usfm", "sfm", "osis", "xml", "db3"].contains(($0.name as NSString).pathExtension.lowercased()) } ? .bible : .other
        default:
            if TextImport.extensions.contains(e) { return .text }
            if Bundles.extensions.contains(e) { return .bundle }
            if PictureImport.extensions.contains(e) { return .picture }
            return [.video, .audio].contains(MediaLink.Kind(extension: e)) ? .media : .other
        }
    }
    /// Files inside dropped folders, without those Amvon cannot use.
    public nonisolated static func expand(_ urls: [URL], limit: Int = 2000) -> [URL] {
        var out: [URL] = [], seen: Set<URL> = []
        func take(_ u: URL) { if out.count < limit, seen.insert(u.standardizedFileURL).inserted { out.append(u) } }
        for u in urls {
            guard kind(u) == .other, (try? u.resourceValues(forKeys: [.isDirectoryKey]))?.isDirectory == true else { take(u); continue }
            var inside: [URL] = []
            if let e = FileManager.default.enumerator(at: u, includingPropertiesForKeys: nil, options: [.skipsHiddenFiles, .skipsPackageDescendants]) { for case let f as URL in e { if inside.count >= limit { break }; if ![.other, .media].contains(kind(f)) { inside.append(f) } } }
            inside.sorted { $0.path.localizedStandardCompare($1.path) == .orderedAscending }.forEach(take)
        }
        return out
    }

    static func run(_ urls: [URL], options o: Options, context: AppContext, shelf: BibleShelf?, progress: @escaping @Sendable (Progress) -> Void = { _ in }) async -> Report {
        var report = Report("Import"), made: [(URL, Int)] = []
        let ws = context.workspace, media = ws.mediaURL, builder = DeckBuilder(theme: ws.themeSlide(o.theme), groups: ws.groupColors.items)
        func add(_ p: ProPresentation, from u: URL) throws { made.append((try ws.add(p, to: o.library), p.cues.count)) }
        var pictures = urls.filter { kind($0) == .picture }
        for u in urls {
            if Task.isCancelled { report.cancelled = true; break }
            let title = u.deletingPathExtension().lastPathComponent, k = kind(u)
            progress(Progress("Reading \(u.lastPathComponent)"))
            do {
                switch k {
                case .text:
                    let lyrics = o.lyrics, p = try await offMain { () throws -> ProPresentation in
                        let deck = LyricParser.parse(try TextImport.text(of: u), options: lyrics)
                        guard deck.slideCount > 0 else { throw ImportError.empty(u.lastPathComponent) }
                        return builder.presentation(deck.title ?? title, deck: deck)
                    }
                    try add(p, from: u)
                case .powerPoint:
                    if u.pathExtension.lowercased() == "ppt" { throw ImportError.oldOffice(u.lastPathComponent) }
                    let mode = o.powerPoint, r = try await offMain { try PowerPoint.read(u, mode: mode, builder: builder, mediaFolder: media, progress: progress) }
                    try add(r.presentation, from: u); r.notes.forEach { report.add(.note, u.lastPathComponent, $0) }
                case .pdf: try add(try await offMain { try PictureImport.pdf(u, builder: builder, mediaFolder: media, isCancelled: { Task.isCancelled }, progress: progress) }, from: u)
                case .picture:
                    // All pictures together make one presentation, in the place of the first one.
                    guard !pictures.isEmpty else { continue }
                    let all = pictures, fills = o.fills, copies = ws.copiesMedia; pictures = []
                    let name = all.count == 1 ? title : u.deletingLastPathComponent().lastPathComponent
                    let r = try await offMain { try PictureImport.pictures(all, title: name, builder: builder, fills: fills, mediaFolder: media, copies: copies, progress: progress) }
                    try add(r.0, from: u); r.skipped.forEach { report.add(.failed, $0, "Not a picture Amvon can read.") }
                case .presentation:
                    let data = try Data(contentsOf: u), p = try ProPresentation(data: data)
                    let folder = ws.libraries.first { $0.name == o.library }?.url ?? ws.librariesURL.appendingPathComponent(FileName.safe(o.library, fallback: "Default"))
                    switch try SafeCopy.copy(u, to: folder, policy: o.policy, backups: ws.backupsURL) {
                    case .copied(let t): made.append((t, p.cues.count))
                    case .replaced(let t): made.append((t, p.cues.count)); try? context.documents.opened(t)?.reloadFromDisk()
                    case .identical: report.add(.skipped, title, "The same file is already in “\(o.library)”.")
                    case .kept: report.add(.skipped, title, "Another version is already in “\(o.library)” and stays.")
                    }
                case .bundle:
                    let r = try await Bundles.read(u, library: nil, policy: o.policy, context: context) { progress($0) }
                    report.lines += r.lines; if r.cancelled { report.cancelled = true }
                case .bible:
                    guard let shelf else { throw ImportError.unknownKind(u.lastPathComponent) }
                    let r = try await shelf.add(u); report.add(r.isNew ? .done : .skipped, "“\(r.info.name)”", r.isNew ? "Added to Bibles, \(plural(r.info.verses, "verse"))." : "This Bible is already here.")
                case .backup: report.add(.skipped, u.lastPathComponent, "This is a backup of a whole workspace. Open it on the Backups page.")
                case .media: report.add(.skipped, u.lastPathComponent, "Videos and sounds go into the media and audio bins: drop them there.")
                case .other: throw ImportError.unknownKind(u.lastPathComponent)
                }
            } catch is CancellationError { report.cancelled = true; break } catch { report.add(.failed, u.lastPathComponent, error.localizedDescription) }
        }
        ws.reloadLibraries()
        report.lines.insert(contentsOf: made.map { .init(level: .done, text: "“\($0.0.deletingPathExtension().lastPathComponent)”", detail: "\(plural($0.1, "slide")) in “\(o.library)”.") }, at: 0)
        report.opens = made.first?.0; report.location = made.first?.0
        return report
    }
}
/// Work away from the main thread that stops together with the task that asked for it.
func offMain<T: Sendable>(_ priority: TaskPriority = .userInitiated, _ work: @escaping @Sendable () throws -> T) async throws -> T {
    let t = Task.detached(priority: priority) { try work() }
    return try await withTaskCancellationHandler { try await t.value } onCancel: { t.cancel() }
}

/// Writes chosen presentations, or a playlist in its order, in one of the export formats.
@MainActor public enum ExportRun {
    public struct Song: Hashable, Sendable { public var url: URL, arrangement: String?
        public init(_ url: URL, arrangement: String? = nil) { self.url = url; self.arrangement = arrangement } }
    public static func songs(of p: Playlist) -> [Song] { p.items.compactMap { if case .presentation(let path, let a) = $0.content { Song(URL(fileURLWithPath: path), arrangement: a) } else { nil } } }
    /// The file extension when everything goes into one file, or nil when a folder has to be chosen.
    public static func singleFile(_ f: ExportOptions.Format, songs: Int, isPlaylist: Bool) -> String? {
        switch f { case .bundle: Bundles.fileExtension; case .pdf: songs == 1 || isPlaylist ? "pdf" : nil; case .text: songs == 1 || isPlaylist ? "txt" : nil; case .pro: songs == 1 && !isPlaylist ? "pro" : nil; case .png: nil }
    }
    public static func run(_ songs: [Song], playlist: Playlist?, options o: ExportOptions, theme: ThemeReference?, to target: URL, context: AppContext, progress: @escaping @Sendable (Progress) -> Void = { _ in }) async -> Report {
        let ws = context.workspace, name = playlist?.name ?? (songs.count == 1 ? songs[0].url.deletingPathExtension().lastPathComponent : plural(songs.count, "presentation")), media = ws.mediaURL
        var report = Report("Export “\(name)”"), done = 0
        context.documents.saveAll()
        let single = singleFile(o.format, songs: songs.count, isPlaylist: playlist != nil) != nil, look = o.usesLook ? ws.themeSlide(theme) : nil, verses = o.usesLook ? context.live.scriptureLook : nil
        func open(_ s: Song) throws -> ProPresentation { var p = try ProPresentation(data: Data(contentsOf: s.url)); if let a = s.arrangement, p.arrangements.contains(where: { $0.id == a }) { p.selectedArrangementID = a }; return p }
        func title(_ s: Song) -> String { s.url.deletingPathExtension().lastPathComponent }
        do {
            if o.format == .bundle {
                // The theme on screen goes along, so the slides look the same there.
                let source = Bundles.Source(name: name, songs: songs.map(\.url), playlist: playlist, themes: theme.map { [$0.theme] } ?? [], workspace: ws)
                report = try await offMain { try Bundles.write(source, to: target, progress: progress) }
                report.location = target; return report
            }
            if single, o.format != .pro {
                var slides: [ExportSlide] = [], text = ""
                for s in songs {
                    try Task.checkCancellation()
                    do {
                        let p = try open(s); done += 1
                        if o.format == .pdf { slides += Exporter.slides(p, theme: look, verses: verses, skipsDisabled: o.skipsDisabled) } else { text += (songs.count > 1 ? (text.isEmpty ? "" : "\n\n") + title(s) + "\n\n" : "") + Exporter.text(p, groupNames: o.groupNames, skipsDisabled: o.skipsDisabled) }
                    } catch let e as CancellationError { throw e } catch { report.add(.failed, title(s), error.localizedDescription) }
                }
                guard done > 0 else { return report }
                if o.format == .pdf { try await Exporter.pdf(slides, title: name, to: target, options: o, mediaFolder: media, progress: progress) } else { try Data(text.utf8).write(to: target, options: .atomic) }
                report.add(.done, target.lastPathComponent, o.format == .pdf ? "\(plural(slides.count, "slide")) of \(plural(done, "presentation"))." : "Words of \(plural(done, "presentation")).")
                report.location = target; return report
            }
            if single { let d = try Data(contentsOf: songs[0].url); _ = try ProPresentation(data: d); try d.write(to: target, options: .atomic); report.add(.done, target.lastPathComponent); report.location = target; return report }
            // Several files go into the chosen folder; a playlist gets a folder of its own there.
            let folder = playlist == nil ? target : FileName.free(target, FileName.safe(name), "")
            try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
            var last: URL?
            for (i, s) in songs.enumerated() {
                try Task.checkCancellation(); progress(Progress(title(s), i, songs.count))
                let n = (playlist == nil ? "" : String(format: "%02d ", i + 1)) + title(s)
                do {
                    let p = try open(s)
                    switch o.format {
                    case .pro: last = FileName.free(folder, FileName.safe(n), "pro"); try FileManager.default.copyItem(at: s.url, to: last!)
                    case .text: last = FileName.free(folder, FileName.safe(n), "txt"); try Data(Exporter.text(p, groupNames: o.groupNames, skipsDisabled: o.skipsDisabled).utf8).write(to: last!, options: .atomic)
                    case .pdf: last = FileName.free(folder, FileName.safe(n), "pdf"); try await Exporter.pdf(Exporter.slides(p, theme: look, verses: verses, skipsDisabled: o.skipsDisabled), title: title(s), to: last!, options: o, mediaFolder: media, progress: progress)
                    default: last = try await Exporter.pictures(Exporter.slides(p, theme: look, verses: verses, skipsDisabled: o.skipsDisabled), name: n, to: folder, options: o, mediaFolder: media, progress: progress)
                    }
                    done += 1
                } catch let e as CancellationError { throw e } catch { report.add(.failed, title(s), error.localizedDescription) }
            }
            if done > 0 { report.add(.done, "\(plural(done, "presentation")) exported", "Into the folder “\(folder.lastPathComponent)”."); report.location = playlist == nil ? last : folder }
        } catch is CancellationError { report.cancelled = true; if done > 0 { report.add(.note, "\(plural(done, "presentation")) exported before you stopped") } } catch { report.add(.failed, name, error.localizedDescription) }
        return report
    }
}
