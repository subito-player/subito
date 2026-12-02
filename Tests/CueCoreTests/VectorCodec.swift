import Foundation

@testable import CueCore

struct VectorInputError: Error, CustomStringConvertible {
    let description: String
}

// The layout of Tests/vectors: sorted keys, 2-space indent, containers that fit in a line stay on one.
enum VectorJSON {
    static let width = 120
    private static let leading = ["format", "name", "input", "expected", "type"]

    static func text(_ value: Any) -> String {
        render(value, indent: "", lead: 0) + "\n"
    }

    static func flat(_ value: Any) -> String {
        if let array = value as? [Any] {
            return "[" + array.map(flat).joined(separator: ", ") + "]"
        }
        if let object = value as? [String: Any] {
            guard !object.isEmpty else { return "{}" }
            return "{ " + keys(object).map { scalar($0) + ": " + flat(object[$0] ?? NSNull()) }.joined(separator: ", ")
                + " }"
        }
        return scalar(value)
    }

    // The first value that differs, with its path from `path` (as `expected.steps[2][0]`) and both sides.
    static func difference(_ stored: Any, _ computed: Any, at path: String) -> (
        path: String, stored: String, computed: String
    )? {
        if let old = stored as? [Any], let new = computed as? [Any] {
            for (index, pair) in zip(old, new).enumerated() {
                if let found = difference(pair.0, pair.1, at: "\(path)[\(index)]") { return found }
            }
            guard old.count != new.count else { return nil }
            let index = min(old.count, new.count)
            return (
                "\(path)[\(index)]", old.indices.contains(index) ? flat(old[index]) : "missing",
                new.indices.contains(index) ? flat(new[index]) : "missing"
            )
        }
        if let old = stored as? [String: Any], let new = computed as? [String: Any] {
            for key in keys(old.merging(new) { first, _ in first }) {
                guard let oldValue = old[key], let newValue = new[key] else {
                    return ("\(path).\(key)", old[key].map(flat) ?? "missing", new[key].map(flat) ?? "missing")
                }
                if let found = difference(oldValue, newValue, at: "\(path).\(key)") { return found }
            }
            return nil
        }
        let (old, new) = (flat(stored), flat(computed))
        if let oldNumber = number(stored), let newNumber = number(computed) {
            return oldNumber == newNumber ? nil : (path, old, new)
        }
        return old.utf8.elementsEqual(new.utf8) ? nil : (path, old, new)
    }

    // Foundation keeps booleans as NSNumber too; they are no numbers here.
    private static func number(_ value: Any) -> Double? {
        guard let number = value as? NSNumber, CFGetTypeID(number) != CFBooleanGetTypeID() else { return nil }
        return number.doubleValue
    }

    private static func keys(_ object: [String: Any]) -> [String] {
        object.keys.sorted { (rank($0), $0) < (rank($1), $1) }
    }

    private static func rank(_ key: String) -> Int {
        leading.firstIndex(of: key) ?? leading.count
    }

    private static func render(_ value: Any, indent: String, lead: Int) -> String {
        let line = flat(value)
        guard indent.count + lead + line.count > width else { return line }
        let inner = indent + "  "
        if let array = value as? [Any], !array.isEmpty {
            let items = array.map { inner + render($0, indent: inner, lead: 0) }
            return "[\n" + items.joined(separator: ",\n") + "\n" + indent + "]"
        }
        if let object = value as? [String: Any], !object.isEmpty {
            let items = keys(object).map { key in
                let name = scalar(key) + ": "
                return inner + name + render(object[key] ?? NSNull(), indent: inner, lead: name.count)
            }
            return "{\n" + items.joined(separator: ",\n") + "\n" + indent + "}"
        }
        return line
    }

    // Combining marks as \u escapes: an NFD name stays visible and no editor can normalise it away.
    private static func scalar(_ value: Any) -> String {
        // Shortest round-trip form (0.3, not 0.29999999999999999); whole numbers without a fraction.
        if let number = number(value) {
            return number.rounded() == number && abs(number) < 1e15 ? String(Int64(number)) : "\(number)"
        }
        guard JSONSerialization.isValidJSONObject([value]),
            let data = try? JSONSerialization.data(
                withJSONObject: value, options: [.fragmentsAllowed, .withoutEscapingSlashes])
        else { return "\(value)" }
        return String(decoding: data, as: UTF8.self).unicodeScalars.map { scalar in
            switch scalar.properties.generalCategory {
            case .nonspacingMark, .spacingMark, .enclosingMark:
                return scalar.value <= 0xFFFF ? String(format: "\\u%04x", scalar.value) : String(scalar)
            default:
                return String(scalar)
            }
        }.joined()
    }
}

// Inputs as people write them; plain JSON values, nothing a QJsonDocument cannot read.
enum VectorInput {
    static let root = "/vectors"
    static let t0 = Date(timeIntervalSinceReferenceDate: 0)

    static func present(_ value: Any?) -> Any? {
        value is NSNull ? nil : value
    }

    static func object(_ value: Any?, _ what: String) throws -> [String: Any] {
        guard let object = value as? [String: Any] else { throw VectorInputError(description: "\(what): no object") }
        return object
    }

    static func array(_ value: Any?, _ what: String) throws -> [Any] {
        guard let array = value as? [Any] else { throw VectorInputError(description: "\(what): no array") }
        return array
    }

    static func string(_ value: Any?, _ what: String) throws -> String {
        guard let string = value as? String else { throw VectorInputError(description: "\(what): no string") }
        return string
    }

    static func number(_ value: Any?, _ what: String) throws -> Double {
        guard let number = value as? Double else { throw VectorInputError(description: "\(what): no number") }
        return number
    }

    static func int(_ value: Any?, _ what: String) throws -> Int {
        guard let number = value as? Int else { throw VectorInputError(description: "\(what): no integer") }
        return number
    }

    static func bool(_ value: Any?, _ what: String) throws -> Bool {
        guard let flag = value as? Bool else { throw VectorInputError(description: "\(what): no boolean") }
        return flag
    }

    // "go" or { "seekLive": -5 }.
    static func tagged(_ value: Any?, _ what: String) throws -> (tag: String, payload: Any?) {
        if let tag = value as? String { return (tag, nil) }
        if let object = value as? [String: Any], object.count == 1, let (tag, payload) = object.first {
            return (tag, payload)
        }
        throw VectorInputError(description: "\(what): neither a name nor an object with one key")
    }

    static func url(_ value: Any?) throws -> URL {
        let path = try string(value, "file")
        guard path.hasPrefix("$ROOT/") else { throw VectorInputError(description: "\(path): not under $ROOT") }
        return URL(fileURLWithPath: root + path.dropFirst("$ROOT".count))
    }

    static func slot(_ value: Any?) throws -> Slot {
        switch value as? String {
        case "a": return .a
        case "b": return .b
        default: throw VectorInputError(description: "slot: not \"a\" or \"b\"")
        }
    }

    static func mode(_ value: Any?) throws -> Mode {
        guard let text = value as? String, let mode = Mode(rawValue: text) else {
            throw VectorInputError(description: "mode: not \"rehearsal\" or \"concert\"")
        }
        return mode
    }

    static func cover(_ value: Any?) throws -> Cover? {
        guard let value = present(value) else { return nil }
        let (tag, payload) = try tagged(value, "cover")
        switch tag {
        case "black": return .black
        case "logo": return .logo(try int(payload, "logo"))
        default: throw VectorInputError(description: "cover: unknown \"\(tag)\"")
        }
    }

    static func cues(_ value: Any?) throws -> [Cue] {
        try array(value, "cues").map(cue)
    }

    static func cue(_ value: Any) throws -> Cue {
        let fields = try object(value, "cue")
        let movie = try present(fields["movie"]).map { try int($0, "movie") }
        switch try string(fields["type"], "cue type") {
        case "clip":
            let url = try url(fields["file"])
            let clip = Clip(
                file: url.lastPathComponent, number: try present(fields["number"]).map { try int($0, "number") },
                plannedEndS: try present(fields["plannedEnd"]).map { try number($0, "plannedEnd") })
            return Cue(kind: .clip(clip, url), movieIndex: movie)
        case "black":
            return Cue(kind: .black, movieIndex: movie)
        case "logo":
            return Cue(kind: .logo(try int(fields["logo"], "logo")), movieIndex: movie)
        case "break":
            let item = BreakItem(
                minutes: try number(fields["minutes"], "minutes"),
                countdown: try present(fields["countdown"]).map { try bool($0, "countdown") } ?? false,
                text: try present(fields["text"]).map { try string($0, "text") })
            return Cue(kind: .breakScreen(item), movieIndex: movie)
        case let other:
            throw VectorInputError(description: "cue type \"\(other)\" unknown")
        }
    }

    static func command(_ value: Any?) throws -> Command {
        let (tag, payload) = try tagged(value, "command")
        switch tag {
        case "go": return .go
        case "playPause": return .playPause
        case "toggleCover":
            guard let cover = try cover(payload) else { throw VectorInputError(description: "toggleCover: no cover") }
            return .toggleCover(cover)
        case "seekLive": return .seekLive(by: try number(payload, tag))
        case "restartLive": return .restartLive
        case "parkArmed": return .parkArmed(by: try number(payload, tag))
        case "parkArmedAt": return .parkArmedAt(try number(payload, tag))
        case "armNext": return .armNext
        case "armPrevious": return .armPrevious
        case "armNumber": return .armNumber(try int(payload, tag))
        case "arm": return .arm(index: try int(payload, tag))
        case "toggleMute": return .toggleMute
        case "requestMode": return .requestMode(try mode(payload))
        case "unlockEditing": return .unlockEditing
        case "lockEditing": return .lockEditing
        case "requestQuit": return .requestQuit
        case "confirmQuitByClick": return .confirmQuitByClick
        case "armedReady":
            let fields = try object(payload, tag)
            return .armedReady(
                try slot(fields["slot"]), try url(fields["file"]), duration: try number(fields["duration"], "duration"))
        case "liveEnded": return .liveEnded(try slot(payload))
        default: throw VectorInputError(description: "command \"\(tag)\" unknown")
        }
    }
}

enum VectorOutput {
    static func orNull(_ value: Any?) -> Any {
        value ?? NSNull()
    }

    // Every string NFC, for names a file system may hand back decomposed.
    static func nfc(_ value: Any) -> Any {
        if let text = value as? String { return text.precomposedStringWithCanonicalMapping }
        if let array = value as? [Any] { return array.map(nfc) }
        if let object = value as? [String: Any] { return object.mapValues(nfc) }
        return value
    }

    // NFC, as the show files are, so both sides compare the same form whatever their file APIs return.
    static func path(_ url: URL) -> String {
        let root = VectorInput.root
        let path = url.path.precomposedStringWithCanonicalMapping
        return path.hasPrefix(root + "/") ? "$ROOT" + path.dropFirst(root.count) : path
    }

    static func slot(_ slot: Slot) -> String {
        slot == .a ? "a" : "b"
    }

    static func cover(_ cover: Cover?) -> Any {
        switch cover {
        case .black?: return "black"
        case .logo(let number)?: return ["logo": number]
        case nil: return NSNull()
        }
    }

    static func breakItem(_ item: BreakItem) -> [String: Any] {
        ["minutes": item.minutes, "countdown": item.countdown, "text": orNull(item.text)]
    }

    static func base(_ base: Base) -> Any {
        switch base {
        case .black: return "black"
        case .logo(let number): return ["logo": number]
        case .breakScreen(let item, let startedAt):
            return [
                "break": breakItem(item).merging(["startedAt": startedAt.timeIntervalSince(VectorInput.t0)]) { _, new in
                    new
                }
            ]
        case .clip(let slot): return ["clip": Self.slot(slot)]
        }
    }

    static func notice(_ notice: Notice) -> Any {
        switch notice {
        case .nothingArmed: return "nothingArmed"
        case .armedNotReady: return "armedNotReady"
        case .soundLockedInConcert: return "soundLockedInConcert"
        case .confirmUnmute: return "confirmUnmute"
        case .confirmMode(let mode): return ["confirmMode": mode.rawValue]
        case .confirmUnlock: return "confirmUnlock"
        case .confirmQuit: return "confirmQuit"
        case .confirmQuitClick: return "confirmQuitClick"
        case .pictureEmpty(let number): return ["pictureEmpty": number]
        case .pictureCannotLoad(let number, let file): return ["pictureCannotLoad": ["picture": number, "file": file]]
        }
    }

    static func effect(_ effect: Effect) -> Any {
        switch effect {
        case .load(let slot, let url, let time):
            return ["load": ["slot": Self.slot(slot), "file": path(url), "at": time]]
        case .seekTo(let slot, let time): return ["seekTo": ["slot": Self.slot(slot), "to": time]]
        case .seekBy(let slot, let delta): return ["seekBy": ["slot": Self.slot(slot), "by": delta]]
        case .play(let slot): return ["play": Self.slot(slot)]
        case .pause(let slot): return ["pause": Self.slot(slot)]
        case .show(let base): return ["show": Self.base(base)]
        case .setCover(let cover): return ["setCover": Self.cover(cover)]
        case .setMuted(let muted): return ["setMuted": muted]
        case .notice(let notice): return ["notice": Self.notice(notice)]
        case .quit: return "quit"
        }
    }

    static func command(_ command: Command) -> Any {
        switch command {
        case .go: return "go"
        case .playPause: return "playPause"
        case .toggleCover(let cover): return ["toggleCover": Self.cover(cover)]
        case .seekLive(let delta): return ["seekLive": delta]
        case .restartLive: return "restartLive"
        case .parkArmed(let delta): return ["parkArmed": delta]
        case .parkArmedAt(let time): return ["parkArmedAt": time]
        case .armNext: return "armNext"
        case .armPrevious: return "armPrevious"
        case .armNumber(let number): return ["armNumber": number]
        case .arm(let index): return ["arm": index]
        case .toggleMute: return "toggleMute"
        case .requestMode(let mode): return ["requestMode": mode.rawValue]
        case .unlockEditing: return "unlockEditing"
        case .lockEditing: return "lockEditing"
        case .requestQuit: return "requestQuit"
        case .confirmQuitByClick: return "confirmQuitByClick"
        case .armedReady(let slot, let url, let duration):
            return ["armedReady": ["slot": Self.slot(slot), "file": path(url), "duration": duration]]
        case .liveEnded(let slot): return ["liveEnded": Self.slot(slot)]
        }
    }

    static func keyAction(_ action: KeyAction?) -> Any {
        switch action {
        case .command(let command)?: return Self.command(command)
        case .toggleAdvanced?: return "advanced"
        case nil: return NSNull()
        }
    }

    static func snapshot(_ state: ShowState) -> Any {
        let fields: [String: Any] = [
            "liveIndex": orNull(state.liveIndex), "armedIndex": orNull(state.armedIndex), "armedAt": state.armedAt,
            "armedReady": state.armedReady, "base": base(state.base), "cover": cover(state.cover),
            "livePlaying": state.livePlaying, "mode": state.mode.rawValue, "muted": state.muted,
            "editUnlocked": state.editUnlocked, "pending": orNull(state.pending.map(notice)),
        ]
        return fields
    }

    static func movie(_ movie: Movie) -> Any {
        let fields: [String: Any] = [
            "title": movie.title, "colour": orNull(movie.colour), "items": movie.items.map(item),
        ]
        return fields
    }

    static func concert(_ concert: Concert) -> Any {
        let fields: [String: Any] = [
            "title": concert.title, "logos": concert.logos.map { orNull($0.map(logo)) },
            "slots": concert.slots.map(slotOverride), "items": concert.items.map(item),
        ]
        return fields
    }

    static func logo(_ logo: Logo) -> Any {
        ["name": logo.name, "file": logo.path, "loops": logo.loops]
    }

    static func slotOverride(_ slot: SlotOverride) -> Any {
        switch slot {
        case .useDefault: return "default"
        case .empty: return "empty"
        case .own(let entry): return logo(entry.logo)
        }
    }

    // The number and title the app shows, from the file name when the show leaves them out.
    static func item(_ item: Item) -> Any {
        switch item {
        case .clip(let clip):
            let fields: [String: Any] = [
                "file": clip.file, "number": orNull(clip.resolvedNumber), "title": clip.resolvedTitle,
                "plannedEnd": orNull(clip.plannedEndS), "tail": orNull(clip.tailS), "colour": orNull(clip.colour),
                "brief": orNull(clip.brief),
            ]
            return ["clip": fields]
        case .black: return "black"
        case .breakScreen(let item): return ["break": breakItem(item)]
        case .logo(let item): return ["logo": item.logo]
        case .movie(let ref): return ["movie": ref.file]
        }
    }
}
