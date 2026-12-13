"""Run the actual tab routing helpers with host Swift; UIKit is not executed."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

UI = Path(__file__).resolve().parents[2] / "J2MEEmulator/UI"
LIB = UI / "AppsListViewController.swift"
GAME = UI / "GameViewController.swift"

MAIN = r'''
}
var checks = 0
let all: [UUID?] = [nil] + (0..<29).map { _ in Optional(UUID()) }
let stale = UUID()
for size in 1...30 {
    let tabs = Array(all.prefix(size))
    // All subsets of size <= 2, plus a fully running group.
    var sets: [Set<UUID?>] = [[]]
    for a in tabs.indices {
        sets.append([tabs[a]])
        for b in tabs.indices where b > a { sets.append([tabs[a],tabs[b]]) }
    }
    if size > 2 { sets.append(Set(tabs)) }
    for live in sets {
        for i in tabs.indices {
            let expected = Array(tabs.indices.dropFirst(i+1)).first { live.contains(tabs[$0]) } ??
                Array(tabs.indices.prefix(i)).first { live.contains(tabs[$0]) }
            precondition(JarBoxGameStorage.nextRunningTabIndex(ordered: tabs, closing: tabs[i], running: live) == expected)
            checks += 1
            let entry = live.contains(tabs[i]) ? i : (tabs.firstIndex { live.contains($0) } ?? 0)
            precondition(JarBoxGameStorage.entryTabIndex(ordered: tabs, remembered: tabs[i], running: live) == entry)
            checks += 1
        }
        precondition(JarBoxGameStorage.entryTabIndex(ordered: tabs, remembered: stale, running: live) ==
            (tabs.firstIndex { live.contains($0) } ?? 0))
        checks += 1
        precondition(JarBoxGameStorage.nextRunningTabIndex(ordered: tabs, closing: stale, running: live) == nil)
        checks += 1
    }
}
precondition(JarBoxGameStorage.entryTabIndex(ordered: [], remembered: nil, running: []) == nil)
print("\(checks) route assertions passed")
var deletionChecks = 0
for size in 1...30 {
    let tabs = Array(all.prefix(size))
    var sets: [Set<UUID?>] = [[]]
    for a in tabs.indices {
        sets.append([tabs[a]])
        for b in tabs.indices where b > a { sets.append([tabs[a], tabs[b]]) }
    }
    if size > 2 { sets.append(Set(tabs)) }
    for running in sets {
        for origin in tabs.indices {
            let candidates = tabs.indices.filter { $0 != origin }
            let expected = candidates.filter { $0 < origin && running.contains(tabs[$0]) }.max() ??
                candidates.filter { $0 > origin && running.contains(tabs[$0]) }.min()
            precondition(JarBoxGameStorage.deletionNeighborIndex(ordered: tabs, deleting: tabs[origin], running: running) == expected)
            deletionChecks += 1
        }
        precondition(JarBoxGameStorage.deletionNeighborIndex(ordered: tabs, deleting: stale, running: running) == nil)
        deletionChecks += 1
    }
}
precondition(JarBoxGameStorage.deletionNeighborIndex(ordered: [], deleting: nil, running: []) == nil)
print("Deletion-neighbor selection: \(deletionChecks + 1) cases passed")
'''

def method(source, signature):
    start = source.index(signature)
    end = source.index("\n    }", start) + len("\n    }")
    return source[start:end]


class TabExitNavigationTest(unittest.TestCase):
    def test_circular_and_entry_selection(self):
        swift = shutil.which("swiftc")
        if not swift:
            self.skipTest("host Swift compiler unavailable")
        source = LIB.read_text(encoding="utf-8")
        code = "import Foundation\nenum JarBoxGameStorage {\n" + "\n".join(
            method(source, "    nonisolated static func " + name + "(")
            for name in ("nextRunningTabIndex", "entryTabIndex", "deletionNeighborIndex")) + MAIN
        with tempfile.TemporaryDirectory() as td:
            src = Path(td) / "route.swift"
            exe = Path(td) / "route"
            src.write_text(code, encoding="utf-8")
            subprocess.run([swift, "-swift-version", "5", "-O", str(src), "-o", str(exe)], check=True, timeout=60)
            result = subprocess.run([str(exe)], check=True, capture_output=True, text=True, timeout=20)
            self.assertIn("237570 route assertions passed", result.stdout)
            self.assertIn("Deletion-neighbor selection: 118786 cases passed", result.stdout)

    def test_tab_actions_and_transition_cover(self):
        game = GAME.read_text(encoding="utf-8")
        lib = LIB.read_text(encoding="utf-8")
        strip = method(game, "    private func refreshGameTabStrip()")
        self.assertIn("button.setTitle(position, for: .normal)", strip)
        self.assertIn("let position = String(index + 1)", strip)
        self.assertIn("self?.switchGameTab(to: tab.id)", strip)
        self.assertIn("tabStripDots[index].isHidden = !tab.running", strip)
        self.assertIn("dot.backgroundColor = .systemGreen", strip)
        self.assertIn("dot.centerYAnchor.constraint(equalTo: button.topAnchor)", strip)
        self.assertIn("tabs.count > 1 && ready", strip)
        layout = method(game, "    private func setupGameTabStrip()")
        self.assertIn("gameTabScroll.trailingAnchor.constraint(equalTo: tabActions.leadingAnchor, constant: -8)", layout)
        self.assertLess(layout.index('(tabRemoveButton, "minus",'), layout.index('(tabAddButton, "plus",'))
        self.assertIn("tabActions.spacing = 8", layout)
        self.assertIn("gameTabStack.spacing = 8", layout)
        self.assertIn("gameTabScroll.topAnchor.constraint(equalTo: backButton.bottomAnchor, constant: 3)", layout)
        self.assertIn("gameTabScroll.leadingAnchor.constraint(equalTo: view.safeAreaLayoutGuide.leadingAnchor, constant: 12)", layout)
        self.assertIn("gameTabStack.heightAnchor.constraint(equalTo: gameTabScroll.frameLayoutGuide.heightAnchor, constant: -10)", layout)
        self.assertIn("button.widthAnchor.constraint(equalToConstant: 44)", strip)
        self.assertIn("gameTabHeight?.constant = 50", strip)
        self.assertIn('(backButton, "arrow.down.right.and.arrow.up.left", "Ẩn, giữ game chạy")', game)
        self.assertIn('(closeTabButton, "stop.fill", "Dừng tab")', game)
        self.assertIn("button.tintColor = button === closeTabButton ? .systemRed : .white", game)
        self.assertIn("closeTabButton.leadingAnchor.constraint(equalTo: backButton.trailingAnchor, constant: 8)", game)
        self.assertIn("emulatorView.topAnchor.constraint(equalTo: gameTabScroll.bottomAnchor, constant: 3)", game)
        add = method(lib, "    func createTabAtEnd(")
        self.assertIn("createDefaultClones(", add)
        self.assertNotIn("requireNewTabSlot", add)
        self.assertNotIn("createCloneAfter(", add)
        handler = method(game, "    @objc private func addTabAtEndTapped(")
        self.assertNotIn("switchGameTab", handler)
        self.assertIn("createTabAtEnd(self)", handler)
        self.assertIn("tabs.last", method(game, "    private func confirmDeleteTab("))
        self.assertIn("button.showsMenuAsPrimaryAction = false", strip)
        self.assertIn("badge.topAnchor.constraint(equalTo: button.topAnchor, constant: -4)", strip)
        self.assertIn("badge.trailingAnchor.constraint(equalTo: button.trailingAnchor, constant: 1)", strip)
        self.assertIn("gameTabScroll.clipsToBounds = true", layout)
        self.assertIn("gameTabStack.trailingAnchor.constraint(equalTo: gameTabScroll.contentLayoutGuide.trailingAnchor, constant: -1)", layout)
        self.assertIn("role: JarBoxGameStorage.tabRole", strip)
        switch = method(game, "    private func switchGameTab(")
        self.assertLess(switch.index("try library.validateGameTabSwitch"), switch.index("openLibraryKeepingGame()"))
        delete = method(lib, "    private func completeForegroundTabDeletion(")
        self.assertLess(delete.index("jvm_bridge_session_is_active_for_token(deletion.token) == 0"), delete.index("removeClones("))
        self.assertLess(delete.index("mutationOwners("), delete.index("removeClones("))
        self.assertLess(delete.index("removeClones("), delete.index("launchGameTab("))
        park = method(game, "    @objc private func openLibraryKeepingGame()")
        self.assertLess(park.index("library.beginGameTabTransition(from: viewIfLoaded)"), park.index("dismiss(animated: false)"))
        self.assertIn("defer { library?.finishGameTabTransitionIfIdle() }", park)
        cover = method(lib, "    func beginGameTabTransition(from source: UIView?)")
        self.assertIn("cover.backgroundColor = .black", cover)
        self.assertIn("source.snapshotView(afterScreenUpdates: false)", cover)
        self.assertIn("snapshot.isUserInteractionEnabled = false", cover)
        finish = method(lib, "    func finishGameTabTransitionIfIdle()")
        self.assertIn("cover?.removeFromSuperview()", finish)
        self.assertLess(finish.index("guard !gamePresentationInFlight"), finish.index("gameTabTransitionCover = nil"))
        self.assertLess(finish.index("gameTabTransitionCover = nil"), finish.index("cover?.removeFromSuperview()"))
        self.assertLess(finish.index("cover?.removeFromSuperview()"), finish.index("updateGameHandoffStatusBar()"))
        self.assertLess(cover.index("gameTabTransitionCover = cover"), cover.index("updateGameHandoffStatusBar()"))
        self.assertNotIn("scanApps()", add)
        self.assertIn("updateRegisteredCloneCount", add)
        self.assertIn("updateRegisteredCloneCount", delete)
        present = method(lib, "    private func presentGame(")
        self.assertLess(present.index("self?.gamePresentationInFlight = false"), present.index("self?.finishGameTabTransitionIfIdle()"))
        overview = method(lib, "    private func showJarBoxOverview()")
        self.assertIn("jarBoxRAMText()", overview)
        ram = method(lib, "    private func jarBoxRAMText()")
        self.assertIn("vm.phys_footprint", ram)
        self.assertIn("ProcessInfo.processInfo.physicalMemory", ram)
        self.assertIn("RAM: %.1f%% (%.0f MB)", ram)

    def test_visible_exit_routes_only_after_retirement_and_dismissal(self):
        game = GAME.read_text(encoding="utf-8")
        lib = LIB.read_text(encoding="utf-8")
        close = method(game, "    private func dismissEndedGame()")
        self.assertIn("guard !holdsNativeGameSession(), !endedTabDismissalInFlight", close)
        self.assertLess(close.index("self.dismiss(animated: false)"), close.index("library?.openNextRunningTabAfterExit("))
        worker = game.split("if self.sessionLibrary != nil && self.libraryIsPresented {", 1)[1]
        hidden = worker.split("                self.ownsJVMSession = false\n                self.gameSessionToken = 0\n", 1)[0]
        self.assertNotIn("dismissEndedGame()", hidden)
        self.assertNotIn("openNextRunningTabAfterExit(", hidden)
        self.assertIn("self.sessionLibrary?.managedGameDidEnd(self)", hidden)
        route = method(lib, "    func openNextRunningTabAfterExit(")
        self.assertIn("guard canPresentGame, jvm_bridge_visible_session_token() == 0", route)
        self.assertIn("JarBoxGameStorage.nextRunningTabIndex(", route)
        self.assertIn("game.parkedSessionToken != nil", route)
        self.assertIn("game.resumeParkedGame()", route)
        self.assertNotIn("launchGameTab(", route)
        self.assertIn("if running.isEmpty { JarBoxGameStorage.rememberLastTab", route)


if __name__ == "__main__":
    unittest.main()
