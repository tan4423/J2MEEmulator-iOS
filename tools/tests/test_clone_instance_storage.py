"""Compile JarBoxGameStorage's *actual Swift code* and test clone storage.

The test extracts only the Foundation/CryptoKit storage enum (not UIKit).
On macOS Codemagic, swiftc exercises the same functions used by JarBox.
On hosts without CryptoKit it skips rather than pretending to test Swift.
"""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SWIFT = ROOT / "J2MEEmulator/UI/AppsListViewController.swift"
GAME = ROOT / "J2MEEmulator/UI/GameViewController.swift"

HARNESS = r'''
import Foundation
import CryptoKit

var nativeSessionCount: Int32 = 0
func jvm_bridge_active_session_count() -> Int32 { nativeSessionCount }
var knownNativeTokens: Set<UInt64> = []
func jvm_bridge_session_is_active_for_token(_ token: UInt64) -> Int32 {
    knownNativeTokens.contains(token) ? 1 : 0
}

'''

MAIN = r'''
@main
struct CloneHarness {
    static func require(_ condition: Bool, _ message: String) {
        if !condition { fatalError(message) }
    }

    static func main() throws {
        let fm = FileManager.default
        let docs = fm.temporaryDirectory.appendingPathComponent(
            "jarbox-clone-test-" + UUID().uuidString).path
        defer { try? fm.removeItem(atPath: docs) }
        let gameDir = (docs as NSString).appendingPathComponent("games")
        try fm.createDirectory(atPath: gameDir, withIntermediateDirectories: true)
        let jar = (gameDir as NSString).appendingPathComponent("Avatar.jar")
        try Data([0x50, 0x4b]).write(to: URL(fileURLWithPath: jar))
        let base = try JarBoxGameStorage.prepareRoot(jarPath: jar, documents: docs)
        let rms = (base as NSString).appendingPathComponent("rms")
        try fm.createDirectory(atPath: rms, withIntermediateDirectories: true)
        let original = (rms as NSString).appendingPathComponent("account.rsr")
        try Data("ORIGINAL_ACCOUNT_SAVE".utf8).write(to: URL(fileURLWithPath: original))
        let oldRMSLog = URL(fileURLWithPath: base).appendingPathComponent("rms-events.log")
        let settingsLog = URL(fileURLWithPath: base).appendingPathComponent("settings-events.log")
        try Data("OLD_RMS_LOG".utf8).write(to: oldRMSLog)
        try Data("OLD_SETTINGS_LOG".utf8).write(to: settingsLog)
        JarBoxGameStorage.appendSettingEvent(jarPath: jar, documents: docs, event: "SESSION_START")
        require(!fm.fileExists(atPath: oldRMSLog.path), "old RMS log not cleared")
        require(!(try String(contentsOf: settingsLog, encoding: .utf8)).contains("OLD_SETTINGS_LOG"), "old settings log retained")
        try Data("THIS_RUN_RMS_LOG".utf8).write(to: oldRMSLog)
        JarBoxGameStorage.appendSettingEvent(jarPath: jar, documents: docs, event: "SESSION_END")
        require(fm.fileExists(atPath: oldRMSLog.path), "same-run RMS log lost")
        let metadata = try String(contentsOf: settingsLog, encoding: .utf8)
        require(metadata.contains("SESSION_START") && metadata.contains("SESSION_END"), "same-run metadata lost")
        require(fm.fileExists(atPath: original), "actual save removed")
        let defaults = UserDefaults.standard
        let baseKey = JarBoxGameStorage.settingsId(jarPath: jar)
        defaults.set(60, forKey: "fpsLimit_" + baseKey)
        defaults.set(999, forKey: "resW_" + baseKey)

        let a = try JarBoxGameStorage.createDefaultClone(
            jarPath: jar, documents: docs, label: "Tab 1")
        let b = try JarBoxGameStorage.createDefaultClone(
            jarPath: jar, documents: docs, label: "Tab 2")
        require(a.id != b.id, "UUID reuse")
        let lastTabOther = (gameDir as NSString).appendingPathComponent("NSO.jar")
        defer {
            JarBoxGameStorage.rememberLastTab(jarPath: jar, cloneID: nil)
            JarBoxGameStorage.rememberLastTab(jarPath: lastTabOther, cloneID: nil)
        }
        JarBoxGameStorage.rememberLastTab(jarPath: jar, cloneID: a.id)
        JarBoxGameStorage.rememberLastTab(jarPath: lastTabOther, cloneID: b.id)
        require(JarBoxGameStorage.lastTab(jarPath: jar, registered: [a.id, b.id]) == a.id,
                "last tab leaked across games")
        require(JarBoxGameStorage.lastTab(jarPath: lastTabOther, registered: [a.id, b.id]) == b.id,
                "other game did not retain its own tab")
        require(JarBoxGameStorage.lastTab(jarPath: jar, registered: [b.id]) == nil,
                "deleted tab did not fall back to original")
        JarBoxGameStorage.rememberLastTab(jarPath: jar, cloneID: nil)
        require(JarBoxGameStorage.lastTab(jarPath: jar, registered: [a.id, b.id]) == nil,
                "original selection did not clear remembered clone")
        let rootA = try JarBoxGameStorage.prepareRoot(
            jarPath: jar, documents: docs, cloneID: a.id)
        let rootB = try JarBoxGameStorage.prepareRoot(
            jarPath: jar, documents: docs, cloneID: b.id)
        require(base != rootA && base != rootB && rootA != rootB,
                "data roots collided")
        require((try fm.contentsOfDirectory(atPath: rootA)).isEmpty,
                "Tab 1 copied original save or log")
        require((try fm.contentsOfDirectory(atPath: rootB)).isEmpty,
                "Tab 2 copied original save or log")
        let keyA = JarBoxGameStorage.settingsId(jarPath: jar, cloneID: a.id)
        let keyB = JarBoxGameStorage.settingsId(jarPath: jar, cloneID: b.id)
        require(keyA != keyB && keyA != baseKey, "settings key collision")
        require(defaults.object(forKey: "fpsLimit_" + keyA) == nil,
                "Tab 1 copied obsolete per-tab FPS key")
        require(defaults.object(forKey: "resW_" + keyB) == nil,
                "Tab 2 copied obsolete per-tab resolution key")
        // Old per-tab keys are ignored; the original group setting wins.
        defaults.set(132, forKey: "resW_" + keyB)
        JarBoxGameStorage.setSharedResolution(w: 320, h: 480, jarPath: jar)
        let shared = JarBoxGameStorage.sharedResolution(jarPath: jar)
        require(shared.w == 320 && shared.h == 480, "shared resolution not applied")
        require(JarBoxGameStorage.sharedResolution(jarPath: lastTabOther).w == 240,
                "shared resolution leaked across games")
        defaults.set(20, forKey: "fpsLimit_" + keyA)
        defaults.set(15, forKey: "fpsLimit_" + keyB)
        defaults.set(false, forKey: "ss3d_" + keyB)
        JarBoxGameStorage.setSharedFPS(30, jarPath: jar)
        JarBoxGameStorage.setShared3D(true, jarPath: jar)
        require(JarBoxGameStorage.sharedFPS(jarPath: jar) == 30, "old clone FPS override leaked")
        require(JarBoxGameStorage.shared3D(jarPath: jar), "old clone 3D override leaked")
        require(JarBoxGameStorage.sharedFPS(jarPath: lastTabOther) == 0,
                "shared FPS leaked across games")
        require(!JarBoxGameStorage.shared3D(jarPath: lastTabOther), "shared 3D leaked across games")
        let recordA = (rootA as NSString).appendingPathComponent("account.rsr")
        let recordB = (rootB as NSString).appendingPathComponent("account.rsr")
        try Data("ACCOUNT_A".utf8).write(to: URL(fileURLWithPath: recordA))
        try Data("ACCOUNT_B".utf8).write(to: URL(fileURLWithPath: recordB))

        nativeSessionCount = 1
        do {
            try JarBoxGameStorage.clearInstanceData(jarPath: jar, documents: docs, cloneID: b.id)
            fatalError("reset while JVM alive")
        } catch { }
        require(fm.fileExists(atPath: recordB), "live reset mutated save")
        knownNativeTokens = [77]
        do {
            try JarBoxGameStorage.clearInstanceData(jarPath: jar, documents: docs, cloneID: b.id,
                                                   unrelatedTokens: [78])
            fatalError("unknown owner bypassed guard")
        } catch { }
        require(fm.fileExists(atPath: recordB), "unknown owner mutated save")
        try JarBoxGameStorage.clearInstanceData(jarPath: jar, documents: docs, cloneID: b.id,
                                               unrelatedTokens: [77])
        nativeSessionCount = 0
        knownNativeTokens = []
        require((try fm.contentsOfDirectory(atPath: rootB)).isEmpty, "reset did not empty clone root")
        require(try JarBoxGameStorage.registeredClones(jarPath: jar, documents: docs).contains { $0.id == b.id },
                "reset removed clone registry")
        require(fm.fileExists(atPath: recordA) && fm.fileExists(atPath: original), "reset touched sibling")
        require(defaults.object(forKey: "fpsLimit_" + keyB) as? Int == 15, "reset erased preferences")
        try Data("ACCOUNT_B".utf8).write(to: URL(fileURLWithPath: recordB))

        nativeSessionCount = 1
        do {
            try JarBoxGameStorage.removeClone(
                jarPath: jar, documents: docs, cloneID: a.id)
            fatalError("deleted a tab while JVM was alive")
        } catch { }
        require(fm.fileExists(atPath: recordA), "live-tab deletion mutated save")
        nativeSessionCount = 0
        try JarBoxGameStorage.removeClone(jarPath: jar, documents: docs,
                                           cloneID: a.id)
        require(!fm.fileExists(atPath: rootA), "deleted tab still on disk")
        require(defaults.object(forKey: "fpsLimit_" + keyA) == nil,
                "deleted tab's settings not cleared")
        require(defaults.object(forKey: "fpsLimit_" + keyB) as? Int == 15,
                "sibling settings changed")
        require(String(data: try Data(contentsOf: URL(fileURLWithPath: recordB)),
                       encoding: .utf8) == "ACCOUNT_B", "sibling save changed")
        require(String(data: try Data(contentsOf: URL(fileURLWithPath: original)),
                       encoding: .utf8) == "ORIGINAL_ACCOUNT_SAVE",
                "original account save changed")
        require(JarBoxGameStorage.sharedFPS(jarPath: jar) == 30,
                "clone deletion erased shared FPS")
        require(JarBoxGameStorage.shared3D(jarPath: jar),
                "clone deletion erased shared 3D")
        require(JarBoxGameStorage.sharedResolution(jarPath: jar).w == 320,
                "clone deletion erased shared resolution")
        let remaining = try JarBoxGameStorage.registeredClones(
            jarPath: jar, documents: docs)
        require(remaining.count == 1 && remaining[0].id == b.id,
                "group registry lost sibling")
        do {
            _ = try JarBoxGameStorage.prepareRoot(
                jarPath: jar, documents: docs, cloneID: a.id)
            fatalError("deleted clone could launch again")
        } catch { }
        try JarBoxGameStorage.removeClone(jarPath: jar, documents: docs,
                                           cloneID: b.id)
        require(try JarBoxGameStorage.registeredClones(
            jarPath: jar, documents: docs).isEmpty, "group not emptied")
        require(fm.fileExists(atPath: original), "base deleted with final tab")
        require(fm.fileExists(atPath: jar), "shared source JAR deleted")

        // Batch boundaries include the original, which is never removed.
        let maximum = JarBoxGameStorage.maxTotalTabs - 1
        require(JarBoxGameStorage.allowedAddCount(cloneCount: 0) == maximum, "wrong add limit")
        for bad in [-1, 0, maximum + 1, Int.max] {
            do {
                _ = try JarBoxGameStorage.createDefaultClones(jarPath: jar, documents: docs, count: bad)
                fatalError("invalid add count accepted")
            } catch { }
        }
        require(try JarBoxGameStorage.registeredClones(jarPath: jar, documents: docs).isEmpty,
                "invalid add changed registry")
        let batch = try JarBoxGameStorage.createDefaultClones(jarPath: jar, documents: docs, count: maximum)
        require(batch.count == maximum && Set(batch.map { $0.label }).count == maximum,
                "batch labels or count wrong")
        do {
            _ = try JarBoxGameStorage.createDefaultClones(jarPath: jar, documents: docs, count: 1)
            fatalError("limit exceeded")
        } catch { }
        for bad in [[], [batch[0].id, batch[0].id], [UUID()], batch.map { $0.id } + [UUID()]] as [[UUID]] {
            do {
                try JarBoxGameStorage.removeClones(jarPath: jar, documents: docs, cloneIDs: bad)
                fatalError("invalid delete selection accepted")
            } catch { }
        }
        require(try JarBoxGameStorage.registeredClones(jarPath: jar, documents: docs) == batch,
                "invalid delete changed registry")
        nativeSessionCount = 1
        do {
            try JarBoxGameStorage.removeClones(jarPath: jar, documents: docs, cloneIDs: batch.map { $0.id })
            fatalError("batch delete while JVM active")
        } catch { }
        nativeSessionCount = 0
        try JarBoxGameStorage.removeClones(jarPath: jar, documents: docs, cloneIDs: Array(batch.suffix(2)).map { $0.id })
        let survivors = try JarBoxGameStorage.registeredClones(jarPath: jar, documents: docs)
        require(survivors == Array(batch.dropLast(2)), "wrong batch deletion targets")
        let refilled = try JarBoxGameStorage.createDefaultClones(jarPath: jar, documents: docs, count: 2)
        require(Set((survivors + refilled).map { $0.label }).count == maximum, "duplicate tab names")
        try JarBoxGameStorage.removeClones(jarPath: jar, documents: docs, cloneIDs: (survivors + refilled).map { $0.id })
        require(try JarBoxGameStorage.registeredClones(jarPath: jar, documents: docs).isEmpty,
                "batch did not leave original only")
        require(fm.fileExists(atPath: original) && fm.fileExists(atPath: jar), "batch touched original")

        // Insert next to the current UUID, without renumbering save identities.
        let left = try JarBoxGameStorage.createDefaultClone(jarPath: jar, documents: docs, label: "Tab 1")
        let right = try JarBoxGameStorage.createDefaultClone(jarPath: jar, documents: docs, label: "Tab 2")
        let middle = try JarBoxGameStorage.createCloneAfter(jarPath: jar, documents: docs, after: left.id)
        let first = try JarBoxGameStorage.createCloneAfter(jarPath: jar, documents: docs, after: nil)
        require(try JarBoxGameStorage.registeredClones(jarPath: jar, documents: docs).map { $0.id } ==
                [first.id, left.id, middle.id, right.id], "insertion order wrong")
        do {
            _ = try JarBoxGameStorage.createCloneAfter(jarPath: jar, documents: docs, after: UUID())
            fatalError("missing anchor accepted")
        } catch {}
        require(try JarBoxGameStorage.registeredClones(jarPath: jar, documents: docs).count == 4,
                "missing anchor changed registry")
        try JarBoxGameStorage.removeClones(jarPath: jar, documents: docs,
            cloneIDs: [first.id, left.id, middle.id, right.id])
        require(fm.fileExists(atPath: original), "ordered insertion/deletion touched original")

        // Two installed JARs can have the same sanitized legacy save name.
        // Never guess which one owns the old account data.
        let collidingA = (gameDir as NSString).appendingPathComponent("Shared name.jar")
        let collidingB = (gameDir as NSString).appendingPathComponent("Shared@name.jar")
        try Data([0x50, 0x4b]).write(to: URL(fileURLWithPath: collidingA))
        try Data([0x50, 0x4b]).write(to: URL(fileURLWithPath: collidingB))
        let collision = (docs as NSString).appendingPathComponent("Games Data/Shared_name")
        try fm.createDirectory(atPath: collision, withIntermediateDirectories: true)
        let collisionSave = (collision as NSString).appendingPathComponent("account.rsr")
        try Data("UNTOUCHED_LEGACY_SAVE".utf8).write(to: URL(fileURLWithPath: collisionSave))
        do {
            _ = try JarBoxGameStorage.prepareRoot(jarPath: collidingA, documents: docs)
            fatalError("ambiguous legacy migration was allowed")
        } catch let error as NSError {
            require(error.domain == "JarBox.GameStorage" && error.code == 2,
                    "unexpected ambiguous migration error")
        }
        require(String(data: try Data(contentsOf: URL(fileURLWithPath: collisionSave)),
                       encoding: .utf8) == "UNTOUCHED_LEGACY_SAVE",
                "ambiguous migration touched legacy RMS")
        require(!fm.fileExists(atPath: JarBoxGameStorage.rootPath(
            jarPath: collidingA, documents: docs)),
                "created new root after migration was rejected")

        // A unique owner may still migrate legacy RMS by an atomic rename.
        let only = (gameDir as NSString).appendingPathComponent("Only Owner.jar")
        try Data([0x50, 0x4b]).write(to: URL(fileURLWithPath: only))
        let oldRoot = (docs as NSString).appendingPathComponent("Games Data/Only_Owner")
        try fm.createDirectory(atPath: oldRoot, withIntermediateDirectories: true)
        let oldSave = (oldRoot as NSString).appendingPathComponent("account.rsr")
        try Data("PRESERVED".utf8).write(to: URL(fileURLWithPath: oldSave))
        let moved = try JarBoxGameStorage.prepareRoot(jarPath: only, documents: docs)
        require(!fm.fileExists(atPath: oldRoot), "unique legacy root not moved")
        require(String(data: try Data(contentsOf: URL(fileURLWithPath:
                    (moved as NSString).appendingPathComponent("account.rsr"))),
                       encoding: .utf8) == "PRESERVED",
                "unique legacy account changed during migration")

        // Whole-game deletion preserves unrelated installations and role IDs.
        let victim = (gameDir as NSString).appendingPathComponent("Delete Me.jar")
        try Data([0x50, 0x4b]).write(to: URL(fileURLWithPath: victim))
        let victimRoot = try JarBoxGameStorage.prepareRoot(jarPath: victim, documents: docs)
        let clones = try JarBoxGameStorage.createDefaultClones(jarPath: victim, documents: docs, count: 3)
        JarBoxGameStorage.setTabRole("main", jarPath: victim, cloneID: nil)
        JarBoxGameStorage.setTabRole("buff", jarPath: victim, cloneID: clones[0].id)
        JarBoxGameStorage.setTabRole("assist", jarPath: victim, cloneID: clones[1].id)
        require(JarBoxGameStorage.tabRole(jarPath: victim, cloneID: clones[2].id) == nil, "new clone inherited role")
        JarBoxGameStorage.setTabRole("buff", jarPath: only, cloneID: nil)
        let proxyKey = "jarbox.proxy.selections.v1"
        let otherProxy = "Only Owner.jar|original"
        let targetProxy = "Delete Me.jar|" + clones[0].id.uuidString
        defaults.set([otherProxy: "other", targetProxy: "victim"], forKey: proxyKey)
        let victimRegistry = (docs as NSString).appendingPathComponent("Game Instances/" + JarBoxGameStorage.installId(for: victim) + ".json")
        let cloneRoots = clones.map { JarBoxGameStorage.rootPath(jarPath: victim, documents: docs, cloneID: $0.id) }
        nativeSessionCount = 1
        knownNativeTokens = [777]
        do {
            try JarBoxGameStorage.deleteGame(jarPath: victim, documents: docs, expectedClones: clones.map { $0.id }, unrelatedTokens: [])
            fatalError("delete permitted unknown native owner")
        } catch {}
        require(fm.fileExists(atPath: victim), "refused delete mutated JAR")
        do {
            try JarBoxGameStorage.deleteGame(jarPath: victim, documents: docs, expectedClones: [], unrelatedTokens: [777])
            fatalError("delete permitted stale registry")
        } catch {}
        require(fm.fileExists(atPath: victimRegistry), "stale delete removed registry")
        try JarBoxGameStorage.deleteGame(jarPath: victim, documents: docs, expectedClones: clones.map { $0.id }, unrelatedTokens: [777])
        nativeSessionCount = 0
        knownNativeTokens = []
        for path in [victim, victimRoot, victimRegistry] + cloneRoots {
            require(!fm.fileExists(atPath: path), "victim payload remains")
        }
        require(JarBoxGameStorage.tabRole(jarPath: victim, cloneID: nil) == nil, "original role remains")
        require(JarBoxGameStorage.tabRole(jarPath: victim, cloneID: clones[0].id) == nil, "clone role remains")
        require(JarBoxGameStorage.tabRole(jarPath: only, cloneID: nil) == "buff", "unrelated role deleted")
        require(fm.fileExists(atPath: only) && fm.fileExists(atPath: moved), "unrelated game deleted")
        let remainingProxy = defaults.dictionary(forKey: proxyKey) as? [String: String] ?? [:]
        require(remainingProxy[otherProxy] == "other" && remainingProxy[targetProxy] == nil, "proxy scope wrong")
        defaults.removeObject(forKey: proxyKey)
        JarBoxGameStorage.setTabRole(nil, jarPath: only, cloneID: nil)

        // Interrupted delete before the commit marker must restore staged data.
        let recovery = (gameDir as NSString).appendingPathComponent("Recover.jar")
        try Data("JAR_BYTES".utf8).write(to: URL(fileURLWithPath: recovery))
        let recoveryRoot = try JarBoxGameStorage.prepareRoot(jarPath: recovery, documents: docs)
        let gid = JarBoxGameStorage.installId(for: recovery)
        let staging = URL(fileURLWithPath: docs).appendingPathComponent("Game Deletions/" + gid)
        func stageJournal() throws {
            try fm.createDirectory(at: staging, withIntermediateDirectories: true)
            let manifest: [String: Any] = ["fileName": "Recover.jar", "cloneIDs": [],
                "relativePaths": ["games/Recover.jar", "Games Data/inst-" + gid], "legacyOwned": true]
            try JSONSerialization.data(withJSONObject: manifest).write(to: staging.appendingPathComponent("manifest.json"))
            try fm.moveItem(at: URL(fileURLWithPath: recovery), to: staging.appendingPathComponent("item-0"))
        }
        try stageJournal()
        try JarBoxGameStorage.recoverGameDeletions(documents: docs)
        require((try String(contentsOfFile: recovery, encoding: .utf8)) == "JAR_BYTES", "rollback lost JAR")
        require(fm.fileExists(atPath: recoveryRoot), "rollback lost root")
        require(!fm.fileExists(atPath: staging.path), "rollback journal remains")
        // Committed delete cleanup must never restore a partially erased game.
        try stageJournal()
        try fm.moveItem(at: URL(fileURLWithPath: recoveryRoot), to: staging.appendingPathComponent("item-1"))
        try Data().write(to: staging.appendingPathComponent("committed"))
        try JarBoxGameStorage.recoverGameDeletions(documents: docs)
        require(!fm.fileExists(atPath: recovery) && !fm.fileExists(atPath: recoveryRoot), "committed game resurrected")
        require(!fm.fileExists(atPath: staging.path), "committed journal remains")

        // Ambiguous legacy root must never be destroyed.
        do {
            try JarBoxGameStorage.deleteGame(jarPath: collidingA, documents: docs, expectedClones: [], unrelatedTokens: [])
            fatalError("ambiguous legacy deletion accepted")
        } catch {}
        require(fm.fileExists(atPath: collidingA) && fm.fileExists(atPath: collisionSave), "ambiguous data deleted")

        // Existing symbolic links must never become save roots.
        let linkedJAR = (gameDir as NSString).appendingPathComponent("Linked.jar")
        try Data([0x50, 0x4b]).write(to: URL(fileURLWithPath: linkedJAR))
        let linkedRoot = JarBoxGameStorage.rootPath(jarPath: linkedJAR, documents: docs)
        try fm.createSymbolicLink(atPath: linkedRoot, withDestinationPath: moved)
        do {
            _ = try JarBoxGameStorage.prepareRoot(jarPath: linkedJAR, documents: docs)
            fatalError("symbolic link save root accepted")
        } catch let error as NSError {
            require(error.domain == "JarBox.GameStorage" && error.code == 1,
                    "unexpected symlink validation error")
        }
    }
}
'''


class CloneInstanceStorageTest(unittest.TestCase):
    def test_compiled_swift_clone_defaults_and_deletion(self):
        swiftc = shutil.which("swiftc")
        if not swiftc:
            self.skipTest("swiftc unavailable")
        crypto = subprocess.run(
            [swiftc, "-typecheck", "-"],
            input="import CryptoKit\n", capture_output=True,
            text=True, timeout=15)
        if crypto.returncode != 0:
            self.skipTest("Host Swift toolchain does not include CryptoKit")
        source = SWIFT.read_text(encoding="utf-8")
        begin = source.index("enum JarBoxGameStorage {")
        end = source.index("\n}\n\n// The parked library", begin) + 2
        storage = source[begin:end]
        self.assertIn("createDefaultClone(", storage)
        self.assertIn("removeClone(", storage)
        self.assertNotIn("copyItem(atPath: source", storage)
        with tempfile.TemporaryDirectory(prefix="jarbox-clone-swift-") as temp:
            src = Path(temp) / "CloneHarness.swift"
            exe = Path(temp) / "CloneHarness"
            src.write_text(HARNESS + storage + "\n" + MAIN)
            compile_result = subprocess.run(
                [swiftc, "-swift-version", "5", "-parse-as-library",
                 str(src), "-o", str(exe)],
                capture_output=True, text=True, timeout=70)
            self.assertEqual(
                compile_result.returncode, 0,
                "Swift storage harness compilation failed.\n"
                + compile_result.stdout + compile_result.stderr)
            run_result = subprocess.run(
                [str(exe)], capture_output=True, text=True, timeout=30)
            self.assertEqual(
                run_result.returncode, 0,
                "Swift storage harness runtime failed.\n"
                + run_result.stdout + run_result.stderr)

    def test_storage_helpers_are_in_compilable_extracted_enum(self):
        source = SWIFT.read_text(encoding="utf-8")
        begin = source.index("enum JarBoxGameStorage {")
        end = source.index("\n}\n\n// The parked library", begin) + 2
        storage = source[begin:end]
        self.assertIn("func legacyOwners(jarPath: String,", storage)
        self.assertIn("func isSymbolicLink(_ path: String)", storage)
        self.assertIn("values?.isSymbolicLink ?? true", storage)
        self.assertIn('name.lowercased().hasSuffix(".jar")', storage)

    def test_launch_carries_instance_uuid_to_save_root(self):
        source = GAME.read_text(encoding="utf-8")
        self.assertIn("let cloneID: UUID?", source)
        self.assertIn("self.cloneID = cloneID", source)
        self.assertIn("let instanceCloneID = cloneID", source)
        self.assertIn("cloneID: instanceCloneID", source)
        self.assertIn("documents: docs, cloneID: cloneID)", source)
        self.assertIn("ownsLiveInstance(for path: String", source)

    def test_group_ui_uses_clone_menu_and_bounded_quantities(self):
        source = SWIFT.read_text(encoding="utf-8")
        self.assertIn('title: "Nhân bản"', source)
        for title in ("Thêm", "Xóa", "Thêm theo số lượng", "Xóa theo số lượng"):
            self.assertIn('title: "' + title + '"', source)
        self.assertIn("maxTotalTabs = 30", source)
        self.assertIn("validTabQuantity(count, maximum: maximum)", source)
        self.assertIn("cloneIDs: clones.map { $0.id }", source)
        self.assertIn("createDefaultClone(", source)
        self.assertIn("removeClone(", source)
        self.assertIn("func gameTabItems(for game: GameViewController)", source)
        self.assertIn("func openGameTabAfterPark(", source)
        self.assertIn("cloneCount:", source)
        self.assertIn("cloneID: cloneID)", source)
        self.assertIn('showTabInformationPicker(for: app, clones: clones)', source)
        self.assertIn('func showSharedFPSOptions(for app:', source)
        self.assertIn('func showShared3DOptions(for app:', source)
        self.assertIn('Self.setResolution(w: option.w, h: option.h, for: app)', source)
        self.assertNotIn('Self.resolution(for: app, cloneID:', source)
        self.assertIn('JarBoxGameStorage.sharedResolution(jarPath: app.path)', source)
        self.assertIn('Self.setFpsLimit(option.value, for: app)', source)
        self.assertIn('Self.set3DSupersampling(true, for: app)', source)
        self.assertIn('JarBoxGameStorage.sharedFPS(jarPath: app.path)', source)
        self.assertIn('JarBoxGameStorage.shared3D(jarPath: app.path)', source)
        self.assertIn('gameForTab(app.path, cloneID: tab.id) != nil', source)
        self.assertIn('return UIMenu(children: [stop, infoAction, cloneMenu, rename,', source)
        self.assertIn('blockedClonedJAR = true', source)
        self.assertIn('try fm.replaceItemAt(destURL, withItemAt: pending)', source)
        self.assertIn("rms-events.log", source)
        self.assertIn("settings-events.log", source)
        self.assertIn("expectedClones: clones.map { $0.id }", source)
        self.assertIn("recoverGameDeletions(documents:", source)


if __name__ == "__main__":
    unittest.main()
