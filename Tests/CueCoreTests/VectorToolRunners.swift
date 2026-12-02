import Foundation

@testable import CueCore

// Preflight, cheat sheet, --check, the MCP server and the update check: the modules after the editor's.
extension VectorRunners {
    static func textLines(_ text: String) -> [String] {
        text.split(separator: "\n", omittingEmptySubsequences: false).map(String.init)
    }

    // --- preflight ---

    static func preflight(_ input: [String: Any]) throws -> Any {
        if let rows = input["clip"] {
            return try VectorInput.array(rows, "clip").map { row in
                let row = try VectorInput.object(row, "clip row")
                return Preflight.evaluate(clip: try clip(row["clip"]), probe: try probe(row["probe"])).map(finding)
            }
        }
        if let cues = input["cues"] {
            let cues = try VectorInput.cues(cues)
            let logos = try VectorInput.array(input["logos"] ?? [Any](), "logos").map(logoFile)
            let findings = Preflight.evaluate(cues: cues, probes: try probes(input["probes"]), logos: logos)
            let convertible = Conversion.candidates(cues: cues, findings: findings).map(VectorOutput.path)
            return ["findings": findings.map(finding), "convertible": convertible]
        }
        if let pictures = input["pictures"] {
            let pictures = try VectorInput.array(pictures, "pictures").map(picture)
            let (images, failed) = (Set(try urls(input["images"])), Set(try urls(input["failedLoops"])))
            let probes = try probes(input["probes"])
            let findings = Preflight.evaluate(pictures: pictures, images: images, probes: probes, failedLoops: failed)
            let showable = Preflight.showable(pictures, images: images, probes: probes, failedLoops: failed)
            return ["findings": findings.map(finding), "showable": showable.sorted()]
        }
        if let rows = input["system"] {
            return try VectorInput.array(rows, "system").map {
                Preflight.evaluate(system: try systemProbe($0)).map(finding)
            }
        }
        if let lists = input["recommendedRate"] {
            return try VectorInput.array(lists, "recommendedRate").map {
                VectorOutput.orNull(Preflight.recommendedRate(among: try numbers($0, nil)))
            }
        }
        throw VectorInputError(description: "preflight: no clip, cues, pictures, system or recommendedRate")
    }

    // A cue finding carries `cue`; show-level ones leave it out.
    static func finding(_ finding: Finding) -> Any {
        var fields: [String: Any] = [
            "severity": finding.severity.rawValue, "kind": finding.kind.rawValue, "detail": finding.detail,
        ]
        if let cue = finding.cueIndex { fields["cue"] = cue }
        return fields
    }

    private static func clip(_ value: Any?) throws -> Clip {
        let fields = try VectorInput.object(value, "clip")
        let time = { (key: String) in try VectorInput.present(fields[key]).map { try VectorInput.number($0, key) } }
        return Clip(
            file: try VectorInput.string(fields["file"], "file"), plannedEndS: try time("plannedEnd"),
            tailS: try time("tail"))
    }

    // Fields left out keep ClipProbe's defaults: an empty object is a file that does not exist.
    private static func probe(_ value: Any?) throws -> ClipProbe {
        let fields = try VectorInput.object(value, "probe")
        let flag = { (key: String) in try VectorInput.present(fields[key]).map { try VectorInput.bool($0, key) } }
        let int = { (key: String) in try VectorInput.present(fields[key]).map { try VectorInput.int($0, key) } }
        let number = { (key: String) in try VectorInput.present(fields[key]).map { try VectorInput.number($0, key) } }
        return ClipProbe(
            exists: try flag("exists") ?? false, playable: try flag("playable") ?? false, width: try int("width") ?? 0,
            height: try int("height") ?? 0, fps: try number("fps") ?? 0,
            codec: try VectorInput.present(fields["codec"]).map { try VectorInput.string($0, "codec") } ?? "",
            duration: try number("duration") ?? 0, hasVideo: try flag("hasVideo") ?? false,
            hasAudio: try flag("hasAudio") ?? false)
    }

    private static func probes(_ value: Any?) throws -> [URL: ClipProbe] {
        guard let value = VectorInput.present(value) else { return [:] }
        var probes: [URL: ClipProbe] = [:]
        for (path, probe) in try VectorInput.object(value, "probes") {
            probes[try VectorInput.url(path)] = try self.probe(probe)
        }
        return probes
    }

    private static func urls(_ value: Any?) throws -> [URL] {
        try VectorInput.array(value ?? [Any](), "paths").map(VectorInput.url)
    }

    // null, { "image": path } or { "loop": path }.
    private static func logoFile(_ value: Any) throws -> LogoFile? {
        guard let value = VectorInput.present(value) else { return nil }
        switch try VectorInput.tagged(value, "logo") {
        case ("image", let path): return .image(try VectorInput.url(path))
        case ("loop", let path): return .loop(try VectorInput.url(path))
        case (let tag, _): throw VectorInputError(description: "logo \"\(tag)\": not image or loop")
        }
    }

    // null or { "name"?, "image" | "loop": path }.
    private static func picture(_ value: Any) throws -> Picture? {
        guard let value = VectorInput.present(value) else { return nil }
        var fields = try VectorInput.object(value, "picture")
        let name = try VectorInput.present(fields.removeValue(forKey: "name")).map {
            try VectorInput.string($0, "name")
        }
        guard let file = try logoFile(fields) else { throw VectorInputError(description: "picture: no file") }
        return Picture(name: name ?? "", file: file, source: .defaultSet)
    }

    // Fields left out keep SystemProbe's defaults, a projector among them.
    private static func systemProbe(_ value: Any) throws -> SystemProbe {
        let fields = try VectorInput.object(value, "system")
        let flag = { (key: String) in try VectorInput.present(fields[key]).map { try VectorInput.bool($0, key) } }
        let text = { (key: String) in try VectorInput.present(fields[key]).map { try VectorInput.string($0, key) } }
        return SystemProbe(
            projector: try flag("projector") ?? true, projectorName: try text("projectorName") ?? "",
            mirrored: try flag("mirrored") ?? false,
            refreshHz: try VectorInput.present(fields["refreshHz"]).map { try VectorInput.number($0, "refreshHz") }
                ?? 0,
            availableHz: try VectorInput.present(fields["availableHz"]).map { try numbers($0, nil) } ?? [],
            onBattery: try flag("onBattery") ?? false, spansDisplays: try flag("spansDisplays") ?? false,
            soundDevice: try text("soundDevice") ?? "", soundToDisplay: try flag("soundToDisplay") ?? false)
    }

    // --- cheatsheet ---

    // keymap.json content read as KeyMap(json:) does, null for the default map.
    static func cheatSheet(_ input: [String: Any]) throws -> Any {
        let keyMap =
            try VectorInput.present(input["keymap"]).map {
                try KeyMap(json: JSONSerialization.data(withJSONObject: $0))
            }
            ?? KeyMap.standard
        guard let lang = Lang(rawValue: try VectorInput.string(input["lang"], "lang")) else {
            throw VectorInputError(description: "lang: not hu or en")
        }
        let sections = CheatSheet.sections(keyMap: keyMap, lang: lang).map { section -> Any in
            let rows = section.rows.map { row -> Any in ["label": row.label, "keys": row.keys] }
            return ["title": section.title, "rows": rows]
        }
        return ["sections": sections, "html": textLines(CheatSheet.html(keyMap: keyMap, lang: lang))]
    }

    // --- checkreport ---

    static func checkReport(_ input: [String: Any]) throws -> Any {
        if let lists = input["arguments"] {
            return try VectorInput.array(lists, "arguments").map { list -> Any in
                let arguments = try VectorInput.array(list, "arguments").map { try VectorInput.string($0, "argument") }
                switch CheckCommand.parse(arguments) {
                case .app: return "app"
                case .check(let path): return ["check": path]
                case .mcp: return "mcp"
                case .usage: return "usage"
                }
            }
        }
        if let program = input["usage"] {
            let text = CheckCommand.usage(program: try VectorInput.string(program, "usage"))
            return ["text": textLines(text), "exitCode": Int(CheckCommand.usageExitCode)]
        }
        if let fields = input["report"] {
            let fields = try VectorInput.object(fields, "report")
            let show = try VectorInput.string(fields["show"], "show")
            let report: CheckReport
            if let error = fields["error"] {
                report = CheckReport(show: show, error: try VectorInput.string(error, "error"))
            } else {
                report = CheckReport(
                    show: show, title: try VectorInput.string(fields["title"], "title"),
                    cues: try VectorInput.cues(fields["cues"] ?? [Any]()),
                    findings: try VectorInput.array(fields["findings"] ?? [Any](), "findings").map(findingInput))
            }
            let json = String(decoding: try report.json(), as: UTF8.self)
            return ["exitCode": Int(report.exitCode), "json": VectorOutput.nfc(textLines(json))]
        }
        throw VectorInputError(description: "checkreport: no arguments, usage or report")
    }

    // { "severity", "kind", "cue"?, "detail"? }.
    private static func findingInput(_ value: Any) throws -> Finding {
        let fields = try VectorInput.object(value, "finding")
        guard let severity = Severity(rawValue: try VectorInput.string(fields["severity"], "severity")),
            let kind = Finding.Kind(rawValue: try VectorInput.string(fields["kind"], "kind"))
        else { throw VectorInputError(description: "finding: unknown severity or kind") }
        return Finding(
            severity: severity, cueIndex: try VectorInput.present(fields["cue"]).map { try VectorInput.int($0, "cue") },
            kind: kind,
            detail: try VectorInput.present(fields["detail"]).map { try VectorInput.string($0, "detail") } ?? "")
    }

    // --- mcp ---

    // A server named Player 9.8.7; its check loads the show read only and reports no findings, its trash is $ROOT/Trash.
    static func mcp(_ input: [String: Any], _ disk: VectorDisk) async throws -> Any {
        try disk.create(input["files"])
        let root = disk.root
        // NFC, as Foundation hands back file names decomposed.
        let mapped = { (text: String) in
            text.replacingOccurrences(of: root, with: "$ROOT").precomposedStringWithCanonicalMapping
        }
        let format =
            input.keys.contains("showFileFormat")
            ? try VectorInput.present(input["showFileFormat"]).map { try VectorInput.string($0, "showFileFormat") }
            : "# Show files"
        let open: [URL]? =
            input.keys.contains("open")
            ? try VectorInput.present(input["open"]).map {
                try VectorInput.array($0, "open").map { try disk.url($0, "open") }
            }
            : []
        let openShow = try VectorInput.present(input["openShow"]).map { try disk.path($0, "openShow") }
        let log = LogLines()
        let server = MCPServer(
            name: "Player", version: "9.8.7", showFileFormat: { format },
            check: { path in
                do {
                    let document = try ShowDocument.loadReadOnly(URL(fileURLWithPath: path))
                    return CheckReport(show: path, title: document.title, cues: document.cues, findings: [])
                } catch {
                    return CheckReport(show: path, error: (error as? ShowError)?.description ?? "\(error)")
                }
            },
            openFiles: { openShow.map { MCPServer.openFiles(showPath: $0) } ?? open },
            trash: { url in
                let bin = URL(fileURLWithPath: root + "/Trash")
                try FileManager.default.createDirectory(at: bin, withIntermediateDirectories: true)
                let target = bin.appendingPathComponent(url.lastPathComponent)
                try FileManager.default.moveItem(at: url, to: target)
                return target
            },
            log: { log.append($0) })
        var replies: [Any] = []
        for step in try VectorInput.array(input["steps"], "steps") {
            let line =
                try (step as? String) ?? String(decoding: JSONSerialization.data(withJSONObject: step), as: UTF8.self)
            let reply = await server.handle(line.replacingOccurrences(of: "$ROOT", with: root))
            replies.append(VectorOutput.orNull(reply.map(mapped)))
        }
        var result: [String: Any] = ["replies": replies, "log": log.lines.map(mapped), "tree": try disk.tree()]
        if let paths = input["read"] {
            var read: [String: Any] = [:]
            for path in try VectorInput.array(paths, "read") {
                let url = try disk.url(path, "read")
                read[disk.out(url)] = try disk.lines(url).map(mapped)
            }
            result["read"] = read
        }
        return result
    }

    // --- update ---

    static func update(_ input: [String: Any]) throws -> Any {
        let version = { (value: Any?) in
            guard let version = AppVersion(try VectorInput.string(value, "version")) else {
                throw VectorInputError(description: "\(value ?? "nil"): no version")
            }
            return version
        }
        if let texts = input["versions"] {
            return try VectorInput.array(texts, "versions").map {
                VectorOutput.orNull(AppVersion(try VectorInput.string($0, "version"))?.description)
            }
        }
        if let pairs = input["compare"] {
            return try VectorInput.array(pairs, "compare").map { pair -> String in
                let versions = try VectorInput.array(pair, "pair").map(version)
                guard versions.count == 2 else { throw VectorInputError(description: "pair: not two versions") }
                return versions[0] < versions[1] ? "<" : versions[0] == versions[1] ? "=" : ">"
            }
        }
        if let fields = input["release"] {
            let fields = try VectorInput.object(fields, "release")
            let body = fields["body"] ?? NSNull()
            let data =
                try (body as? String).map { Data($0.utf8) }
                ?? JSONSerialization.data(withJSONObject: body, options: [.fragmentsAllowed])
            let running = try version(fields["running"])
            let outcome = { (platform: Update.Platform) -> Any in
                do {
                    switch Update.verdict(running: running, latest: try Update.release(from: data, platform: platform))
                    {
                    case .upToDate: return "upToDate"
                    case .available(let version, let url):
                        return ["available": ["version": version.description, "url": url.absoluteString]]
                    }
                } catch let failure as Update.Failure {
                    return ["failure": "\(failure)"]
                }
            }
            return ["mac": try outcome(.mac), "windows": try outcome(.windows)]
        }
        throw VectorInputError(description: "update: no versions, compare or release")
    }
}

private final class LogLines: @unchecked Sendable {
    private let lock = NSLock()
    private var stored: [String] = []

    func append(_ line: String) {
        lock.withLock { stored.append(line) }
    }

    var lines: [String] {
        lock.withLock { stored }
    }
}
