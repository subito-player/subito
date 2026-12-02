import CoreGraphics
import Foundation

@testable import CueCore

// The runners after showstate, keymap and models; VectorTests dispatches here, nil for an unknown module.
enum VectorRunners {
    static func run(_ module: String, _ input: [String: Any]) async throws -> Any? {
        switch module {
        case "document": return try onDisk { try document(input, $0) }
        case "loader": return try onDisk { try loader(input, $0) }
        case "slots": return try slots(input)
        case "recovery": return try recovery(input)
        case "clock": return try clock(input)
        case "displayroles": return try displayRoles(input)
        case "misc": return try misc(input)
        case "preflight": return try preflight(input)
        case "cheatsheet": return try cheatSheet(input)
        case "checkreport": return try checkReport(input)
        case "mcp":
            var result: Any = NSNull()
            try await withAsyncTempDir { dir in
                result = try await mcp(input, VectorDisk(root: dir.resolvingSymlinksInPath().path))
            }
            return result
        case "update": return try update(input)
        default: return nil
        }
    }

    // A fresh folder as $ROOT, symlinks resolved, so paths the core resolves map back to it.
    static func onDisk(_ body: (VectorDisk) throws -> Any) throws -> Any {
        var result: Any = NSNull()
        try withTempDir { dir in result = try body(VectorDisk(root: dir.resolvingSymlinksInPath().path)) }
        return result
    }

    private static func decode<T: Decodable>(_ type: T.Type, _ value: Any?, _ what: String) throws -> T {
        let data = try JSONSerialization.data(withJSONObject: try VectorInput.object(value, what))
        return try JSONDecoder().decode(type, from: data)
    }

    // --- document ---

    private static func document(_ input: [String: Any], _ disk: VectorDisk) throws -> Any {
        try disk.create(input["files"])
        let open = try disk.url(input["open"], "open")
        let flag = { (key: String) in try VectorInput.present(input[key]).map { try VectorInput.bool($0, key) } ?? false
        }
        let (readOnly, autosave) = (try flag("readOnly"), try flag("autosave"))
        var document: ShowDocument
        do {
            document = readOnly ? try ShowDocument.loadReadOnly(open) : try ShowDocument.load(open)
        } catch {
            return ["error": try disk.error(error), "tree": try disk.tree()]
        }
        var steps: [Any] = []
        for step in try VectorInput.array(input["steps"] ?? [Any](), "steps") {
            let step = try VectorInput.object(step, "step")
            let live = try VectorInput.present(step["live"]).map { try VectorInput.int($0, "live") }
            if let edit = step["edit"] {
                switch document.apply(try self.edit(edit, disk), live: live) {
                case .failure(let refusal):
                    steps.append(["refused": "\(refusal)"])
                case .success(let result):
                    document = result.document
                    var fields: [String: Any] = [
                        "indexMap": result.indexMap.map { VectorOutput.orNull($0) },
                        "changed": result.changed.map { disk.out($0) },
                        "touched": VectorOutput.orNull(result.touched.map { disk.out($0) }),
                    ]
                    if autosave {
                        var saved: [String: Any] = [:]
                        for file in result.changed {
                            try document.save(file)
                            saved[disk.out(file)] = try disk.lines(file)
                        }
                        fields["saved"] = saved
                    }
                    steps.append(fields)
                }
            } else if let place = step["isLocked"] {
                steps.append(document.isLocked(try disk.place(place), live: live))
            } else if let addition = step["insertionPlace"] {
                let additions: [String: Addition] = ["clip": .clip, "item": .item, "movie": .movie]
                guard let addition = additions[try VectorInput.string(addition, "insertionPlace")] else {
                    throw VectorInputError(description: "insertionPlace: not clip, item or movie")
                }
                let selected = try VectorInput.present(step["selected"]).map { try disk.place($0) }
                let place = document.insertionPlace(for: addition, selected: selected)
                steps.append(VectorOutput.orNull(place.map { disk.out($0) }))
            } else if let source = step["dropPlace"] {
                let index = try VectorInput.int(step["onto"], "onto")
                guard document.rows.indices.contains(index) else { throw VectorInputError(description: "onto: no row") }
                let target = document.dropPlace(moving: try disk.place(source), onto: document.rows[index])
                steps.append(VectorOutput.orNull(target.map { disk.out($0) }))
            } else if let file = step["save"] {
                do {
                    try document.save(try disk.url(file, "save"))
                    steps.append("saved")
                } catch {
                    steps.append(["error": try disk.error(error)])
                }
            } else if let path = step["sameAs"] {
                let url = try disk.url(path, "sameAs")
                let other =
                    step["readOnly"] as? Bool == true ? try ShowDocument.loadReadOnly(url) : try ShowDocument.load(url)
                steps.append(other == document)
            } else {
                throw VectorInputError(
                    description: "step: no edit, isLocked, insertionPlace, dropPlace, save or sameAs")
            }
        }
        return ["steps": steps, "final": snapshot(document, disk), "tree": try disk.tree()]
    }

    private static func edit(_ value: Any, _ disk: VectorDisk) throws -> Edit {
        let (tag, payload) = try VectorInput.tagged(value, "edit")
        if tag == "delete" { return .delete(try disk.place(payload)) }
        if tag == "renameConcert" { return .renameConcert(try VectorInput.string(payload, tag)) }
        let fields = try VectorInput.object(payload, tag)
        let at = { try disk.place(fields["at"]) }
        let text = { (key: String) in try VectorInput.string(fields[key], key) }
        switch tag {
        case "insert": return .insert(try decode(Item.self, fields["item"], "item"), at: try at())
        case "insertClips":
            let files = try VectorInput.array(fields["files"], "files").map { try disk.url($0, "file") }
            return .insertClips(files, at: try at())
        case "insertMovie":
            return .insertMovie(
                try decode(Movie.self, fields["movie"], "movie"), try disk.url(fields["file"], "file"),
                at: try VectorInput.int(fields["at"], "at"))
        case "move": return .move(try disk.place(fields["from"]), to: try VectorInput.int(fields["to"], "to"))
        case "renameMovie": return .renameMovie(try disk.url(fields["file"], "file"), try text("title"))
        case "renameClip": return .renameClip(try at(), try text("title"))
        case "setBrief": return .setBrief(try at(), try text("text"))
        case "setBreakText": return .setBreakText(try at(), try text("text"))
        case "setClipTimes":
            let time = { (key: String) in try VectorInput.present(fields[key]).map { try VectorInput.number($0, key) } }
            return .setClipTimes(try at(), plannedEndS: try time("plannedEnd"), tailS: try time("tail"))
        case "setBreak":
            return .setBreak(
                try at(), minutes: try VectorInput.number(fields["minutes"], "minutes"),
                countdown: try VectorInput.bool(fields["countdown"], "countdown"))
        case "setLogo": return .setLogo(try at(), try VectorInput.int(fields["logo"], "logo"))
        case "replaceClipFile": return .replaceClipFile(try at(), try disk.url(fields["file"], "file"))
        case "setPicture":
            return .setPicture(try VectorInput.int(fields["picture"], "picture"), try disk.slotOverride(fields["to"]))
        default: throw VectorInputError(description: "edit \"\(tag)\" unknown")
        }
    }

    private static func snapshot(_ document: ShowDocument, _ disk: VectorDisk) -> Any {
        let logos = document.logos.map { logo -> Any in
            switch logo {
            case .image(let url)?: return ["image": disk.out(url)]
            case .loop(let url)?: return ["loop": disk.out(url)]
            case nil: return NSNull()
            }
        }
        let rows = document.rows.map { row -> Any in
            var fields: [String: Any]
            switch row.kind {
            case .movie(let index, let title): fields = ["header": index, "title": VectorOutput.nfc(title)]
            case .cue(let index): fields = ["cue": index]
            }
            if let place = row.place { fields["place"] = disk.out(place) }
            if let movie = row.movie { fields["movie"] = disk.out(movie) }
            return fields
        }
        let fields: [String: Any] = [
            "url": disk.out(document.url), "title": VectorOutput.nfc(document.title), "logos": logos,
            "cues": document.cues.map(disk.cue), "rows": rows,
        ]
        return fields
    }

    // --- loader ---

    private static func loader(_ input: [String: Any], _ disk: VectorDisk) throws -> Any {
        try disk.create(input["files"])
        var steps: [Any] = []
        for step in try VectorInput.array(input["steps"], "steps") {
            let (tag, payload) = try VectorInput.tagged(step, "step")
            if tag == "write" {
                try disk.create(payload)
                steps.append("written")
                continue
            }
            if tag == "relativePath" {
                let fields = try VectorInput.object(payload, tag)
                let path = ShowLoader.relativePath(
                    to: try disk.url(fields["to"], "to"), from: try disk.url(fields["from"], "from"))
                steps.append(disk.out(path))
                continue
            }
            let url = try disk.url(payload, tag)
            do {
                switch tag {
                case "movieFromFolder":
                    steps.append(["movie": VectorOutput.nfc(VectorOutput.movie(try ShowLoader.movie(fromFolder: url)))])
                case "movieFile": steps.append(["url": disk.out(ShowLoader.movieFile(inFolder: url))])
                case "importFolder": steps.append(["url": disk.out(try ShowLoader.importFolder(url))])
                case "openMovie":
                    let (file, movie) = try ShowLoader.openMovie(url)
                    steps.append(["url": disk.out(file), "movie": VectorOutput.nfc(VectorOutput.movie(movie))])
                case "createConcert": steps.append(["url": disk.out(try ShowLoader.createConcert(at: url))])
                case "loadMovie":
                    steps.append(["movie": VectorOutput.nfc(VectorOutput.movie(try ShowLoader.loadMovie(at: url)))])
                case "loadConcert":
                    steps.append(["cues": ShowLoader.flatten(try ShowLoader.loadConcert(at: url)).map(disk.cue)])
                case "read": steps.append(try disk.lines(url))
                default: throw VectorInputError(description: "step \"\(tag)\" unknown")
                }
            } catch let error as ShowError {
                steps.append(["error": try disk.error(error)])
            }
        }
        return ["steps": steps, "tree": try disk.tree()]
    }

    // --- slots ---

    private static func slots(_ input: [String: Any]) throws -> Any {
        if let rows = input["refusesCover"] {
            return try VectorInput.array(rows, "refusesCover").map { row in
                let row = try VectorInput.object(row, "refusesCover row")
                let showable = try VectorInput.array(row["showable"], "showable").map {
                    try VectorInput.int($0, "showable")
                }
                return ShowState.refusesCover(
                    try VectorInput.command(row["command"]), cover: try VectorInput.cover(row["cover"]),
                    showable: Set(showable))
            }
        }
        if let fields = input["merge"] {
            let (defaults, concert, file) = try pictureInputs(fields)
            return Pictures.merge(defaults: defaults, concert: concert, concertURL: file).map(picture)
        }
        if let fields = input["write"] {
            let (defaults, concert, file) = try pictureInputs(fields)
            let pictures = Pictures.merge(defaults: defaults, concert: concert, concertURL: file)
            let disk = VectorDisk(root: VectorInput.root)
            return try VectorInput.array(try VectorInput.object(fields, "write")["rows"], "rows").map { row in
                let row = try VectorInput.object(row, "write row")
                let number = try VectorInput.int(row["picture"], "picture")
                guard pictures.indices.contains(number - 1) else { throw VectorInputError(description: "no picture") }
                let write = Pictures.write(
                    try change(row["change"]), to: number, shown: pictures[number - 1], concert: concert,
                    scope: try scope(row["scope"]))
                return VectorOutput.orNull(
                    write.map { write -> Any in
                        let fields: [String: Any] = [
                            "defaultSet": VectorOutput.orNull(write.defaultSet.map(disk.slotOverride)),
                            "concert": VectorOutput.orNull(write.concert.map(disk.slotOverride)),
                        ]
                        return fields
                    })
            }
        }
        if let fields = input["inspector"] {
            let (defaults, concert, file) = try pictureInputs(fields)
            let pictures = Pictures.merge(defaults: defaults, concert: concert, concertURL: file)
            return (1...pictureCount).map { number -> Any in
                let canEmpty = { (scope: PictureScope) in
                    Pictures.canEmpty(
                        number, shown: pictures[number - 1], defaults: defaults, concert: concert, scope: scope)
                }
                let fields: [String: Any] = [
                    "concertOverrides": Pictures.concertOverrides(number, in: concert),
                    "canEmpty": ["thisConcert": canEmpty(.thisConcert), "everyConcert": canEmpty(.everyConcert)],
                    "slotName": Pictures.slotName(pictures[number - 1], number: number),
                ]
                return fields
            }
        }
        if let fields = input["file"] {
            return try onDisk { try slotsFile(try VectorInput.object(fields, "file"), $0) }
        }
        throw VectorInputError(description: "slots: no refusesCover, merge, write, inspector or file")
    }

    private static func pictureInputs(_ value: Any) throws -> (SlotSet, Concert?, URL?) {
        let fields = try VectorInput.object(value, "pictures")
        let defaults = try VectorInput.present(fields["defaults"]).map { try decode(SlotSet.self, $0, "defaults") }
        let concert = try VectorInput.present(fields["concert"]).map { try decode(Concert.self, $0, "concert") }
        let file = try VectorInput.present(fields["concertFile"]).map(VectorInput.url)
        return (defaults ?? SlotSet(), concert, file)
    }

    private static func change(_ value: Any?) throws -> PictureChange {
        switch try VectorInput.tagged(value, "change") {
        case ("empty", _): return .empty
        case ("name", let name): return .name(try VectorInput.string(name, "name"))
        case ("file", let file): return .file(try VectorInput.string(file, "file"))
        case (let tag, _): throw VectorInputError(description: "change \"\(tag)\" unknown")
        }
    }

    private static func scope(_ value: Any?) throws -> PictureScope {
        switch value as? String {
        case "thisConcert": return .thisConcert
        case "everyConcert": return .everyConcert
        default: throw VectorInputError(description: "scope: not thisConcert or everyConcert")
        }
    }

    private static func picture(_ picture: Picture?) -> Any {
        guard let picture else { return NSNull() }
        let disk = VectorDisk(root: VectorInput.root)
        let file: (String, URL) =
            switch picture.file {
            case .image(let url): ("image", url)
            case .loop(let url): ("loop", url)
            }
        let fields: [String: Any] = [
            "name": picture.name, file.0: disk.out(file.1),
            "source": picture.source == .concert ? "concert" : "defaultSet",
        ]
        return fields
    }

    // The default set's file: load, change, save over a broken file; set-aside names have their time masked.
    private static func slotsFile(_ input: [String: Any], _ disk: VectorDisk) throws -> Any {
        let url = URL(fileURLWithPath: disk.root + "/" + SlotSet.fileName)
        if let content = VectorInput.present(input["content"]) { try disk.write(content, to: url) }
        var set = SlotSet()
        var steps: [Any] = []
        for step in try VectorInput.array(input["steps"], "steps") {
            switch try VectorInput.tagged(step, "step") {
            case ("load", _):
                let (loaded, error) = SlotSet.load(from: url)
                set = loaded
                steps.append(["set": slotSet(set), "error": VectorOutput.orNull(try error.map(disk.error))])
            case ("setPicture", let payload):
                let fields = try VectorInput.object(payload, "setPicture")
                set.setPicture(try VectorInput.int(fields["picture"], "picture"), try disk.slotOverride(fields["to"]))
                steps.append(slotSet(set))
            case ("save", let payload):
                let fields = try VectorInput.object(payload, "save")
                let now = Date(timeIntervalSince1970: try VectorInput.number(fields["now"], "now"))
                let aside = try set.save(
                    to: url, overBroken: try VectorInput.bool(fields["overBroken"], "overBroken"), now: now)
                steps.append([
                    "aside": VectorOutput.orNull(aside.map { masked(disk.out($0)) }),
                    "asideText": VectorOutput.orNull(try aside.map(disk.lines)), "saved": try disk.lines(url),
                ])
            case ("write", let content):
                try disk.write(content ?? NSNull(), to: url)
                steps.append("written")
            case (let tag, _):
                throw VectorInputError(description: "step \"\(tag)\" unknown")
            }
        }
        return ["steps": steps, "tree": try disk.tree().map(masked)]
    }

    private static func masked(_ path: String) -> String {
        path.replacingOccurrences(of: #"broken-[0-9]{8}-[0-9]{6}"#, with: "broken-<time>", options: .regularExpression)
    }

    private static func slotSet(_ set: SlotSet) -> Any {
        let slots = set.slots.map { entry -> Any in
            entry.map { ["name": $0.name, "file": $0.file] } ?? NSNull()
        }
        let fields: [String: Any] = [
            "format": set.format, "logos": set.logos.map { VectorOutput.orNull($0.map(VectorOutput.logo)) },
            "slots": slots,
        ]
        return fields
    }

    // --- recovery ---

    private static func recovery(_ input: [String: Any]) throws -> Any {
        if let rows = input["plan"] {
            return try VectorInput.array(rows, "plan").map { row in
                try onDisk { disk in
                    let row = try VectorInput.object(row, "plan row")
                    let url = URL(fileURLWithPath: disk.root + "/state.json")
                    if let content = VectorInput.present(row["state"]) { try disk.write(content, to: url) }
                    let state = Recovery.load(from: url)
                    let argument = try VectorInput.present(row["argument"]).map {
                        try VectorInput.string($0, "argument")
                    }
                    let plan = Recovery.plan(from: state, launchArgument: argument)
                    let fields: [String: Any] = [
                        "plan": launchPlan(plan), "recoveries": Recovery.recoveries(for: plan, from: state),
                    ]
                    return fields
                }
            }
        }
        if let content = input["save"] {
            return try onDisk { disk in
                let url = URL(fileURLWithPath: disk.root + "/state.json")
                try disk.write(content, to: url)
                guard let loaded = Recovery.load(from: url) else { return ["loaded": NSNull()] }
                let target = URL(fileURLWithPath: disk.root + "/app/state.json")
                try Recovery.save(loaded, to: target)
                let fields: [String: Any] = [
                    "loaded": recoveryState(loaded), "saved": try disk.lines(target),
                    "same": Recovery.load(from: target) == loaded,
                ]
                return fields
            }
        }
        throw VectorInputError(description: "recovery: no plan or save")
    }

    private static func launchPlan(_ plan: LaunchPlan) -> Any {
        switch plan {
        case .open(let path): return ["open": path]
        case .recover(let path, let mode, let index, let time):
            return ["recover": ["show": path, "mode": mode.rawValue, "arm": VectorOutput.orNull(index), "at": time]]
        case .skipRecovery(let path, let mode): return ["skipRecovery": ["show": path, "mode": mode.rawValue]]
        case .empty: return "empty"
        }
    }

    private static func recoveryState(_ state: RecoveryState) -> Any {
        let fields: [String: Any] = [
            "showPath": VectorOutput.orNull(state.showPath), "mode": state.mode.rawValue,
            "liveIndex": VectorOutput.orNull(state.liveIndex), "livePosition": VectorOutput.orNull(state.livePosition),
            "cover": VectorOutput.cover(state.cover), "cleanExit": state.cleanExit, "recoveries": state.recoveries,
            "savedAt": state.savedAt.timeIntervalSince1970,
        ]
        return fields
    }

    // --- clock, displayroles, misc ---

    private static func clock(_ input: [String: Any]) throws -> Any {
        if let texts = input["seconds"] {
            return try VectorInput.array(texts, "seconds").map {
                VectorOutput.orNull(Clock.seconds(from: try VectorInput.string($0, "seconds")))
            }
        }
        if let values = input["text"] {
            return try VectorInput.array(values, "text").map { Clock.text(try VectorInput.number($0, "text")) }
        }
        throw VectorInputError(description: "clock: no seconds or text")
    }

    private static func displayRoles(_ input: [String: Any]) throws -> Any {
        try VectorInput.array(input["roles"], "roles").map { row in
            let row = try VectorInput.object(row, "roles row")
            let displays = try VectorInput.array(row["displays"], "displays").map { display in
                let fields = try VectorInput.object(display, "display")
                let flag = { (key: String) in try VectorInput.present(fields[key]).map { try VectorInput.bool($0, key) }
                }
                return DisplayInfo(
                    id: UInt32(try VectorInput.int(fields["id"], "id")),
                    mirrorOf: try VectorInput.present(fields["mirrorOf"]).map {
                        UInt32(try VectorInput.int($0, "mirrorOf"))
                    },
                    builtIn: try flag("builtIn") ?? false, active: try flag("active") ?? true)
            }
            let roles = DisplayRoles(
                displays: displays, main: UInt32(try VectorInput.int(row["main"], "main")),
                preferred: try VectorInput.present(row["preferred"]).map {
                    UInt32(try VectorInput.int($0, "preferred"))
                })
            let fields: [String: Any] = [
                "control": roles.control, "candidates": roles.candidates, "output": VectorOutput.orNull(roles.output),
                "mirror": VectorOutput.orNull(roles.mirror),
            ]
            return fields
        }
    }

    private static func misc(_ input: [String: Any]) throws -> Any {
        let rows = { (key: String) in try VectorInput.array(input[key], key).map { try VectorInput.object($0, key) } }
        if let lists = input["launchArguments"] {
            return try VectorInput.array(lists, "launchArguments").map { list in
                let arguments = try VectorInput.array(list, "arguments").map { try VectorInput.string($0, "argument") }
                return VectorOutput.orNull(LaunchArguments.showPath(arguments))
            }
        }
        if input["outputPresentation"] != nil {
            let names: [String: OutputPresentation] = ["fullscreen": .fullscreen, "window": .window, "off": .off]
            return try rows("outputPresentation").map { row -> String in
                guard let requested = names[try VectorInput.string(row["requested"], "requested")] else {
                    throw VectorInputError(description: "requested: not fullscreen, window or off")
                }
                let effective = OutputPresentation.effective(
                    requested: requested, mode: try VectorInput.mode(row["mode"]))
                return names.first { $0.value == effective }?.key ?? ""
            }
        }
        if input["droppedFile"] != nil {
            return try rows("droppedFile").map { row -> String in
                let kind = DroppedFile.classify(
                    URL(fileURLWithPath: try VectorInput.string(row["file"], "file")),
                    isFolder: try VectorInput.bool(row["isFolder"], "isFolder"),
                    isVideo: try VectorInput.bool(row["isVideo"], "isVideo"))
                return "\(kind)"
            }
        }
        if input["nearestPoint"] != nil {
            return try rows("nearestPoint").map { row -> Any in
                let point = try numbers(row["point"], 2)
                let rects = try VectorInput.array(row["rects"], "rects").map { try numbers($0, 4) }.map {
                    CGRect(x: $0[0], y: $0[1], width: $0[2], height: $0[3])
                }
                let nearest = ScreenGeometry.nearestPoint(to: CGPoint(x: point[0], y: point[1]), inAnyOf: rects)
                return VectorOutput.orNull(nearest.map { [Double($0.x), Double($0.y)] })
            }
        }
        if input["textTail"] != nil {
            return try rows("textTail").map { row in
                try onDisk { disk in
                    let url = URL(fileURLWithPath: disk.root + "/today.log")
                    if let text = VectorInput.present(row["text"]) { try disk.write(text, to: url) }
                    let count = try VectorInput.int(row["count"], "count")
                    guard
                        let maxBytes = try VectorInput.present(row["maxBytes"]).map({
                            try VectorInput.int($0, "maxBytes")
                        })
                    else { return TextTail.lastLines(of: url, count: count) }
                    return TextTail.lastLines(of: url, count: count, maxBytes: maxBytes)
                }
            }
        }
        if let lists = input["timingStats"] {
            return try VectorInput.array(lists, "timingStats").map {
                VectorOutput.orNull(TimingStats(try numbers($0, nil)).map(stats))
            }
        }
        if let fields = input["recentTimings"] {
            let fields = try VectorInput.object(fields, "recentTimings")
            var recent = RecentTimings(capacity: try VectorInput.int(fields["capacity"], "capacity"))
            for value in try numbers(fields["record"], nil) { recent.record(value) }
            return ["values": recent.values, "stats": VectorOutput.orNull(recent.stats.map(stats))]
        }
        if let fields = input["stressRun"] {
            let fields = try VectorInput.object(fields, "stressRun")
            guard
                var run = StressRun(
                    total: try VectorInput.int(fields["total"], "total"), mode: try VectorInput.mode(fields["mode"]))
            else { return NSNull() }
            for step in try VectorInput.array(fields["steps"], "steps") {
                switch try VectorInput.tagged(step, "step") {
                case ("record", let ms): run.record(try VectorInput.number(ms, "record"))
                case ("count", _): run.count()
                case ("stop", _): run.stop()
                case (let tag, _): throw VectorInputError(description: "step \"\(tag)\" unknown")
                }
            }
            let result: [String: Any] = [
                "total": run.total, "done": run.done, "running": run.running, "timings": run.timings,
                "stats": VectorOutput.orNull(run.stats.map(stats)),
            ]
            return result
        }
        throw VectorInputError(description: "misc: no known family")
    }

    static func numbers(_ value: Any?, _ count: Int?) throws -> [Double] {
        let list = try VectorInput.array(value, "numbers").map { try VectorInput.number($0, "number") }
        guard count == nil || list.count == count else { throw VectorInputError(description: "numbers: wrong count") }
        return list
    }

    private static func stats(_ stats: TimingStats) -> Any {
        ["count": stats.count, "min": stats.min, "average": stats.average, "max": stats.max]
    }
}

// Files under a case's $ROOT; inputs name them "$ROOT/...", anything else stays as written.
struct VectorDisk {
    let root: String

    func path(_ value: Any?, _ what: String) throws -> String {
        let text = try VectorInput.string(value, what)
        return text.hasPrefix("$ROOT/") ? root + text.dropFirst("$ROOT".count) : text
    }

    func url(_ value: Any?, _ what: String) throws -> URL {
        URL(fileURLWithPath: try path(value, what))
    }

    // "$ROOT/a.movie.json#2".
    func place(_ value: Any?) throws -> Place {
        let text = try VectorInput.string(value, "place")
        guard let hash = text.lastIndex(of: "#"), let index = Int(text[text.index(after: hash)...]) else {
            throw VectorInputError(description: "place \"\(text)\": no #index")
        }
        return Place(file: try url(String(text[..<hash]), "place"), index: index)
    }

    // "default", "empty" or { "name", "file" }.
    func slotOverride(_ value: Any?) throws -> SlotOverride {
        switch value as? String {
        case "default": return .useDefault
        case "empty": return .empty
        default:
            let fields = try VectorInput.object(value, "slot")
            return .own(
                SlotEntry(name: try VectorInput.string(fields["name"], "name"), file: try path(fields["file"], "file")))
        }
    }

    func out(_ url: URL) -> String {
        out(url.path)
    }

    func out(_ path: String) -> String {
        let path = path.precomposedStringWithCanonicalMapping
        let root = root.precomposedStringWithCanonicalMapping
        return path.hasPrefix(root + "/") ? "$ROOT" + path.dropFirst(root.count) : path
    }

    func out(_ place: Place) -> String {
        out(place.file) + "#\(place.index)"
    }

    func slotOverride(_ slot: SlotOverride) -> Any {
        switch slot {
        case .useDefault: return "default"
        case .empty: return "empty"
        case .own(let entry): return ["name": entry.name, "file": out(entry.file)]
        }
    }

    func cue(_ cue: Cue) -> Any {
        var fields: [String: Any]
        switch cue.kind {
        case .clip(let clip, let url):
            fields = ["type": "clip", "file": out(url), "title": VectorOutput.nfc(clip.resolvedTitle)]
        case .black: fields = ["type": "black"]
        case .breakScreen(let item): fields = VectorOutput.breakItem(item).merging(["type": "break"]) { _, new in new }
        case .logo(let number): fields = ["type": "logo", "logo": number]
        }
        if let movie = cue.movieIndex { fields["movie"] = movie }
        return fields
    }

    // A ShowError as the app shows it; a missing file by its path, which differs per platform.
    func error(_ error: Error) throws -> Any {
        guard let error = error as? ShowError else { throw error }
        if case .fileMissing(let url) = error { return ["missing": out(url)] }
        return error.description
    }

    // Relative path to content: an object or array is written as JSON, a string as text, a path ending in / a folder.
    func create(_ value: Any?) throws {
        guard let value = VectorInput.present(value) else { return }
        for (name, content) in try VectorInput.object(value, "files") {
            let url = URL(fileURLWithPath: root + "/" + name)
            if name.hasSuffix("/") {
                try FileManager.default.createDirectory(at: url, withIntermediateDirectories: true)
            } else {
                try write(content, to: url)
            }
        }
    }

    func write(_ content: Any, to url: URL) throws {
        try FileManager.default.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
        let data =
            try (content as? String).map { Data($0.utf8) }
            ?? JSONSerialization.data(withJSONObject: content, options: [.fragmentsAllowed])
        try data.write(to: url)
    }

    func lines(_ url: URL) throws -> [String] {
        String(decoding: try Data(contentsOf: url), as: UTF8.self).split(
            separator: "\n", omittingEmptySubsequences: false
        )
        .map(String.init)
    }

    // Every file and folder under $ROOT, folders with a trailing /, NFC, in code point order.
    func tree() throws -> [String] {
        var entries: [String] = []
        let files = FileManager.default
        guard let walker = files.enumerator(atPath: root) else { return [] }
        while let name = walker.nextObject() as? String {
            var isFolder: ObjCBool = false
            _ = files.fileExists(atPath: root + "/" + name, isDirectory: &isFolder)
            entries.append(name.precomposedStringWithCanonicalMapping + (isFolder.boolValue ? "/" : ""))
        }
        // Swift orders NFC strings by code point.
        return entries.sorted()
    }
}
