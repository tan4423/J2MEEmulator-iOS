"""Run production library ownership and main-menu methods with Swift host doubles."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
LIBRARY = ROOT / "J2MEEmulator/UI/AppsListViewController.swift"
GAME = ROOT / "J2MEEmulator/UI/GameViewController.swift"
PRELUDE = r'''
import Foundation

struct UIImage { init(systemName: String) {} }
struct Attributes: OptionSet {
    let rawValue: Int
    static let disabled = Attributes(rawValue: 1)
    static let destructive = Attributes(rawValue: 2)
}
class UIMenuElement {}
class UIAction: UIMenuElement {
    let title: String
    let attributes: Attributes
    let handler: (UIAction) -> Void
    init(title: String, image: UIImage? = nil, attributes: Attributes = [],
         handler: @escaping (UIAction) -> Void) {
        self.title = title
        self.attributes = attributes
        self.handler = handler
    }
}
class UIMenu {
    let children: [UIMenuElement]
    init(title: String, children: [UIMenuElement]) { self.children = children }
}
class UIBarButtonItem {
    let title: String
    var menu: UIMenu?
    init(_ title: String) { self.title = title }
}
class NavigationItem {
    var title: String?
    var leftBarButtonItem: UIBarButtonItem?
    var rightBarButtonItems: [UIBarButtonItem]?
}
class GameViewController {
    var live = true
    var native = true
    var resumes = 0
    var token: UInt64 = 1
    var parked = true
    var parkedSessionToken: UInt64? { parked && live && token != 0 ? token : nil }
    func ownsLiveGameSession() -> Bool { live }
    func holdsNativeGameSession() -> Bool { native }
    func resumeParkedGame() { resumes += 1 }
    var stripUpdates = 0
    func gameTabStateDidChange() { stripUpdates += 1 }
}
class Collection {
    var reloads = 0
    func reloadData() { reloads += 1 }
}
// Stateful diagnostic doubles: verify the action targets the exact library
// that owns the menu, rather than relying on global visible-game state.
enum JarBoxBackgroundDiagnostics {
    static func showAudio(from controller: Library) { controller.audioMenuCalls += 1 }
    static func show(from controller: Library) { controller.logMenuCalls += 1 }
    static func showFlight(from controller: Library) { controller.flightMenuCalls += 1 }
    static func showFullFlight(from controller: Library) { controller.fullFlightMenuCalls += 1 }
    static func clearFlight(from controller: Library) { controller.clearFlightMenuCalls += 1 }
}
enum JarBoxStatusNotification {
    static func refreshIfBackground(library: Library) {}
}
class Library {
    var audioMenuCalls = 0
    var logMenuCalls = 0
    var flightMenuCalls = 0
    var fullFlightMenuCalls = 0
    var clearFlightMenuCalls = 0
    let navigationItem = NavigationItem()
    let springboardCollectionView = Collection()
    var activeCount = 0
    var canPresentGame = true
    var gameTabTransitionCover: AnyObject?
    var springboardVisible = true
    var gamePresentationInFlight = false
    private var pendingManagedGameRefresh = false
    var presentedViewController: AnyObject?
    var managedGames: [GameViewController] = []
    weak var parkedGameController: GameViewController?
    var importBarButton: UIBarButtonItem? = UIBarButtonItem("+")
    var jarBoxMenuButton: UIBarButtonItem? = UIBarButtonItem("Menu")
    func jvm_bridge_session_is_active() -> Int32 { activeCount == 0 ? 0 : 1 }
    func hideApplication() {}
    func showJarBoxOverview() {}
    func showJarBoxSettings() {}
    func showJarBoxLog() { logMenuCalls += 1 }
    func openStuckSessionRecovery() {}
'''
MAIN = r'''
    func refresh() { updateStuckSessionButton() }
    func flushPendingRefresh() { flushManagedGameRefreshIfVisible() }
    func setLegacy(_ game: GameViewController?) {
        parkedGameController = game
        refresh()
    }
    func menuAction(_ title: String) -> UIAction? {
        jarBoxMenuButton?.menu?.children.compactMap { $0 as? UIAction }
            .first { $0.title == title }
    }
    func expect(_ recovery: Bool) {
        precondition(navigationItem.title == "Thư viện")
        precondition(navigationItem.leftBarButtonItem == nil)
        precondition(navigationItem.rightBarButtonItems?.map { $0.title } == ["+", "Menu"])
        precondition(menuAction("Vào Tab cuối") == nil)
        precondition(menuAction("Cài đặt") != nil)
        precondition(menuAction("Trạng thái") != nil)
        precondition(menuAction("Thông tin chung") == nil)
        precondition((menuAction("Xử lý phiên kẹt") != nil) == recovery)
        precondition(menuAction("Ẩn ứng dụng") != nil)
        precondition(menuAction("Bảo vệ màn hình") == nil)
        for old in ["Âm nền Treo (thử nghiệm)", "Log Treo tắt màn hình", "Xuất log phiên hiện tại", "Xuất lịch sử log (.gz)", "Xóa lịch sử Flight Recorder"] {
            precondition(menuAction(old) == nil)
        }
        guard let log = menuAction("Log JarBox") else { preconditionFailure("Missing unified log") }
        let previousLog = logMenuCalls
        log.handler(log)
        precondition(logMenuCalls == previousLog + 1)
    }
}
let lib = Library()
for _ in 0..<1000 {
    let a = GameViewController(), b = GameViewController()
    a.token = 1; b.token = 2
    lib.managedGames = [a, b]
    lib.activeCount = 2
    lib.managedGameDidPark(a)
    lib.expect(false)
    lib.managedGameDidPark(b)
    lib.expect(false)
    b.live = false
    lib.managedGameDidEnd(b)
    precondition(lib.managedGames.contains { $0 === b })
    lib.expect(false)
    b.native = false
    lib.activeCount = 1
    lib.managedGameDidEnd(b)
    precondition(!lib.managedGames.contains { $0 === b })
    lib.expect(false)
    a.live = false
    lib.managedGameDidEnd(a)
    precondition(lib.managedGames.contains { $0 === a })
    lib.expect(true)
    a.native = false
    lib.activeCount = 0
    lib.managedGameDidEnd(a)
    precondition(lib.managedGames.isEmpty)
    lib.expect(false)
    let legacy = GameViewController()
    lib.activeCount = 1
    lib.setLegacy(legacy)
    lib.expect(false)
    legacy.live = false
    lib.refresh()
    lib.expect(true)
    lib.activeCount = 0
    lib.setLegacy(nil)
    lib.expect(false)
}
precondition(lib.logMenuCalls == 9000)
let other = Library()
other.refresh()
other.expect(false)
precondition(other.logMenuCalls == 1 && lib.logMenuCalls == 9000)
// Actual production refresh helpers must coalesce hidden mutations,
// retain the still-native owner and never refresh the outgoing strip.
let covered = Library()
let a = GameViewController(), b = GameViewController()
covered.managedGames = [a, b]
covered.activeCount = 2
covered.presentedViewController = a
covered.springboardVisible = false
covered.gameTabTransitionCover = NSObject()
let initial = covered.springboardCollectionView.reloads
b.live = false
covered.managedGameDidRequestStop(b)
covered.managedGameDidEnd(b)
precondition(covered.managedGames.contains { $0 === b })
b.native = false
covered.activeCount = 1
covered.managedGameDidEnd(b)
covered.managedGameDidEnd(b)
precondition(covered.managedGames.count == 1 && a.stripUpdates == 1)
precondition(covered.springboardCollectionView.reloads == initial)
covered.presentedViewController = nil
covered.springboardVisible = true
covered.flushPendingRefresh()
precondition(covered.springboardCollectionView.reloads == initial)
covered.gameTabTransitionCover = nil
covered.gamePresentationInFlight = true
covered.flushPendingRefresh()
precondition(covered.springboardCollectionView.reloads == initial)
covered.gamePresentationInFlight = false
covered.flushPendingRefresh()
covered.flushPendingRefresh()
precondition(covered.springboardCollectionView.reloads == initial + 1)
covered.presentedViewController = a
a.live = false
a.native = false
covered.activeCount = 0
covered.managedGameDidEnd(a)
precondition(covered.managedGames.isEmpty && a.stripUpdates == 1)
print("Library ownership and menu: 1000 cycles OK; deferred refresh and duplicate end OK")
'''

def harness(source):
    starts = (
        "    private var retainedGames:",
        "    private var liveGames:",
        "    private func requestManagedGameRefresh()",
        "    private func flushManagedGameRefreshIfVisible()",
        "    func managedGameDidPark(",
        "    func managedGameDidRequestStop(",
        "    func managedGameDidEnd(",
        "    private func updateStuckSessionButton()",
        "    private func makeLibraryMenu()",
    )
    methods = []
    for signature in starts:
        start = source.index(signature)
        end = source.index("\n    }", start) + len("\n    }")
        methods.append(source[start:end])
    return PRELUDE + "\n".join(methods) + MAIN


class LibrarySessionNavigationTest(unittest.TestCase):
    def test_parked_token_and_recovery_guards(self):
        game = GAME.read_text(encoding="utf-8")
        self.assertIn("guard libraryIsPresented, parkedTreoActive, ownsLiveGameSession()", game)
        library = LIBRARY.read_text(encoding="utf-8")
        self.assertIn("game.parkedSessionToken == token", library)
        self.assertIn("JarBoxGameStorage.lastTab(jarPath: app.path,", library)
        self.assertNotIn('UIAction(title: "Vào Tab cuối"', library)
        self.assertIn("guard liveGames.isEmpty, jvm_bridge_session_is_active() != 0", library)

    def test_retained_owner_and_menu_lifecycle(self):
        swift = shutil.which("swiftc")
        if not swift:
            self.skipTest("host Swift compiler unavailable")
        with tempfile.TemporaryDirectory() as td:
            source = Path(td) / "navigation.swift"
            exe = Path(td) / "navigation"
            source.write_text(harness(LIBRARY.read_text(encoding="utf-8")), encoding="utf-8")
            subprocess.run([swift, str(source), "-o", str(exe)], check=True, timeout=60)
            result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=10)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("Library ownership and menu: 1000 cycles OK", result.stdout)
            self.assertIn("deferred refresh and duplicate end OK", result.stdout)


if __name__ == "__main__":
    unittest.main()
