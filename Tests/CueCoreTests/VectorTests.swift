import Foundation
import Testing

@testable import CueCore

private let vectorsFolder = URL(fileURLWithPath: #filePath).deletingLastPathComponent().deletingLastPathComponent()
    .appendingPathComponent("vectors")

// The shared vectors are the port's spec: CueCore must still compute every stored `expected`.
@Suite struct VectorTests {
    @Test(arguments: [
        "showstate", "keymap", "models", "document", "loader", "slots", "recovery", "clock", "displayroles", "misc",
        "preflight", "cheatsheet", "checkreport", "mcp", "update",
    ])
    func storedExpectationsMatchCueCore(module: String) async throws {
        let url = vectorsFolder.appendingPathComponent("\(module).json")
        let fileName = url.lastPathComponent
        var file = try VectorInput.object(JSONSerialization.jsonObject(with: Data(contentsOf: url)), fileName)
        try #require(file["format"] as? Int == 1, "\(fileName): format is not 1")
        let rewrite = ProcessInfo.processInfo.environment["SUBITO_WRITE_VECTORS"] == "1"
        var cases = try VectorInput.array(file["cases"], "\(fileName) cases")
        for index in cases.indices {
            var entry = try VectorInput.object(cases[index], "\(fileName) case \(index)")
            let label = "\(fileName), case \"\(entry["name"] as? String ?? "#\(index)")\""
            let computed: Any
            do {
                computed = try await Self.run(module, entry["input"])
            } catch {
                Issue.record("\(label): \(error)")
                continue
            }
            if rewrite {
                entry["expected"] = computed
                cases[index] = entry
            } else if let stored = entry["expected"] {
                if let found = VectorJSON.difference(stored, computed, at: "expected") {
                    Issue.record(
                        "\(label): \(found.path) is \(found.stored) in the file, CueCore gives \(found.computed)")
                }
            } else {
                Issue.record("\(label): no expected value, run make vectors")
            }
        }
        guard rewrite else { return }
        file["cases"] = cases
        try Data(VectorJSON.text(file).utf8).write(to: url, options: .atomic)
    }

    private static func run(_ module: String, _ input: Any?) async throws -> Any {
        let input = try VectorInput.object(input, "input")
        switch module {
        case "showstate": return try input["fadesCover"] == nil ? showState(input) : fadesCover(input)
        case "keymap": return try keyMap(input)
        case "models": return try models(input)
        default:
            guard let result = try await VectorRunners.run(module, input) else {
                throw VectorInputError(description: "no runner for \(module)")
            }
            return result
        }
    }

    // Steps may also call the ShowState methods replaceCues, applyEdit, cancelPending and read activePending.
    private static func showState(_ input: [String: Any]) throws -> Any {
        var state = ShowState(cues: try VectorInput.cues(input["cues"] ?? [Any]()))
        if let mode = input["mode"] { state.restoreMode(try VectorInput.mode(mode)) }
        var steps: [Any] = []
        for step in try VectorInput.array(input["steps"], "steps") {
            let step = try VectorInput.object(step, "step")
            let now = VectorInput.t0 + (try VectorInput.number(step["at"], "at"))
            let position = try VectorInput.present(step["livePosition"]).map {
                try VectorInput.number($0, "livePosition")
            }
            let effects: [Effect]
            switch try VectorInput.tagged(step["command"], "command") {
            case ("replaceCues", let cues):
                effects = state.replaceCues(try VectorInput.cues(cues))
            case ("applyEdit", let edit):
                let edit = try VectorInput.object(edit, "applyEdit")
                let indexMap = try VectorInput.array(edit["indexMap"], "indexMap").map { index in
                    try VectorInput.present(index).map { try VectorInput.int($0, "indexMap") }
                }
                effects = state.applyEdit(cues: try VectorInput.cues(edit["cues"]), indexMap: indexMap)
            case ("cancelPending", _):
                state.cancelPending()
                effects = []
            case ("activePending", _):
                let banner = state.activePending(at: now).map(VectorOutput.notice)
                steps.append([["activePending": VectorOutput.orNull(banner)]])
                continue
            default:
                effects = state.handle(try VectorInput.command(step["command"]), now: now, livePosition: position)
            }
            steps.append(effects.map(VectorOutput.effect))
        }
        return ["steps": steps, "final": VectorOutput.snapshot(state)]
    }

    private static func fadesCover(_ input: [String: Any]) throws -> Any {
        try VectorInput.array(input["fadesCover"], "fadesCover").map { row in
            let row = try VectorInput.object(row, "fadesCover row")
            return ShowState.fadesCover(
                from: try VectorInput.cover(row["from"]), to: try VectorInput.cover(row["to"]),
                withGo: try VectorInput.bool(row["withGo"], "withGo"))
        }
    }

    // Through KeyMap.load as the app reads keymap.json; a null keymap means no file.
    private static func keyMap(_ input: [String: Any]) throws -> Any {
        var result: [String: Any] = [:]
        try withTempDir { dir in
            let url = dir.appendingPathComponent("keymap.json")
            if let keymap = VectorInput.present(input["keymap"]) {
                try JSONSerialization.data(withJSONObject: keymap).write(to: url)
            }
            let (map, error) = KeyMap.load(from: url)
            if let error {
                result["error"] = error.description
                return
            }
            var keys: [String: Any] = [:]
            for action in map.actions {
                for chord in map.chords(for: action) { keys[chord.name] = VectorOutput.keyAction(action) }
            }
            result["keys"] = keys
            guard let presses = input["presses"] else { return }
            var pressed: [String: Any] = [:]
            for text in try VectorInput.array(presses, "presses") {
                let text = try VectorInput.string(text, "press")
                guard let chord = KeyChord(text) else { throw VectorInputError(description: "\"\(text)\": no chord") }
                pressed[text] = VectorOutput.keyAction(map.action(for: chord))
            }
            result["presses"] = pressed
        }
        return result
    }

    // The saved text is ShowLoader's writer output as lines; the file is each line plus "\n".
    private static func models(_ input: [String: Any]) throws -> Any {
        let kind = try VectorInput.string(input["kind"], "kind")
        let data = try JSONSerialization.data(withJSONObject: try VectorInput.object(input["show"], "show"))
        let file = URL(fileURLWithPath: "\(VectorInput.root)/show.\(kind).json")
        let lines = { (text: String) in text.split(separator: "\n", omittingEmptySubsequences: false).map(String.init) }
        do {
            switch kind {
            case "movie":
                let movie = try ShowLoader.decode(Movie.self, from: data, file: file)
                return ["decoded": VectorOutput.movie(movie), "saved": lines(try ShowLoader.text(movie))]
            case "concert":
                let concert = try ShowLoader.decode(Concert.self, from: data, file: file)
                return ["decoded": VectorOutput.concert(concert), "saved": lines(try ShowLoader.text(concert))]
            default:
                throw VectorInputError(description: "kind \"\(kind)\": not movie or concert")
            }
        } catch let error as ShowError {
            return ["error": error.description]
        }
    }
}
