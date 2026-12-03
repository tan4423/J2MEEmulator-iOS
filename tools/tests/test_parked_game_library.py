"""Source-structure guards for JarBox's first-stage parked game UI.

The Codemagic Xcode build performs type checking; these tests ensure a future
refactor does not silently reintroduce unsafe double-JVM startup or turn the
Back button into a destructive stop. No simulator or game JAR is executed.
"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
GAME = ROOT / "J2MEEmulator/UI/GameViewController.swift"
LIBRARY = ROOT / "J2MEEmulator/UI/AppsListViewController.swift"
CELL = ROOT / "J2MEEmulator/UI/SpringboardCell.swift"
BRIDGE = ROOT / "J2MEEmulator/NativeBridge/jvm_bridge.h"


class ParkedGameLibraryTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.game = GAME.read_text(encoding="utf-8")
        cls.library = LIBRARY.read_text(encoding="utf-8")
        cls.cell = CELL.read_text(encoding="utf-8")
        cls.bridge = BRIDGE.read_text(encoding="utf-8")

    def test_back_is_non_destructive_and_menu_stop_is_explicit(self):
        back = re.search(
            r'@objc private func backTapped\(\)\s*\{(.*?)\n    \}',
            self.game, re.DOTALL,
        )
        self.assertIsNotNone(back)
        self.assertIn('openLibraryKeepingGame()', back.group(1))
        self.assertNotIn('requestGameStop', back.group(1))
        self.assertIn('requestGameStop(reason: "close_tab")', self.game)
        self.assertIn('requestGameStop(reason: "library_stop")', self.game)

    def test_native_token_still_guards_single_vm(self):
        self.assertIn('jvm_bridge_try_begin_session_for_jar($0, &acquiredToken)', self.game)
        self.assertIn('gameSessionToken = acquiredToken', self.game)
        self.assertIn('cloneID: instanceCloneID, token: launchingToken', self.game)
        self.assertIn('jvm_bridge_init_for_token(token, resRoot, saveRoot', self.game)
        self.assertIn('jvm_bridge_run_midlet_for_token(token, jarPath)', self.game)
        self.assertIn('jvm_bridge_destroy_for_token(token)', self.game)
        self.assertIn('jvm_bridge_finish_session_for_token(token)', self.game)
        self.assertIn('jvm_bridge_session_token() == gameSessionToken', self.game)
        self.assertIn('jvm_bridge_session_is_active()', self.game)
        self.assertIn('jvm_bridge_request_stop_for_token(token)', self.game)
        self.assertNotIn('extern int g_render_3d_scale;', self.bridge)
        self.assertIn('int render_3d_scale, int fps_limit', self.bridge)
        self.assertIn('jvm_bridge_try_begin_session(void)', self.bridge)
        self.assertIn('int jvm_bridge_try_begin_session_with_token(uint64_t *out_token)', self.bridge)
        # The header verifies the public ABI; worker implementation is C.
        implementation = (ROOT / "J2MEEmulator/NativeBridge/jvm_bridge.c").read_text(encoding="utf-8")
        self.assertIn('static JarBoxVMContext *bridge_claim_worker(uint64_t token)', implementation)
        self.assertIn('if (!slot) return -10;', implementation)
        self.assertIn('bridge_release_worker(slot);', implementation)

    def test_automatic_treo_on_library_transition(self):
        self.assertIn('unbindGameFrameView(token: gameSessionToken)', self.game)
        self.assertIn('emulatorView.clearPendingGameFrame()', self.game)
        self.assertIn('startParkedTreo()', self.game)
        renderer = (ROOT / "J2MEEmulator/NativeBridge/j2me_render.m").read_text(encoding="utf-8")
        self.assertNotIn('JarBoxGameStorage.treoCompatibleOnly(for: jarPath)', self.game)
        self.assertIn('treo_park_begin_for_token(gameSessionToken, 0)', self.game)
        self.assertIn('treo_park_end_for_token(gameSessionToken)', self.game)
        self.assertIn('treo_mode_for_token(gameSessionToken)', self.game)
        # Auto park only sets the token-specific intent and presentation gate.
        transition = renderer.split("static void treo_park_transition_visitor(", 1)[1].split("\n}", 1)[0]
        self.assertIn("__atomic_store_n(&state->angel_sleep_requested,requested,__ATOMIC_RELEASE);",transition)
        self.assertIn("jarbox_ninja_core_arm(&state->ninja_core,0);",transition)
        self.assertIn("jarbox_treo_smart_set(state,0);",transition)
        self.assertIn("treo_apply_mode_locked(vm,entering?1:0,treo_afk_now_ns());",transition)
        self.assertIn("treo_display_wait_set_for_vm(vm,requested && __atomic_load_n(&state->angel_sleep_gc",transition)
        self.assertIn('stopParkedTreo()', self.game)
        self.assertIn('bindGameFrameView(self.emulatorView, token:', self.game)
        self.assertIn('libraryIsPresented', self.game)
        self.assertIn('overlay.dismiss(animated: false)', self.game)
        self.assertIn('JarBoxLibraryNavigationController(rootViewController: library)', self.game)
        # Source semantics, not byte-for-byte adjacency: the parked Alert
        # branch intentionally documents why owner verification is deferred.
        # Whitespace and explanatory comments must not break this guard.
        self.assertRegex(
            self.game,
            r'if libraryIsPresented\s*\{(?:\s*//[^\n]*\n)*\s*deferredGameAlert\s*=\s*true'
        )
        self.assertIn('if self.deferredGameAlert', self.game)
        self.assertIn('self.showAlert()', self.game)

    def test_treo_is_automatic_not_manual_menu_choice(self):
        self.assertNotIn('UIAction(title: "Treo tiết kiệm', self.game)
        self.assertNotIn('UIAction(title: "Treo tương thích', self.game)
        self.assertNotIn('UIAction(title: "Về thư viện · tự động Treo"', self.game)
        self.assertIn('(backButton, "arrow.down.right.and.arrow.up.left", "Ẩn, giữ game chạy")', self.game)
        self.assertIn('requestGameStop(reason: "close_tab")', self.game)
        self.assertIn('requestGameStop(reason: "library_stop")', self.game)
        stop = re.search(r'func stopParkedGame\(\)\s*\{(.*?)\n    \}',
                         self.game, re.DOTALL)
        self.assertIsNotNone(stop)
        self.assertLess(stop.group(1).index('stopParkedTreo()'),
                        stop.group(1).index('requestGameStop(reason: "library_stop")'))
        self.assertIn('self.stopParkedTreo()', self.game)

    def test_library_shows_running_state_and_blocks_second_game(self):
        self.assertIn('weak var parkedGameController: GameViewController?', self.library)
        # Managed and legacy parked controllers share the retained list.
        retained = self.library.split('private var retainedGames:', 1)[1].split(
            'private func gameForTab(', 1)[0]
        self.assertIn('return managedGames + [parked]', retained)
        live = self.library.split('private var liveGames:', 1)[1].split(
            '\n    }', 1)[0]
        self.assertIn('retainedGames.filter { $0.ownsLiveGameSession() }', live)
        self.assertIn('showAnotherGameBlocked(app)', self.library)
        self.assertIn('JarBoxGameStorage.lastTab(jarPath: app.path,', self.library)
        self.assertIn('JarBoxGameStorage.rememberLastTab(jarPath: game.jarPath, cloneID: game.cloneID)', self.library)
        self.assertIn('private var managedGames: [GameViewController] = []', self.library)
        self.assertIn('managedGames.append(gameVC)', self.library)
        self.assertIn('gameVC.sessionLibrary = self', self.library)
        self.assertIn('gameForTab(app.path, cloneID: cloneID)', self.library)
        self.assertIn('if count >= jvm_bridge_supported_concurrent_sessions()', self.library)
        self.assertIn('managedGames.removeAll { $0 === game }', self.library)
        self.assertIn('guard !game.holdsNativeGameSession() else', self.library)
        self.assertIn('restoreManagedGameFocus()', self.game)
        self.assertIn('library?.managedGameDidPark(self)', self.game)
        self.assertIn('title: "Đang đóng phiên cũ"', self.library)
        self.assertIn('resumeParkedGame()', self.library)
        self.assertIn('stopParkedGame()', self.library)
        self.assertIn('running: hasRunningGame(for: app.path)', self.library)
        self.assertIn('if running { details.append("Đang chạy ẩn trong JarBox") }', self.cell)
        self.assertIn('accessibilityValue = details.isEmpty ? nil', self.cell)
        self.assertIn('navigationItem.rightBarButtonItems = [importBarButton, jarBoxMenuButton].compactMap', self.library)
        self.assertNotIn('stopRunningGameFromLibrary', self.library)
        self.assertNotIn('UIAction(title: "Vào Tab cuối"', self.library)
        self.assertIn('UIAction(title: "Cài đặt"', self.library)
        self.assertIn('return UIMenu(title: "Dừng"', self.library)
        self.assertIn('return action("Dừng", snapshots)', self.library)
        self.assertIn('game.parkedSessionToken == token', self.library)
        self.assertNotIn('UIAction(title: "Thoát game"', self.game)
        self.assertIn('(closeTabButton, "stop.fill", "Dừng tab")', self.game)
        self.assertIn('if hasNativeGame(for: destURL.path)', self.library)
        self.assertIn('UIAction(title: "Xử lý phiên kẹt"', self.library)
        self.assertIn('attributes: .destructive', self.library)
        self.assertIn('confirmTabMutation(app: app, tabs: tabs', self.library)
        self.assertIn('UIAction(title: "Thông tin trò chơi"', self.library)
        self.assertIn('showGameInformation(app)', self.library)
        self.assertIn('game.parkedSessionInformation()', self.library)
        self.assertIn('func parkedSessionInformation()', self.game)


    def test_library_tab_badge_is_static_and_reuse_safe(self):
        cell = self.cell
        library = self.library
        self.assertIn('cell.configure(name: app.name, icon: app.icon,', library)
        self.assertIn('tabCount: app.cloneCount + 1', library)
        self.assertNotIn('let groupTitle = app.cloneCount', library)
        self.assertIn('nameLabel.text = name', cell)
        self.assertIn('tabBadgeLabel.text = tabCount >= 2 ? "x" + String(tabCount) : nil', cell)
        self.assertIn('tabBadge.isHidden = tabCount < 2', cell)
        self.assertIn('tabBadge.topAnchor.constraint(equalTo: iconView.topAnchor, constant: -2)', cell)
        self.assertIn('tabBadge.leadingAnchor.constraint(equalTo: iconView.leadingAnchor, constant: -3)', cell)
        self.assertIn('tabBadge.isUserInteractionEnabled = false', cell)
        reuse = cell.split('override func prepareForReuse()', 1)[1].split('override var isHighlighted', 1)[0]
        self.assertIn('tabBadge.isHidden = true', reuse)
        self.assertIn('tabBadgeLabel.text = nil', reuse)
        self.assertIn('liveDot.isHidden = !running', cell)
        self.assertIn('liveDot.isHidden = true', reuse)
        self.assertIn('liveDot.topAnchor.constraint(equalTo: iconView.topAnchor', cell)
        self.assertIn('liveDot.trailingAnchor.constraint(equalTo: iconView.trailingAnchor', cell)
        self.assertIn('liveDot.isUserInteractionEnabled = false', cell)
        self.assertIn('retainedGames.contains { $0.ownsLiveGameSession(for: path) }', library)
        self.assertIn('retainedGames.contains { $0.holdsNativeGameSession(for: path) }', library)
        self.assertIn('sessionLibrary?.managedGameDidRequestStop(self)', self.game)
        stop = library.split('func managedGameDidRequestStop(', 1)[1].split('\n    }', 1)[0]
        self.assertIn('requestManagedGameRefresh()', stop)
        self.assertNotIn('springboardCollectionView.reloadData()', stop)
        request = library.split('private func requestManagedGameRefresh()', 1)[1].split('\n    }', 1)[0]
        self.assertIn('pendingManagedGameRefresh = true', request)
        self.assertIn('flushManagedGameRefreshIfVisible()', request)
        flush = library.split('private func flushManagedGameRefreshIfVisible()', 1)[1].split('\n    }', 1)[0]
        for guard in ('pendingManagedGameRefresh', 'springboardVisible', 'gameTabTransitionCover == nil', '!gamePresentationInFlight', 'presentedViewController == nil'):
            self.assertIn(guard, flush)
        self.assertLess(flush.index('pendingManagedGameRefresh = false'), flush.index('springboardCollectionView.reloadData()'))
        self.assertNotIn('Timer(', cell)

    def test_hide_application_replaces_protection(self):
        self.assertIn('UIMenu(title: "JarBox"', self.library)
        self.assertIn('UIAction(title: "Ẩn ứng dụng"', self.library)
        self.assertIn('UIAction(title: "Trạng thái"', self.library)
        self.assertNotIn('UIAction(title: "Bảo vệ màn hình"', self.library)
        self.assertNotIn('jarBoxSleepCover', self.library)
        self.assertNotIn('screen.brightness = 0', self.library)
        self.assertNotIn('treo_render_set_afk_mode(8)', self.library)
        self.assertNotIn('jvm_bridge_try_begin_session()', self.library)

    def test_status_sampling_is_bounded_and_not_in_library(self):
        status, library = self.library.split("class AppsListViewController: UIViewController,", 1)
        self.assertIn("Timer(timeInterval: 1, repeats: true)", status)
        self.assertIn("samplingDuration: TimeInterval = 15", status)
        self.assertIn("ProcessInfo.processInfo.systemUptime >= deadline", status)
        self.assertIn("timer?.invalidate()", status)
        self.assertIn("UIDevice.current.isBatteryMonitoringEnabled = previous", status)
        self.assertNotIn("jarBoxSleepTimer", library)

    def test_does_not_claim_ios_background_execution(self):
        self.assertIn('does not grant iOS background execution', self.game)


if __name__ == "__main__":
    unittest.main()
