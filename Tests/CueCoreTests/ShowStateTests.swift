import Foundation
import Testing

@testable import CueCore

private let t0 = Date(timeIntervalSinceReferenceDate: 0)
private let breakItem = BreakItem(minutes: 20, countdown: true, text: "Szünet")

private func clipCue(_ number: Int, movie: Int?, plannedEnd: Double? = nil) -> Cue {
    let url = URL(fileURLWithPath: "/show/m\(movie ?? -1)/\(number).mp4")
    return Cue(kind: .clip(Clip(file: "c.mp4", number: number, plannedEndS: plannedEnd), url), movieIndex: movie)
}

private func url(_ cue: Cue) -> URL {
    guard case .clip(_, let url) = cue.kind else { fatalError("not a clip cue") }
    return url
}

private let show: [Cue] = [
    Cue(kind: .black, movieIndex: nil),
    clipCue(0, movie: 0),
    clipCue(1, movie: 0),
    Cue(kind: .black, movieIndex: 0),
    Cue(kind: .breakScreen(breakItem), movieIndex: nil),
    clipCue(0, movie: 1),
    clipCue(1, movie: 1),
    Cue(kind: .logo(2), movieIndex: nil),
]

private let movie: [Cue] = [
    clipCue(0, movie: 0, plannedEnd: 30),
    Cue(kind: .black, movieIndex: 0),
    clipCue(1, movie: 0, plannedEnd: 20),
    clipCue(2, movie: 0, plannedEnd: 100),
    clipCue(3, movie: 0),
    clipCue(4, movie: 0),
]

extension ShowState {
    @discardableResult
    fileprivate mutating func send(
        _ command: Command, at seconds: Double = 0, livePosition: Double? = nil
    ) -> [Effect] {
        handle(command, now: t0 + seconds, livePosition: livePosition)
    }

    @discardableResult
    fileprivate mutating func ready(_ slot: Slot, _ index: Int, duration: Double = 100) -> [Effect] {
        send(.armedReady(slot, url(cues[index]), duration: duration))
    }

    fileprivate static func loaded(_ cues: [Cue] = show) -> ShowState {
        var state = ShowState()
        _ = state.replaceCues(cues)
        return state
    }

    fileprivate static func clip1LiveOnA() -> ShowState {
        var state = loaded()
        state.send(.arm(index: 1))
        state.ready(.a, 1)
        state.send(.go)
        return state
    }

    fileprivate static func liveOnA(_ index: Int, of cues: [Cue] = movie) -> ShowState {
        var state = loaded(cues)
        state.send(.arm(index: index))
        state.ready(.a, index)
        state.send(.go)
        return state
    }
}

@Suite struct ArmingTests {
    @Test func launchStateIsBlackMutedRehearsalWithNothingArmed() {
        let state = ShowState(cues: show)
        #expect(state.cues == show)
        #expect(state.base == .black)
        #expect(state.cover == nil)
        #expect(state.muted)
        #expect(state.mode == .rehearsal)
        #expect(state.liveIndex == nil)
        #expect(state.armedIndex == nil)
        #expect(!state.armedReady)
        #expect(!state.livePlaying)
        #expect(state.pending == nil)
    }

    @Test func clipLoadsIntoTheFreeSlotAndIsNotReadyUntilItReports() {
        let cues = [clipCue(0, movie: 0)]
        var state = ShowState()
        #expect(state.replaceCues(cues) == [.load(.a, url(cues[0]), at: 0)])
        #expect(state.armedIndex == 0)
        #expect(!state.armedReady)
        #expect(state.ready(.a, 0) == [])
        #expect(state.armedReady)

        var live = ShowState.clip1LiveOnA()
        #expect(live.send(.arm(index: 5)) == [.load(.b, url(show[5]), at: 0)])
    }

    @Test func armedSlotIsTheSlotTheArmedClipLoadsInto() {
        var state = ShowState.loaded()
        #expect(state.armedSlot == nil)
        #expect(state.send(.arm(index: 1)) == [.load(.a, url(show[1]), at: 0)])
        #expect(state.armedSlot == .a)
        state.ready(.a, 1)
        #expect(state.send(.go).last == .load(.b, url(show[2]), at: 0))
        #expect(state.armedSlot == .b)
        state.send(.arm(index: 3))
        #expect(state.armedSlot == nil)
    }

    @Test(arguments: [0, 3, 4, 7])
    func blackBreakAndLogoAreReadyImmediately(index: Int) {
        var state = ShowState.loaded()
        state.send(.arm(index: 1))
        #expect(state.send(.arm(index: index)) == [])
        #expect(state.armedReady)
    }

    @Test func nextAndPreviousStepWithinBoundsAndResetParking() {
        var state = ShowState.loaded()
        #expect(state.send(.armPrevious) == [])
        #expect(state.armedIndex == 0)
        #expect(state.send(.armNext) == [.load(.a, url(show[1]), at: 0)])
        state.ready(.a, 1)
        state.send(.parkArmedAt(40))
        #expect(state.send(.armNext) == [.load(.a, url(show[2]), at: 0)])
        #expect(state.armedIndex == 2)
        #expect(state.armedAt == 0)
        #expect(!state.armedReady)
        state.send(.arm(index: show.count - 1))
        #expect(state.send(.armNext) == [])
        #expect(state.armedIndex == show.count - 1)
    }

    @Test func withNothingArmedNextAndPreviousStartFromTheLiveCue() {
        let cues = [clipCue(0, movie: 0), clipCue(1, movie: 0)]
        var state = ShowState.loaded(cues)
        state.ready(.a, 0)
        state.send(.go)
        state.ready(.b, 1)
        state.send(.go)
        #expect(state.armedIndex == nil)
        #expect(state.send(.armNext) == [])
        #expect(state.armedIndex == nil)
        #expect(state.send(.armPrevious) == [.load(.a, url(cues[0]), at: 0)])
        #expect(state.armedIndex == 0)
    }

    @Test func digitArmsThatClipNumberInTheArmedMovie() {
        var state = ShowState.loaded()
        #expect(state.send(.armNumber(1)) == [.load(.a, url(show[2]), at: 0)])
        state.send(.arm(index: 6))
        #expect(state.send(.armNumber(0)) == [.load(.a, url(show[5]), at: 0)])
        let before = state
        #expect(state.send(.armNumber(7)) == [])
        #expect(state == before)
    }

    @Test func digitFallsBackToTheLiveMovieWhenTheArmedCueHasNone() {
        var state = ShowState.loaded()
        state.send(.arm(index: 5))
        state.ready(.a, 5)
        state.send(.go)
        state.send(.arm(index: 7))
        #expect(state.send(.armNumber(1)) == [.load(.b, url(show[6]), at: 0)])
    }

    @Test func listClickArmsOnlyValidIndices() {
        var state = ShowState.loaded()
        let before = state
        #expect(state.send(.arm(index: -1)) == [])
        #expect(state.send(.arm(index: show.count)) == [])
        #expect(state == before)
        #expect(state.send(.arm(index: 6)) == [.load(.a, url(show[6]), at: 0)])
        #expect(state.armedIndex == 6)
    }
}

@Suite struct GoTests {
    @Test func refusedWhenNothingArmedOrClipNotReady() {
        var empty = ShowState(cues: show)
        let emptyBefore = empty
        #expect(empty.send(.go) == [.notice(.nothingArmed)])
        #expect(empty == emptyBefore)

        var state = ShowState.loaded()
        state.send(.arm(index: 1))
        let before = state
        #expect(state.send(.go) == [.notice(.armedNotReady)])
        #expect(state == before)
    }

    @Test func clipToClipSwapsSlotsAndPreloadsTheNextIntoTheOldOne() {
        let cues = [clipCue(0, movie: 0), clipCue(1, movie: 0), clipCue(2, movie: 0)]
        var state = ShowState.loaded(cues)
        state.ready(.a, 0)
        state.send(.go)
        state.ready(.b, 1)
        #expect(state.send(.go) == [.show(.clip(.b)), .play(.b), .pause(.a), .load(.a, url(cues[2]), at: 0)])
    }

    @Test func readyClipGoesLiveClearsCoverAndArmsTheNext() {
        var state = ShowState.loaded()
        state.send(.arm(index: 1))
        state.ready(.a, 1)
        state.send(.toggleCover(.black))
        #expect(
            state.send(.go) == [.show(.clip(.a)), .setCover(nil), .play(.a), .load(.b, url(show[2]), at: 0)])
        #expect(state.liveIndex == 1)
        #expect(state.base == .clip(.a))
        #expect(state.livePlaying)
        #expect(state.cover == nil)
        #expect(state.armedIndex == 2)
        #expect(!state.armedReady)

        state.ready(.b, 2)
        #expect(state.send(.go) == [.show(.clip(.b)), .play(.b), .pause(.a)])
        #expect(state.armedIndex == 3)
        #expect(state.armedReady)
    }

    @Test func blackBreakAndLogoEndTheLiveClip() {
        var state = ShowState.clip1LiveOnA()
        state.send(.arm(index: 3))
        state.send(.toggleCover(.logo(1)))
        #expect(state.send(.go) == [.show(.black), .setCover(nil), .pause(.a)])
        #expect(state.liveIndex == 3)
        #expect(state.base == .black)
        #expect(!state.livePlaying)
        #expect(state.cover == nil)
        #expect(
            state.send(.go, at: 10) == [
                .show(.breakScreen(breakItem, startedAt: t0 + 10)), .load(.a, url(show[5]), at: 0),
            ])
        state.send(.arm(index: 7))
        #expect(state.send(.go) == [.show(.logo(2))])
    }

    @Test func goOnTheLastCueLeavesNothingArmed() {
        var state = ShowState.loaded()
        state.send(.arm(index: show.count - 1))
        state.send(.go)
        #expect(state.armedIndex == nil)
        #expect(state.send(.go) == [.notice(.nothingArmed)])
    }
}

@Suite struct LiveClipTests {
    @Test func coverKeyTogglesAndSwapsWithoutTouchingPlayback() {
        var state = ShowState.clip1LiveOnA()
        #expect(state.send(.toggleCover(.black)) == [.setCover(.black)])
        #expect(state.send(.toggleCover(.logo(1))) == [.setCover(.logo(1))])
        #expect(state.cover == .logo(1))
        #expect(state.send(.toggleCover(.logo(1))) == [.setCover(nil)])
        #expect(state.cover == nil)
        #expect(state.livePlaying)

        state.send(.playPause)
        state.send(.toggleCover(.black))
        state.send(.toggleCover(.black))
        #expect(!state.livePlaying)
    }

    @Test func playPauseActsOnTheLiveClipEvenWhenCovered() {
        var idle = ShowState.loaded()
        #expect(idle.send(.playPause) == [])

        var state = ShowState.clip1LiveOnA()
        state.send(.toggleCover(.black))
        #expect(state.send(.playPause) == [.pause(.a)])
        #expect(!state.livePlaying)
        #expect(state.send(.playPause) == [.play(.a)])
        #expect(state.livePlaying)
    }

    @Test func endedClipHoldsItsLastFrame() {
        var state = ShowState.clip1LiveOnA()
        state.send(.liveEnded(.a))
        #expect(!state.livePlaying)
        #expect(state.send(.playPause) == [])
        #expect(state.base == .clip(.a))
    }

    @Test func seekAndRestartTargetTheLiveSlot() {
        var idle = ShowState.loaded()
        #expect(idle.send(.seekLive(by: 5)) == [])
        #expect(idle.send(.restartLive) == [])

        var state = ShowState.clip1LiveOnA()
        #expect(state.send(.seekLive(by: -30)) == [.seekBy(.a, -30)])
        #expect(state.send(.restartLive) == [.seekTo(.a, 0)])
        #expect(state.livePlaying)
    }

    @Test func restartAfterTheEndWaitsForPlay() {
        var state = ShowState.clip1LiveOnA()
        state.send(.liveEnded(.a))
        #expect(state.send(.restartLive) == [.seekTo(.a, 0)])
        #expect(!state.livePlaying)
        #expect(state.send(.playPause) == [.play(.a)])
    }

    @Test func aLiveClipRunsCoveredOrNotUntilPausedOrEnded() {
        #expect(!ShowState.loaded().liveClipRunning)
        var state = ShowState.clip1LiveOnA()
        #expect(state.liveClipRunning)
        state.send(.toggleCover(.black))
        #expect(state.liveClipRunning)
        state.send(.playPause)
        #expect(!state.liveClipRunning)
        state.send(.playPause)
        state.send(.liveEnded(.a))
        #expect(!state.liveClipRunning)

        var black = ShowState.clip1LiveOnA()
        black.ready(.b, 2)
        black.send(.go)
        black.send(.go)
        #expect(black.base == .black)
        #expect(!black.liveClipRunning)
    }

    @Test func seekingBackFromTheEndAllowsPlayAgain() {
        var state = ShowState.clip1LiveOnA()
        state.send(.liveEnded(.a))
        state.send(.seekLive(by: 5))
        #expect(state.send(.playPause) == [])
        state.send(.seekLive(by: -5))
        #expect(state.send(.playPause) == [.play(.a)])
    }
}

@Suite struct CrossBackTests {
    @Test func rehearsalLeftPastZeroContinuesBeforeThePreviousPlannedEnd() {
        var state = ShowState.liveOnA(4)
        #expect(state.send(.seekLive(by: -5), livePosition: 2) == [.load(.b, url(movie[3]), at: 0)])
        #expect(state.base == .clip(.a))
        #expect(state.ready(.b, 3, duration: 120) == [.seekTo(.b, 97)])
        #expect(state.base == .clip(.a))
        #expect(
            state.ready(.b, 3, duration: 120) == [
                .show(.clip(.b)), .play(.b), .pause(.a), .load(.a, url(movie[4]), at: 0),
            ])
        #expect(state.liveIndex == 3)
        #expect(state.base == .clip(.b))
        #expect(state.livePlaying)
        #expect(state.armedIndex == 4)
    }

    @Test func concertLeftStopsAtZero() {
        var state = ShowState.liveOnA(4)
        state.restoreMode(.concert)
        let before = state
        #expect(state.send(.seekLive(by: -5), livePosition: 2) == [.seekBy(.a, -5)])
        #expect(state == before)
    }

    @Test(arguments: [Cue.Kind.black, .logo(1), .breakScreen(breakItem)])
    func leftAfterAnItemThatIsNoClipStopsAtZero(previous: Cue.Kind) {
        var state = ShowState.liveOnA(1, of: [Cue(kind: previous, movieIndex: 0), movie[2]])
        let before = state
        #expect(state.send(.seekLive(by: -5), livePosition: 2) == [.seekBy(.a, -5)])
        #expect(state == before)
    }

    // No planned end before, first cue, a step that stays in the clip, an unknown position.
    @Test(arguments: [(5, 2), (0, 2), (4, 10), (4, nil)] as [(Int, Double?)])
    func otherwiseLeftStopsAtZero(live: Int, position: Double?) {
        var state = ShowState.liveOnA(live)
        let before = state
        #expect(state.send(.seekLive(by: -5), livePosition: position) == [.seekBy(.a, -5)])
        #expect(state == before)
    }

    @Test func leftOnTheFirstClipOfAMovieStopsAtZero() {
        let cues = [clipCue(5, movie: 0, plannedEnd: 100), clipCue(0, movie: 1)]
        var state = ShowState.liveOnA(1, of: cues)
        let before = state
        #expect(state.send(.seekLive(by: -5), livePosition: 2) == [.seekBy(.a, -5)])
        #expect(state == before)
    }

    @Test func aStepLongerThanThePlannedEndLandsAtZero() {
        var state = ShowState.liveOnA(3)
        #expect(state.send(.seekLive(by: -30), livePosition: 2) == [.load(.b, url(movie[2]), at: 0)])
        #expect(
            state.ready(.b, 2) == [.show(.clip(.b)), .play(.b), .pause(.a), .load(.a, url(movie[3]), at: 0)])
        #expect(state.liveIndex == 2)
    }

    @Test func aPausedClipCrossesPaused() {
        var state = ShowState.liveOnA(4)
        state.send(.playPause)
        state.send(.seekLive(by: -5), livePosition: 2)
        state.ready(.b, 3)
        #expect(state.ready(.b, 3) == [.show(.clip(.b)), .pause(.a), .load(.a, url(movie[4]), at: 0)])
        #expect(!state.livePlaying)
    }

    @Test func theCoverStays() {
        var state = ShowState.liveOnA(4)
        state.send(.toggleCover(.logo(1)))
        state.send(.seekLive(by: -5), livePosition: 2)
        state.ready(.b, 3)
        #expect(
            state.ready(.b, 3) == [.show(.clip(.b)), .play(.b), .pause(.a), .load(.a, url(movie[4]), at: 0)])
        #expect(state.cover == .logo(1))
    }

    @Test func seeksWhilePendingMoveTheLanding() {
        var state = ShowState.liveOnA(4)
        state.send(.seekLive(by: -5), livePosition: 2)
        #expect(state.send(.seekLive(by: -5), livePosition: 1.5) == [])
        #expect(state.ready(.b, 3) == [.seekTo(.b, 92)])
        #expect(state.send(.seekLive(by: -5), livePosition: 1.5) == [.seekTo(.b, 87)])
        #expect(state.send(.seekLive(by: 30), livePosition: 1.5) == [.seekTo(.b, 99.5)])
        #expect(state.ready(.b, 3).first == .show(.clip(.b)))
        #expect(state.liveIndex == 3)
    }

    @Test func armingWhilePendingCancelsTheCrossing() {
        var state = ShowState.liveOnA(4)
        state.send(.seekLive(by: -5), livePosition: 2)
        #expect(state.send(.armNext) == [.load(.b, url(movie[4]), at: 0)])
        #expect(state.ready(.b, 4) == [])
        #expect(state.liveIndex == 4)
        #expect(state.base == .clip(.a))
        #expect(state.send(.seekLive(by: -5), livePosition: 10) == [.seekBy(.a, -5)])
    }

    @Test func anEditWhilePendingCancelsTheCrossing() {
        var state = ShowState.liveOnA(4)
        state.send(.seekLive(by: -5), livePosition: 2)
        var cues = movie
        cues[3] = clipCue(2, movie: 0, plannedEnd: 50)
        #expect(state.applyEdit(cues: cues, indexMap: movie.indices.map { $0 }) == [])
        state.ready(.b, 3)
        #expect(state.ready(.b, 3) == [])
        #expect(state.liveIndex == 4)
        #expect(state.base == .clip(.a))
    }

    @Test func aModeChangeWhilePendingCancelsTheCrossing() {
        var state = ShowState.liveOnA(4)
        state.send(.seekLive(by: -5), livePosition: 2)
        state.send(.requestMode(.concert))
        state.send(.requestMode(.concert))
        #expect(state.mode == .concert)
        state.ready(.b, 3)
        #expect(state.ready(.b, 3) == [])
        #expect(state.liveIndex == 4)
        #expect(state.base == .clip(.a))
        #expect(state.send(.seekLive(by: -5), livePosition: 2) == [.seekBy(.a, -5)])
    }
}

@Suite struct CoverFadeTests {
    @Test func logoOnAndOffFadeOverThePicture() {
        #expect(ShowState.fadesCover(from: nil, to: .logo(1), withGo: false))
        #expect(ShowState.fadesCover(from: nil, to: .logo(2), withGo: false))
        #expect(ShowState.fadesCover(from: .logo(1), to: nil, withGo: false))
        #expect(ShowState.fadesCover(from: .logo(2), to: nil, withGo: false))
    }

    // Slot n is picture n + 2.
    @Test func aSlotFadesLikeALogo() {
        #expect(ShowState.fadesCover(from: nil, to: .logo(5), withGo: false))
        #expect(ShowState.fadesCover(from: .logo(8), to: nil, withGo: false))
        #expect(!ShowState.fadesCover(from: .logo(5), to: nil, withGo: true))
    }

    @Test func blackAndEveryCoverSwapCut() {
        let cuts: [(Cover?, Cover?)] = [
            (nil, .black), (.black, nil), (.logo(1), .black), (.black, .logo(2)), (.logo(1), .logo(2)),
            (.logo(2), .logo(1)), (.logo(3), .logo(4)), (.logo(1), .logo(8)), (.logo(6), .black),
        ]
        for (old, new) in cuts {
            let change = "\(String(describing: old)) to \(String(describing: new))"
            #expect(!ShowState.fadesCover(from: old, to: new, withGo: false), "\(change)")
        }
    }

    @Test func goClearingALogoCoverCuts() {
        #expect(!ShowState.fadesCover(from: .logo(1), to: nil, withGo: true))
    }
}

@Suite struct ParkTests {
    @Test func onlyAnArmedClipCanBeParked() {
        var state = ShowState.loaded()
        #expect(state.send(.parkArmed(by: 5)) == [])
        #expect(state.send(.parkArmedAt(5)) == [])
        #expect(state.armedAt == 0)
    }

    @Test func parkingBeforeReadyOnlyMovesTheTargetAndReadySeeksThere() {
        var state = ShowState.loaded()
        state.send(.arm(index: 1))
        #expect(state.send(.parkArmed(by: -5)) == [])
        #expect(state.armedAt == 0)
        #expect(state.send(.parkArmedAt(40)) == [])
        #expect(state.send(.parkArmed(by: 5)) == [])
        #expect(state.armedAt == 45)
        #expect(state.ready(.a, 1) == [.seekTo(.a, 45)])
        // GO would show frame 0 until the seek lands.
        #expect(!state.armedReady)
        #expect(state.send(.go) == [.notice(.armedNotReady)])
        #expect(state.ready(.a, 1) == [])
        #expect(state.armedReady)
        #expect(state.send(.go).prefix(2) == [.show(.clip(.a)), .play(.a)])
    }

    @Test func parkingWhileReadyWaitsForTheSeekToLand() {
        var state = ShowState.loaded()
        state.send(.arm(index: 1))
        #expect(state.ready(.a, 1) == [])
        #expect(state.armedReady)
        #expect(state.send(.parkArmedAt(40)) == [.seekTo(.a, 40)])
        #expect(!state.armedReady)
        #expect(state.send(.go) == [.notice(.armedNotReady)])
        state.ready(.a, 1)
        #expect(state.armedReady)
    }

    @Test func staleOrForeignReportsNeverMarkAParkSeekReady() {
        var state = ShowState.loaded()
        state.send(.arm(index: 1))
        state.ready(.a, 1)
        state.send(.parkArmedAt(40))
        // The other slot, another clip, or a clip armed earlier: none of them is this seek.
        state.send(.armedReady(.b, url(show[1]), duration: 100))
        state.send(.armedReady(.a, url(show[2]), duration: 100))
        #expect(!state.armedReady)
        // A cancelled seek never reports; only the latest park's report counts.
        state.send(.parkArmedAt(50))
        #expect(!state.armedReady)
        state.ready(.a, 1)
        #expect(state.armedReady)
        #expect(state.armedAt == 50)
        // Re-arming starts over: the next report is a load again, which seeks to the new park.
        state.send(.armNext)
        state.send(.armPrevious)
        state.send(.parkArmedAt(20))
        #expect(state.ready(.a, 1) == [.seekTo(.a, 20)])
        #expect(!state.armedReady)
    }

    @Test func readyClampsAParkPastTheEnd() {
        var state = ShowState.loaded()
        state.send(.arm(index: 1))
        state.send(.parkArmedAt(500))
        #expect(state.ready(.a, 1, duration: 100) == [.seekTo(.a, 99.5)])
        #expect(state.armedAt == 99.5)
    }

    @Test func parkingAfterReadySeeksClampedAndGoStartsThere() {
        var state = ShowState.loaded()
        state.send(.arm(index: 1))
        state.ready(.a, 1, duration: 100)
        #expect(state.send(.parkArmed(by: 130)) == [.seekTo(.a, 99.5)])
        #expect(state.send(.parkArmedAt(40)) == [.seekTo(.a, 40)])
        #expect(state.send(.parkArmed(by: -5)) == [.seekTo(.a, 35)])
        state.ready(.a, 1)
        #expect(state.send(.go) == [.show(.clip(.a)), .play(.a), .load(.b, url(show[2]), at: 0)])
    }

    @Test func clipShorterThanTheMarginParksAtZero() {
        var state = ShowState.loaded()
        state.send(.arm(index: 1))
        state.ready(.a, 1, duration: 0.3)
        #expect(state.send(.parkArmedAt(5)) == [])
        #expect(state.armedReady)
    }

    @Test func parkingWhereTheClipAlreadyIsKeepsItReady() {
        var state = ShowState.loaded()
        state.send(.arm(index: 1))
        state.ready(.a, 1)
        #expect(state.send(.parkArmed(by: -5)) == [])
        #expect(state.send(.parkArmedAt(0)) == [])
        #expect(state.armedReady)
        state.send(.parkArmedAt(40))
        state.ready(.a, 1)
        #expect(state.send(.parkArmedAt(40)) == [])
        #expect(state.armedReady)
        #expect(state.send(.go).prefix(2) == [.show(.clip(.a)), .play(.a)])
    }
}

@Suite struct ConfirmationTests {
    @Test func muteIsInstantButUnmuteNeedsASecondPressWithin3s() {
        var state = ShowState.loaded()
        #expect(state.send(.toggleMute) == [.notice(.confirmUnmute)])
        #expect(state.pending == .confirmUnmute)
        #expect(state.muted)
        #expect(state.send(.toggleMute, at: 2.9) == [.setMuted(false)])
        #expect(!state.muted)
        #expect(state.pending == nil)
        #expect(state.send(.toggleMute, at: 3) == [.setMuted(true)])
        #expect(state.muted)
    }

    @Test func unmuteConfirmationExpiresAfter3s() {
        var state = ShowState.loaded()
        state.send(.toggleMute)
        #expect(state.send(.toggleMute, at: 3.1) == [.notice(.confirmUnmute)])
        #expect(state.muted)
        #expect(state.send(.toggleMute, at: 4) == [.setMuted(false)])
    }

    @Test func bannerShowsOnlyWithinTheWindow() {
        var state = ShowState.loaded()
        #expect(state.activePending(at: t0) == nil)
        state.send(.requestQuit)
        #expect(state.activePending(at: t0 + 2.9) == .confirmQuit)
        #expect(state.activePending(at: t0 + 3) == nil)
        state.send(.requestQuit, at: 1)
        #expect(state.activePending(at: t0 + 1) == nil)
    }

    @Test func concertLocksSound() {
        var state = ShowState.loaded()
        state.send(.requestMode(.concert))
        state.send(.requestMode(.concert))
        #expect(state.send(.toggleMute) == [.notice(.soundLockedInConcert)])
        #expect(state.send(.toggleMute) == [.notice(.soundLockedInConcert)])
        #expect(state.muted)
    }

    @Test func recoveryRestoresConcertWithoutAConfirmationAndSoundStaysLocked() {
        var state = ShowState.loaded()
        state.restoreMode(.concert)
        #expect(state.mode == .concert)
        #expect(state.pending == nil)
        #expect(state.send(.toggleMute) == [.notice(.soundLockedInConcert)])
        #expect(state.muted)
    }

    @Test func modeSwitchNeedsTwoPressesAndLeavesTheOutputAlone() {
        var state = ShowState.clip1LiveOnA()
        state.send(.toggleCover(.black))
        let before = state
        #expect(state.send(.requestMode(.rehearsal)) == [])
        #expect(state == before)

        #expect(state.send(.requestMode(.concert)) == [.notice(.confirmMode(.concert))])
        #expect(state.mode == .rehearsal)
        #expect(state.send(.requestMode(.concert), at: 1) == [])
        #expect(state.mode == .concert)
        #expect(state.send(.requestMode(.rehearsal), at: 2) == [.notice(.confirmMode(.rehearsal))])
        #expect(state.send(.requestMode(.rehearsal), at: 5.5) == [.notice(.confirmMode(.rehearsal))])
        #expect(state.send(.requestMode(.rehearsal), at: 6) == [])
        #expect(state.mode == .rehearsal)
        #expect(state.muted)
        #expect(state.base == .clip(.a))
        #expect(state.cover == .black)
        #expect(state.livePlaying)
    }

    @Test func enteringConcertForcesMute() {
        var state = ShowState.loaded()
        state.send(.toggleMute)
        state.send(.toggleMute)
        state.send(.requestMode(.concert))
        #expect(state.send(.requestMode(.concert)) == [.setMuted(true)])
        #expect(state.muted)
    }

    @Test func quitNeedsASecondPressWithin3s() {
        var state = ShowState.loaded()
        #expect(state.send(.requestQuit) == [.notice(.confirmQuit)])
        #expect(state.send(.requestQuit, at: 3.5) == [.notice(.confirmQuit)])
        #expect(state.send(.requestQuit, at: 4) == [.quit])
    }

    @Test func concertQuitNeedsTwoPressesAndAClickWithin5s() {
        var state = ShowState.loaded()
        state.restoreMode(.concert)
        #expect(state.send(.confirmQuitByClick) == [])
        #expect(state.send(.requestQuit) == [.notice(.confirmQuit)])
        #expect(state.send(.requestQuit, at: 1) == [.notice(.confirmQuitClick)])
        #expect(state.activePending(at: t0 + 5.9) == .confirmQuitClick)
        #expect(state.send(.confirmQuitByClick, at: 5.9) == [.quit])

        state.send(.requestQuit, at: 10)
        state.send(.requestQuit, at: 11)
        #expect(state.send(.confirmQuitByClick, at: 16) == [])
        #expect(state.pending == nil)
    }

    @Test func aKeyBetweenTheQuitPressesAndTheClickCancelsIt() {
        var state = ShowState.loaded()
        state.restoreMode(.concert)
        state.send(.requestQuit)
        state.send(.requestQuit)
        state.send(.toggleCover(.black))
        #expect(state.send(.confirmQuitByClick) == [])
    }

    @Test func rehearsalQuitIgnoresTheClick() {
        var state = ShowState.loaded()
        state.send(.requestQuit)
        #expect(state.send(.confirmQuitByClick) == [])
        state.send(.requestQuit)
        #expect(state.send(.requestQuit) == [.quit])
    }

    @Test func anotherPressCancelsThePendingConfirmation() {
        var state = ShowState.clip1LiveOnA()
        state.send(.requestQuit)
        state.send(.toggleCover(.black))
        #expect(state.pending == nil)
        #expect(state.send(.requestQuit) == [.notice(.confirmQuit)])
        #expect(state.send(.toggleMute) == [.notice(.confirmUnmute)])
        #expect(state.pending == .confirmUnmute)
    }

    // M, a stray press on an empty slot, M: sound stays off, as with any other key in between.
    @Test func aRefusedPressCancelsThePendingConfirmationToo() {
        var state = ShowState.clip1LiveOnA()
        state.send(.toggleMute)
        state.cancelPending()
        #expect(state.pending == nil)
        #expect(state.send(.toggleMute) == [.notice(.confirmUnmute)])
        #expect(state.muted)
    }

    @Test func engineEventsDoNotCancelThePendingConfirmation() {
        var state = ShowState.clip1LiveOnA()
        state.send(.toggleMute)
        state.ready(.b, 2)
        state.send(.liveEnded(.a))
        #expect(state.send(.toggleMute) == [.setMuted(false)])
    }
}

@Suite struct StaleEventTests {
    @Test func eventsForTheWrongSlotAreIgnored() {
        var state = ShowState.clip1LiveOnA()
        #expect(state.ready(.a, 2) == [])
        #expect(!state.armedReady)
        #expect(state.send(.liveEnded(.b)) == [])
        #expect(state.livePlaying)
        #expect(state.send(.playPause) == [.pause(.a)])
    }

    @Test func lateReadyFromAReplacedArmIsIgnored() {
        var state = ShowState.loaded()
        #expect(state.send(.arm(index: 1)) == [.load(.a, url(show[1]), at: 0)])
        #expect(state.send(.arm(index: 2)) == [.load(.a, url(show[2]), at: 0)])
        #expect(state.ready(.a, 1) == [])
        #expect(!state.armedReady)
        #expect(state.send(.go) == [.notice(.armedNotReady)])
    }

    @Test func readyForASlotWhenNoClipIsArmedIsIgnored() {
        var state = ShowState.clip1LiveOnA()
        state.send(.arm(index: 3))
        let before = state
        #expect(state.ready(.b, 2) == [])
        #expect(state == before)
    }
}

@Suite struct ReplaceCuesTests {
    @Test func replacingKeepsTheOutputAndArmsTheFirstCue() {
        var state = ShowState.clip1LiveOnA()
        state.send(.toggleCover(.black))
        let other = [clipCue(3, movie: 0), Cue(kind: .black, movieIndex: nil)]
        #expect(state.replaceCues(other) == [.load(.b, url(other[0]), at: 0)])
        #expect(state.cues == other)
        #expect(state.liveIndex == nil)
        #expect(state.armedIndex == 0)
        #expect(state.base == .clip(.a))
        #expect(state.cover == .black)
        #expect(state.livePlaying)
        #expect(state.send(.seekLive(by: 5)) == [.seekBy(.a, 5)])

        #expect(state.replaceCues([]) == [])
        #expect(state.armedIndex == nil)
    }
}

@Suite struct EditLockTests {
    @Test func rehearsalEditsAndConcertLocksUntilAConfirmedUnlock() {
        var state = ShowState.loaded()
        #expect(state.canEdit)
        #expect(state.send(.unlockEditing) == [])
        #expect(state.pending == nil)
        state.send(.requestMode(.concert))
        state.send(.requestMode(.concert))
        #expect(!state.canEdit)

        #expect(state.send(.unlockEditing, at: 1) == [.notice(.confirmUnlock)])
        #expect(!state.canEdit)
        #expect(state.send(.unlockEditing, at: 2) == [])
        #expect(state.editUnlocked)
        #expect(state.canEdit)
        #expect(state.send(.unlockEditing, at: 3) == [])
        #expect(state.send(.lockEditing, at: 4) == [])
        #expect(!state.canEdit)
    }

    @Test func unlockConfirmationExpiresAfter3s() {
        var state = ShowState.loaded()
        state.restoreMode(.concert)
        state.send(.unlockEditing)
        #expect(state.send(.unlockEditing, at: 3.5) == [.notice(.confirmUnlock)])
        #expect(!state.canEdit)
        #expect(state.send(.unlockEditing, at: 4) == [])
        #expect(state.canEdit)
    }

    @Test func switchingModeLocksAgain() {
        var state = ShowState.clip1LiveOnA()
        state.restoreMode(.concert)
        state.send(.unlockEditing)
        state.send(.unlockEditing)
        state.send(.requestMode(.rehearsal))
        state.send(.requestMode(.rehearsal))
        #expect(!state.editUnlocked)
        #expect(state.canEdit)
        state.send(.requestMode(.concert))
        state.send(.requestMode(.concert))
        #expect(!state.canEdit)
        #expect(state.base == .clip(.a))
        #expect(state.livePlaying)
    }
}

@Suite struct ApplyEditTests {
    private static let shifted = Array(0..<show.count).map { Optional($0 + 1) }

    @Test func liveArmedParkCoverAndPlayStateSurviveAnInsert() {
        var state = ShowState.clip1LiveOnA()
        state.ready(.b, 2)
        state.send(.parkArmedAt(30))
        state.ready(.b, 2)
        state.send(.toggleCover(.black))
        let cues = [Cue(kind: .black, movieIndex: nil)] + show
        #expect(state.applyEdit(cues: cues, indexMap: Self.shifted) == [])
        #expect(state.cues == cues)
        #expect(state.liveIndex == 2)
        #expect(state.armedIndex == 3)
        #expect(state.armedReady)
        #expect(state.armedAt == 30)
        #expect(state.base == .clip(.a))
        #expect(state.cover == .black)
        #expect(state.livePlaying)
        #expect(state.send(.go).prefix(4) == [.show(.clip(.b)), .setCover(nil), .play(.b), .pause(.a)])
        #expect(state.liveIndex == 3)
    }

    @Test func deletedArmedCueArmsTheNextCueThatStays() {
        var state = ShowState.clip1LiveOnA()
        state.send(.arm(index: 4))
        let cues = Array(show[0..<3]) + show[5...]
        #expect(
            state.applyEdit(cues: cues, indexMap: [0, 1, 2, nil, nil, 3, 4, 5]) == [.load(.b, url(show[5]), at: 0)])
        #expect(state.armedIndex == 3)
        #expect(!state.armedReady)
        #expect(state.liveIndex == 1)
        #expect(state.base == .clip(.a))

        var black = ShowState.clip1LiveOnA()
        #expect(
            black.applyEdit(
                cues: show.enumerated().filter { $0.offset != 2 }.map(\.element), indexMap: [0, 1, nil, 2, 3, 4, 5, 6])
                == [])
        #expect(black.armedIndex == 2)
        #expect(black.armedReady)
    }

    @Test func deletingTheLastArmedCueLeavesNothingArmed() {
        var state = ShowState.clip1LiveOnA()
        state.send(.arm(index: 7))
        #expect(state.applyEdit(cues: Array(show.dropLast()), indexMap: [0, 1, 2, 3, 4, 5, 6, nil]) == [])
        #expect(state.armedIndex == nil)
        #expect(state.send(.go) == [.notice(.nothingArmed)])
    }

    @Test func armedClipWhoseFileChangedLoadsAgain() {
        var state = ShowState.clip1LiveOnA()
        state.ready(.b, 2)
        state.send(.parkArmedAt(30))
        var cues = show
        cues[2] = clipCue(9, movie: 0)
        #expect(state.applyEdit(cues: cues, indexMap: show.indices.map { $0 }) == [.load(.b, url(cues[2]), at: 0)])
        #expect(state.armedIndex == 2)
        #expect(!state.armedReady)
        #expect(state.armedAt == 0)
    }

    @Test func aShowBuiltFromNothingArmsItsFirstCue() {
        var state = ShowState()
        let cues = [clipCue(1, movie: 0)]
        #expect(state.applyEdit(cues: cues, indexMap: []) == [.load(.a, url(cues[0]), at: 0)])
        #expect(state.armedIndex == 0)

        var ended = ShowState.loaded()
        ended.send(.arm(index: 7))
        ended.send(.go)
        #expect(ended.applyEdit(cues: show, indexMap: show.indices.map { $0 }) == [])
        #expect(ended.armedIndex == nil)
    }

    @Test func aCueAddedAfterTheLastLiveOneIsArmedWithoutTouchingTheOutput() {
        var logo = ShowState.loaded()
        logo.send(.arm(index: 7))
        logo.send(.go)
        #expect(
            logo.applyEdit(cues: show + [Cue(kind: .black, movieIndex: nil)], indexMap: show.indices.map { $0 }) == [])
        #expect(logo.armedIndex == 8)
        #expect(logo.armedReady)
        #expect(logo.base == .logo(2))

        let cues = [clipCue(0, movie: 0)]
        var clip = ShowState.loaded(cues)
        clip.ready(.a, 0)
        clip.send(.go)
        clip.send(.toggleCover(.black))
        let grown = cues + [clipCue(1, movie: 0)]
        #expect(clip.applyEdit(cues: grown, indexMap: [0]) == [.load(.b, url(grown[1]), at: 0)])
        #expect(clip.armedIndex == 1)
        #expect(clip.liveIndex == 0)
        #expect(clip.base == .clip(.a))
        #expect(clip.cover == .black)
        #expect(clip.livePlaying)
    }
}
