//
//  AppsListViewController.swift
//  J2MEEmulator
//
//  Springboard-style home screen with app grid.
//

import UIKit
import UniformTypeIdentifiers
import Darwin
import CryptoKit

// Stable, collision-resistant per-install data paths shared by the game
// runner, library settings and RMS diagnostics. A copied JAR with a distinct
// filename gets distinct data; changing only its display alias does not.
enum JarBoxGameStorage {
    // Default callers require an idle registry. The main-actor coordinator
    // can explicitly account for unrelated live owners before a mutation.
    nonisolated static func requireMutationSafety(unrelatedTokens: [UInt64] = []) throws {
        // Admissions occur on the main actor. Reject a changing registry:
        // a retiring known token must not mask an unknown surviving owner.
        let before = Int(jvm_bridge_active_session_count())
        let active = Set(unrelatedTokens).filter {
            $0 != 0 && jvm_bridge_session_is_active_for_token($0) != 0
        }
        let after = Int(jvm_bridge_active_session_count())
        guard (unrelatedTokens.isEmpty || Thread.isMainThread),
              before == after, after == active.count else {
            throw NSError(domain: "JarBox.GameStorage", code: 13,
                userInfo: [NSLocalizedDescriptionKey: "Chưa xác nhận các phiên cần xóa đã dừng hẳn."])
        }
    }

    // Includes the original; independent of the number of live JVM slots.
    // Preserve the previous limit of 16 clones + one original.
    nonisolated static let maxTotalTabs = 30

    nonisolated static func allowedAddCount(cloneCount: Int) -> Int {
        max(0, maxTotalTabs - 1 - cloneCount)
    }

    nonisolated static func validTabQuantity(_ count: Int, maximum: Int) -> Bool {
        count >= 1 && count <= maximum
    }

    nonisolated static func tabQuantityError(maximum: Int) -> NSError {
        NSError(domain: "JarBox.GameStorage", code: 12,
            userInfo: [NSLocalizedDescriptionKey: maximum > 0
                ? "Số lượng phải từ 1 đến " + String(maximum) + "."
                : "Không còn tab có thể thêm hoặc xóa."])
    }

    nonisolated static func exactFileName(for path: String) -> String {
        URL(fileURLWithPath: path).lastPathComponent
    }

    nonisolated static func installId(for path: String) -> String {
        let name = exactFileName(for: path)
        let digest = SHA256.hash(data: Data(name.utf8))
        return digest.map { String(format: "%02x", $0) }.joined()
    }

    nonisolated static func legacyId(for path: String) -> String {
        URL(fileURLWithPath: path).deletingPathExtension().lastPathComponent
            .replacingOccurrences(of: "[^a-zA-Z0-9._-]", with: "_",
                                  options: .regularExpression)
    }

    // Reject symlink save directories before any migration or destructive
    // operation. If metadata cannot be read, fail closed (treat as unsafe).
    nonisolated private static func isSymbolicLink(_ path: String) -> Bool {
        let values = try? URL(fileURLWithPath: path).resourceValues(
            forKeys: [.isSymbolicLinkKey])
        return values?.isSymbolicLink ?? true
    }

    // Legacy saves were keyed by a sanitized JAR basename. Different JARs
    // can collapse to the same name (e.g. "A B.jar" and "A@B.jar").
    // Never migrate or inherit a legacy RMS directory unless precisely one
    // installed source JAR is a possible owner.
    nonisolated private static func legacyOwners(jarPath: String,
                                                 documents: String) -> [String] {
        let games = (documents as NSString).appendingPathComponent("games")
        guard let names = try? FileManager.default.contentsOfDirectory(
            atPath: games) else { return [] }
        let legacyName = legacyId(for: jarPath)
        return names.filter { name in
            name.lowercased().hasSuffix(".jar") &&
                legacyId(for: (games as NSString).appendingPathComponent(name)) == legacyName
        }.sorted()
    }

    /// The original keeps its current save directory for backward compatibility.
    /// Every clone gets a sibling directory, never a child of the original:
    /// deleting the original must never delete another instance's RMS.
    nonisolated static func rootPath(jarPath: String, documents: String,
                                     cloneID: UUID? = nil) -> String {
        let group = installId(for: jarPath)
        let suffix = cloneID.map { "-clone-" + $0.uuidString.lowercased() } ?? ""
        return (documents as NSString).appendingPathComponent("Games Data/inst-" + group + suffix)
    }

    // Resolution is a group preference. Keep the original installation's
    // existing keys so upgrades preserve its chosen dimensions.
    nonisolated static func sharedResolution(jarPath: String) -> (w: Int, h: Int) {
        let gid = installId(for: jarPath)
        let w = UserDefaults.standard.object(forKey: "resW_" + gid) as? Int ?? 240
        let h = UserDefaults.standard.object(forKey: "resH_" + gid) as? Int ?? 320
        return (w, h)
    }

    nonisolated static func setSharedResolution(w: Int, h: Int, jarPath: String) {
        let gid = installId(for: jarPath)
        UserDefaults.standard.set(w, forKey: "resW_" + gid)
        UserDefaults.standard.set(h, forKey: "resH_" + gid)
    }

    nonisolated static func sharedFPS(jarPath: String) -> Int {
        UserDefaults.standard.integer(forKey: "fpsLimit_" + installId(for: jarPath))
    }

    nonisolated static func setSharedFPS(_ fps: Int, jarPath: String) {
        UserDefaults.standard.set(fps, forKey: "fpsLimit_" + installId(for: jarPath))
    }

    nonisolated static func shared3D(jarPath: String) -> Bool {
        UserDefaults.standard.bool(forKey: "ss3d_" + installId(for: jarPath))
    }

    nonisolated static func setShared3D(_ enabled: Bool, jarPath: String) {
        UserDefaults.standard.set(enabled, forKey: "ss3d_" + installId(for: jarPath))
    }

    nonisolated static func settingsId(jarPath: String, cloneID: UUID? = nil) -> String {
        let group = installId(for: jarPath)
        return cloneID.map { group + "_clone_" + $0.uuidString.lowercased() } ?? group
    }

    nonisolated static func tabRole(jarPath: String, cloneID: UUID?) -> String? {
        let key = "tabRole_" + settingsId(jarPath: jarPath, cloneID: cloneID)
        guard let role = UserDefaults.standard.string(forKey: key),
              ["main", "buff", "assist"].contains(role) else { return nil }
        return role
    }

    nonisolated static func setTabRole(_ role: String?, jarPath: String, cloneID: UUID?) {
        let key = "tabRole_" + settingsId(jarPath: jarPath, cloneID: cloneID)
        if let role, ["main", "buff", "assist"].contains(role) {
            UserDefaults.standard.set(role, forKey: key)
        } else { UserDefaults.standard.removeObject(forKey: key) }
    }

    nonisolated private static func clearInstancePreferences(jarPath: String, cloneID: UUID?) {
        let defaults = UserDefaults.standard
        let instance = settingsId(jarPath: jarPath, cloneID: cloneID)
        for prefix in ["displayName_", "ss3d_", "resW_", "resH_", "fpsLimit_", "tabRole_"] {
            defaults.removeObject(forKey: prefix + instance)
        }
        let key = "jarbox.proxy.selections.v1"
        var selections = defaults.dictionary(forKey: key) as? [String: String] ?? [:]
        selections.removeValue(forKey: exactFileName(for: jarPath) + "|" + (cloneID?.uuidString ?? "original"))
        defaults.set(selections, forKey: key)
        if let cloneID, defaults.string(forKey: "lastTab_" + installId(for: jarPath)) == cloneID.uuidString {
            rememberLastTab(jarPath: jarPath, cloneID: nil)
        }
    }

    // Remember the last exited tab per installed JAR, independent of the
    // global last-live-token shortcut. UUIDs survive app relaunch.
    nonisolated static func rememberLastTab(jarPath: String, cloneID: UUID?) {
        let key = "lastTab_" + installId(for: jarPath)
        if let cloneID {
            UserDefaults.standard.set(cloneID.uuidString, forKey: key)
        } else {
            UserDefaults.standard.removeObject(forKey: key)
        }
    }

    nonisolated static func lastTab(jarPath: String, registered: [UUID]) -> UUID? {
        let key = "lastTab_" + installId(for: jarPath)
        guard let value = UserDefaults.standard.string(forKey: key),
              let id = UUID(uuidString: value), registered.contains(id) else { return nil }
        return id
    }

    // The original tab is nil; use an optional INDEX to distinguish it
    // from the absence of a candidate. Never wrap more than once.
    nonisolated static func nextRunningTabIndex(ordered: [UUID?], closing: UUID?,
                                                running: Set<UUID?>) -> Int? {
        guard let origin = ordered.firstIndex(of: closing), ordered.count > 1 else { return nil }
        for offset in 1..<ordered.count {
            let index = (origin + offset) % ordered.count
            if running.contains(ordered[index]) { return index }
        }
        return nil
    }

    // Prefer the nearest running tab on the left, then any running tab
    // on the right. Never start a stopped tab implicitly after deletion.
    nonisolated static func deletionNeighborIndex(ordered: [UUID?], deleting: UUID?,
                                                 running: Set<UUID?>) -> Int? {
        guard let origin = ordered.firstIndex(of: deleting), ordered.count > 1 else { return nil }
        let left = ordered.indices.prefix(origin).reversed()
        let right = ordered.indices.dropFirst(origin + 1)
        return left.first { running.contains(ordered[$0]) } ??
            right.first { running.contains(ordered[$0]) }
    }

    nonisolated static func entryTabIndex(ordered: [UUID?], remembered: UUID?,
                                          running: Set<UUID?>) -> Int? {
        guard !ordered.isEmpty else { return nil }
        if running.contains(remembered), let index = ordered.firstIndex(of: remembered) {
            return index
        }
        return ordered.firstIndex { running.contains($0) } ?? 0
    }

    struct CloneRecord: Codable, Equatable {
        let id: UUID
        let label: String
        let createdAt: Date
    }

    private struct CloneGroup: Codable {
        let sourceJARFileName: String
        var clones: [CloneRecord]
    }

    // Save registry mutations run from both the main UI and a JVM worker.
    nonisolated private static let cloneRegistryLock = NSLock()

    nonisolated private static func cloneRegistryPath(jarPath: String,
                                                       documents: String) -> String {
        (documents as NSString).appendingPathComponent(
            "Game Instances/" + installId(for: jarPath) + ".json")
    }

    /// Read-only group metadata. Malformed JSON fails loudly instead of
    /// pretending clones do not exist. No action touches save payloads.
    nonisolated static func registeredClones(jarPath: String,
                                             documents: String) throws -> [CloneRecord] {
        cloneRegistryLock.lock()
        defer { cloneRegistryLock.unlock() }
        return try readCloneGroup(jarPath: jarPath, documents: documents).clones
    }

    nonisolated private static func readCloneGroup(jarPath: String,
                                                    documents: String) throws -> CloneGroup {
        let path = cloneRegistryPath(jarPath: jarPath, documents: documents)
        let name = exactFileName(for: jarPath)
        guard FileManager.default.fileExists(atPath: path) else {
            return CloneGroup(sourceJARFileName: name, clones: [])
        }
        let group = try JSONDecoder().decode(CloneGroup.self,
                                      from: Data(contentsOf: URL(fileURLWithPath: path)))
        guard group.sourceJARFileName == name else {
            throw NSError(domain: "JarBox.GameStorage", code: 5,
                userInfo: [NSLocalizedDescriptionKey: "Nhóm bản nhân không khớp JAR gốc."])
        }
        return group
    }

    /// Create a factory-default instance: the same immutable JAR bytes, but
    /// no original RMS, session logs, display alias or preference values.
    /// Never copy from the running original. No JVM is started here.
    nonisolated static func createDefaultClone(jarPath: String, documents: String,
                                                label: String) throws -> CloneRecord {
        let records = try createClones(jarPath: jarPath, documents: documents,
                                       count: 1, explicitLabel: label)
        return records[0]
    }

    nonisolated static func createCloneAfter(jarPath: String, documents: String,
                                             after: UUID?) throws -> CloneRecord {
        try createClones(jarPath: jarPath, documents: documents, count: 1,
                         explicitLabel: nil, insertionAfter: [after])[0]
    }

    nonisolated static func createDefaultClones(jarPath: String, documents: String,
                                                 count: Int) throws -> [CloneRecord] {
        try createClones(jarPath: jarPath, documents: documents,
                         count: count, explicitLabel: nil)
    }

    nonisolated private static func createClones(jarPath: String, documents: String,
                                                   count: Int, explicitLabel: String?,
                                                   insertionAfter: [UUID?] = []) throws -> [CloneRecord] {
        cloneRegistryLock.lock()
        defer { cloneRegistryLock.unlock() }
        guard FileManager.default.fileExists(atPath: jarPath),
              !deletionPending(jarPath: jarPath, documents: documents) else {
            throw NSError(domain: "JarBox.GameStorage", code: 11,
                userInfo: [NSLocalizedDescriptionKey: "Không tìm thấy file JAR nguồn."])
        }
        var group = try readCloneGroup(jarPath: jarPath, documents: documents)
        let maximum = allowedAddCount(cloneCount: group.clones.count)
        guard validTabQuantity(count, maximum: maximum) else {
            throw tabQuantityError(maximum: maximum)
        }
        // [] means append; [nil] means directly after the original.
        let insertion: Int
        if insertionAfter.isEmpty {
            insertion = group.clones.count
        } else if let after = insertionAfter[0] {
            guard let index = group.clones.firstIndex(where: { $0.id == after }) else {
                throw NSError(domain: "JarBox.GameStorage", code: 14,
                    userInfo: [NSLocalizedDescriptionKey: "Tab nguồn không còn tồn tại."])
            }
            insertion = index + 1
        } else {
            insertion = 0
        }
        var used = Set(group.clones.map { $0.label })
        var records: [CloneRecord] = []
        var next = 1
        for _ in 0..<count {
            let title: String
            if let explicitLabel {
                title = explicitLabel.trimmingCharacters(in: .whitespacesAndNewlines)
            } else {
                while used.contains("Tab " + String(next)) { next += 1 }
                title = "Tab " + String(next)
            }
            guard !title.isEmpty && title.count <= 80 else {
                throw NSError(domain: "JarBox.GameStorage", code: 7,
                    userInfo: [NSLocalizedDescriptionKey: "Tên tab mới không hợp lệ."])
            }
            used.insert(title)
            records.append(CloneRecord(id: UUID(), label: title, createdAt: Date()))
        }
        let fm = FileManager.default
        let base = (documents as NSString).appendingPathComponent("Games Data")
        try fm.createDirectory(atPath: base, withIntermediateDirectories: true)
        var created: [String] = []
        do {
            for record in records {
                let target = rootPath(jarPath: jarPath, documents: documents, cloneID: record.id)
                guard !fm.fileExists(atPath: target) else {
                    throw NSError(domain: "JarBox.GameStorage", code: 8,
                        userInfo: [NSLocalizedDescriptionKey: "Thư mục tab mới đã tồn tại."])
                }
                try fm.createDirectory(atPath: target, withIntermediateDirectories: false)
                created.append(target)
            }
            group.clones.insert(contentsOf: records, at: insertion)
            try writeCloneGroup(group, jarPath: jarPath, documents: documents)
        } catch {
            for target in created { try? fm.removeItem(atPath: target) }
            throw error
        }
        return records
    }

    nonisolated private static func writeCloneGroup(_ group: CloneGroup,
                                                      jarPath: String,
                                                      documents: String) throws {
        let path = cloneRegistryPath(jarPath: jarPath, documents: documents)
        try FileManager.default.createDirectory(
            atPath: (path as NSString).deletingLastPathComponent,
            withIntermediateDirectories: true)
        try JSONEncoder().encode(group).write(
            to: URL(fileURLWithPath: path), options: .atomic)
    }

    /// Deletes exactly one independent clone's save and preferences.
    /// The original JAR and all sibling roots are untouched. Until the
    /// native coordinator supports per-instance teardown, require idle JVMs.
    nonisolated static func removeClone(jarPath: String, documents: String,
                                        cloneID: UUID) throws {
        try removeClones(jarPath: jarPath, documents: documents, cloneIDs: [cloneID])
    }

    // Validate the complete selection and stage all roots before publishing
    // a single registry update. Never remove the original (no UUID).
    nonisolated static func removeClones(jarPath: String, documents: String,
                                         cloneIDs: [UUID], unrelatedTokens: [UInt64] = []) throws {
        cloneRegistryLock.lock()
        defer { cloneRegistryLock.unlock() }
        try requireMutationSafety(unrelatedTokens: unrelatedTokens)
        var group = try readCloneGroup(jarPath: jarPath, documents: documents)
        guard validTabQuantity(cloneIDs.count, maximum: group.clones.count) else {
            throw tabQuantityError(maximum: group.clones.count)
        }
        let ids = Set(cloneIDs)
        guard ids.count == cloneIDs.count,
              ids.isSubset(of: Set(group.clones.map { $0.id })) else {
            throw NSError(domain: "JarBox.GameStorage", code: 14,
                userInfo: [NSLocalizedDescriptionKey: "Danh sách tab cần xóa đã thay đổi hoặc không hợp lệ."])
        }
        let fm = FileManager.default
        var targets: [(root: String, tomb: String)] = []
        for id in cloneIDs {
            let target = rootPath(jarPath: jarPath, documents: documents, cloneID: id)
            var directory: ObjCBool = false
            guard fm.fileExists(atPath: target, isDirectory: &directory),
                  directory.boolValue, !isSymbolicLink(target) else {
                throw NSError(domain: "JarBox.GameStorage", code: 15,
                    userInfo: [NSLocalizedDescriptionKey: "Thư mục tab không an toàn hoặc đã mất."])
            }
            targets.append((target, target + ".deleting-" + UUID().uuidString))
        }
        var staged: [(root: String, tomb: String)] = []
        do {
            for target in targets {
                try fm.moveItem(atPath: target.root, toPath: target.tomb)
                staged.append(target)
            }
            group.clones.removeAll { ids.contains($0.id) }
            try writeCloneGroup(group, jarPath: jarPath, documents: documents)
        } catch {
            for item in staged.reversed() { try? fm.moveItem(atPath: item.tomb, toPath: item.root) }
            throw error
        }
        // The registry is committed. Never restore a partially erased root.
        // If disk cleanup fails, report it explicitly rather than resurrect
        // a tab whose files might already have been deleted.
        var cleanupFailed = false
        for target in staged {
            do { try fm.removeItem(atPath: target.tomb) }
            catch { cleanupFailed = true; NSLog("[JarBoxStorage] clone cleanup failed: %@", error.localizedDescription) }
        }
        for id in cloneIDs { clearInstancePreferences(jarPath: jarPath, cloneID: id) }
        if cleanupFailed {
            throw NSError(domain: "JarBox.GameStorage", code: 18,
                userInfo: [NSLocalizedDescriptionKey: "Đã bỏ các tab khỏi danh sách nhưng chưa dọn hết dữ liệu trên đĩa."])
        }
    }

    private struct GameDeletionJournal: Codable {
        let fileName: String
        let cloneIDs: [UUID]
        let relativePaths: [String]
        let legacyOwned: Bool
    }

    nonisolated private static func deletionError(_ message: String) -> NSError {
        NSError(domain: "JarBox.GameStorage", code: 20, userInfo: [NSLocalizedDescriptionKey: message])
    }

    nonisolated private static func deletionDirectory(jarPath: String, documents: String) -> URL {
        URL(fileURLWithPath: documents, isDirectory: true).appendingPathComponent("Game Deletions", isDirectory: true)
            .appendingPathComponent(installId(for: jarPath), isDirectory: true)
    }

    nonisolated static func deletionPending(jarPath: String, documents: String) -> Bool {
        FileManager.default.fileExists(atPath: deletionDirectory(jarPath: jarPath, documents: documents).path)
    }

    // Accept only exact install roots, known legacy ownership, or old reset/delete
    // tombstones with canonical UUID suffixes. Never follow a symbolic link.
    nonisolated private static func ownedRootName(_ name: String, group: String) -> Bool {
        let base = "inst-" + group
        guard name.hasPrefix(base) else { return false }
        var rest = String(name.dropFirst(base.count))
        if rest.hasPrefix("-clone-") {
            rest = String(rest.dropFirst(7))
            guard rest.count >= 36, UUID(uuidString: String(rest.prefix(36))) != nil else { return false }
            rest = String(rest.dropFirst(36))
        }
        if rest.isEmpty { return true }
        for prefix in [".deleting-", ".reset-"] where rest.hasPrefix(prefix) {
            let suffix = String(rest.dropFirst(prefix.count))
            if suffix.count == 36, UUID(uuidString: suffix) != nil { return true }
        }
        return false
    }

    nonisolated private static func deletionPathsValid(_ journal: GameDeletionJournal, group: String) -> Bool {
        let name = journal.fileName
        guard !name.isEmpty, !name.contains("/"), !name.contains("\\"), name.lowercased().hasSuffix(".jar"),
              installId(for: name) == group,
              Set(journal.cloneIDs).count == journal.cloneIDs.count,
              Set(journal.relativePaths).count == journal.relativePaths.count,
              journal.relativePaths.contains("games/" + name) else { return false }
        let legacy = legacyId(for: name)
        return journal.relativePaths.allSatisfy { relative in
            let parts = relative.split(separator: "/", omittingEmptySubsequences: false).map(String.init)
            guard parts.count == 2, !parts[1].isEmpty, parts[1] != ".", parts[1] != ".." else { return false }
            switch parts[0] {
            case "games": return parts[1] == name
            case "Game Instances": return parts[1] == group + ".json"
            case "Games Data":
                return ownedRootName(parts[1], group: group) ||
                    (journal.legacyOwned && parts[1] == legacy && !legacy.hasPrefix("inst-") &&
                     !legacy.isEmpty && legacy != "." && legacy != "..")
            default: return false
            }
        }
    }

    nonisolated private static func safeDeletionSource(_ relative: String, documents: String) throws -> URL {
        let url = URL(fileURLWithPath: documents, isDirectory: true).appendingPathComponent(relative)
        let parent = url.deletingLastPathComponent()
        let fm = FileManager.default
        // Missing parent is allowed for crash recovery; any present parent must be a real directory.
        if fm.fileExists(atPath: parent.path) {
            var directory: ObjCBool = false
            guard fm.fileExists(atPath: parent.path, isDirectory: &directory), directory.boolValue,
                  !isSymbolicLink(parent.path) else { throw deletionError("Thư mục dữ liệu không an toàn.") }
        }
        if fm.fileExists(atPath: url.path), isSymbolicLink(url.path) {
            throw deletionError("Không xóa đường dẫn liên kết.")
        }
        return url
    }

    nonisolated private static func finishGameDeletion(_ directory: URL, documents: String) throws {
        let fm = FileManager.default
        guard !isSymbolicLink(directory.path) else { throw deletionError("Nhật ký xóa không an toàn.") }
        let manifest = directory.appendingPathComponent("manifest.json")
        let marker = directory.appendingPathComponent("committed")
        if !fm.fileExists(atPath: manifest.path) {
            // Crash before staging or after all payload cleanup. Never delete unknown files.
            let remaining = try fm.contentsOfDirectory(atPath: directory.path)
            guard remaining.allSatisfy({ $0 == "committed" }) else {
                throw deletionError("Thiếu thông tin phục hồi xóa game.")
            }
            try fm.removeItem(at: directory)
            return
        }
        guard !isSymbolicLink(manifest.path) else { throw deletionError("Nhật ký xóa không an toàn.") }
        let journal = try JSONDecoder().decode(GameDeletionJournal.self, from: Data(contentsOf: manifest))
        guard deletionPathsValid(journal, group: directory.lastPathComponent) else {
            throw deletionError("Thông tin phục hồi xóa game không hợp lệ.")
        }
        let committed = fm.fileExists(atPath: marker.path)
        let sources = try journal.relativePaths.map { try safeDeletionSource($0, documents: documents) }
        let slots = sources.indices.map { directory.appendingPathComponent("item-" + String($0)) }
        let allowed = Set(["manifest.json", "committed"] + slots.map { $0.lastPathComponent })
        guard Set(try fm.contentsOfDirectory(atPath: directory.path)).isSubset(of: allowed) else {
            throw deletionError("Có dữ liệu không xác định trong giao dịch xóa.")
        }
        for i in sources.indices {
            let source = fm.fileExists(atPath: sources[i].path)
            let staged = fm.fileExists(atPath: slots[i].path)
            guard (!staged || !isSymbolicLink(slots[i].path)),
                  (committed ? !source : (source != staged)) else {
                throw deletionError("Dữ liệu đã thay đổi; không tự ghi đè khi phục hồi.")
            }
        }
        if committed {
            // Keep the durable commit marker until every staged payload is gone.
            for slot in slots where fm.fileExists(atPath: slot.path) { try fm.removeItem(at: slot) }
            let jar = URL(fileURLWithPath: documents).appendingPathComponent("games").appendingPathComponent(journal.fileName).path
            for id in [nil] + journal.cloneIDs.map(Optional.some) {
                clearInstancePreferences(jarPath: jar, cloneID: id)
            }
            rememberLastTab(jarPath: jar, cloneID: nil)
            let defaults = UserDefaults.standard
            let group = installId(for: jar)
            for prefix in ["displayName_", "ss3d_", "resW_", "resH_", "fpsLimit_", "tabRole_"] {
                let base = prefix + group + "_clone_"
                for key in defaults.dictionaryRepresentation().keys where key.hasPrefix(base) {
                    let suffix = String(key.dropFirst(base.count))
                    if suffix.count == 36, UUID(uuidString: suffix) != nil { defaults.removeObject(forKey: key) }
                }
            }
            let proxyKey = "jarbox.proxy.selections.v1"
            let selections = defaults.dictionary(forKey: proxyKey) as? [String: String] ?? [:]
            let proxyPrefix = journal.fileName + "|"
            defaults.set(selections.filter { key, _ in
                guard key.hasPrefix(proxyPrefix) else { return true }
                let suffix = String(key.dropFirst(proxyPrefix.count))
                return suffix != "original" && !(suffix.count == 36 && UUID(uuidString: suffix) != nil)
            }, forKey: proxyKey)
            if journal.legacyOwned {
                let legacy = legacyId(for: jar)
                for prefix in ["displayName_", "ss3d_", "resW_", "resH_", "fpsLimit_"] {
                    UserDefaults.standard.removeObject(forKey: prefix + legacy)
                }
            }
        } else {
            for i in sources.indices.reversed() where fm.fileExists(atPath: slots[i].path) {
                try fm.moveItem(at: slots[i], to: sources[i])
            }
        }
        // No staged payload remains. Remove the manifest first so a crash
        // between these final steps is distinguishable from an uncommitted delete.
        try fm.removeItem(at: manifest)
        try fm.removeItem(at: directory)
    }

    nonisolated static func recoverGameDeletions(documents: String) throws {
        let fm = FileManager.default
        let base = URL(fileURLWithPath: documents, isDirectory: true).appendingPathComponent("Game Deletions", isDirectory: true)
        guard fm.fileExists(atPath: base.path) else { return }
        guard !isSymbolicLink(base.path) else { throw deletionError("Thư mục phục hồi không an toàn.") }
        try requireMutationSafety()
        for directory in try fm.contentsOfDirectory(at: base, includingPropertiesForKeys: [.isDirectoryKey]) {
            guard directory.lastPathComponent.count == 64,
                  directory.lastPathComponent.allSatisfy({ "0123456789abcdef".contains($0) }) else {
                throw deletionError("Có thư mục phục hồi không xác định.")
            }
            try finishGameDeletion(directory, documents: documents)
        }
    }

    nonisolated static func deleteGame(jarPath: String, documents: String, expectedClones: [UUID],
                                       unrelatedTokens: [UInt64]) throws {
        cloneRegistryLock.lock()
        defer { cloneRegistryLock.unlock() }
        try requireMutationSafety(unrelatedTokens: unrelatedTokens)
        let fm = FileManager.default
        let group = try readCloneGroup(jarPath: jarPath, documents: documents)
        guard group.clones.map({ $0.id }) == expectedClones else { throw deletionError("Danh sách tab đã thay đổi.") }
        let jar = URL(fileURLWithPath: jarPath).standardizedFileURL
        let expectedJAR = URL(fileURLWithPath: documents).appendingPathComponent("games").appendingPathComponent(exactFileName(for: jarPath)).standardizedFileURL
        guard jar.path == expectedJAR.path, fm.fileExists(atPath: jar.path) else { throw deletionError("JAR không còn hợp lệ.") }
        let gid = installId(for: jarPath)
        let directory = deletionDirectory(jarPath: jarPath, documents: documents)
        guard !fm.fileExists(atPath: directory.path) else { throw deletionError("Còn thao tác xóa game chưa được phục hồi.") }
        let base = directory.deletingLastPathComponent()
        try fm.createDirectory(at: base, withIntermediateDirectories: true)
        guard !isSymbolicLink(base.path) else { throw deletionError("Thư mục phục hồi không an toàn.") }
        let dataBase = URL(fileURLWithPath: documents).appendingPathComponent("Games Data")
        let legacy = legacyId(for: jarPath)
        let legacyOwned = legacyOwners(jarPath: jarPath, documents: documents) == [exactFileName(for: jarPath)]
        var paths = ["games/" + exactFileName(for: jarPath)]
        if fm.fileExists(atPath: cloneRegistryPath(jarPath: jarPath, documents: documents)) {
            paths.append("Game Instances/" + gid + ".json")
        }
        if fm.fileExists(atPath: dataBase.path) {
            guard !isSymbolicLink(dataBase.path) else { throw deletionError("Thư mục dữ liệu không an toàn.") }
            for name in try fm.contentsOfDirectory(atPath: dataBase.path) {
                if ownedRootName(name, group: gid) {
                    paths.append("Games Data/" + name)
                } else if !legacy.isEmpty, legacy != ".", legacy != "..", name == legacy {
                    guard legacyOwned, !legacy.hasPrefix("inst-") else {
                        throw deletionError("Dữ liệu cũ có thể thuộc nhiều game. Không thể xóa an toàn.")
                    }
                    paths.append("Games Data/" + name)
                }
            }
        }
        let journal = GameDeletionJournal(fileName: exactFileName(for: jarPath), cloneIDs: expectedClones,
                                          relativePaths: paths, legacyOwned: legacyOwned)
        guard deletionPathsValid(journal, group: gid) else { throw deletionError("Đường dẫn xóa không hợp lệ.") }
        let sources = try paths.map { try safeDeletionSource($0, documents: documents) }
        try fm.createDirectory(at: directory, withIntermediateDirectories: false)
        let manifest = directory.appendingPathComponent("manifest.json")
        do {
            try JSONEncoder().encode(journal).write(to: manifest, options: .atomic)
            for (i, source) in sources.enumerated() {
                try fm.moveItem(at: source, to: directory.appendingPathComponent("item-" + String(i)))
            }
            try Data().write(to: directory.appendingPathComponent("committed"), options: .atomic)
        } catch {
            let originalError = error
            do { try finishGameDeletion(directory, documents: documents) }
            catch { throw deletionError("Không thể phục hồi thao tác xóa. Dữ liệu tạm được giữ nguyên.") }
            throw originalError
        }
        do { try finishGameDeletion(directory, documents: documents) }
        catch { throw deletionError("Đã xóa game khỏi thư viện; dữ liệu tạm còn lại sẽ được dọn khi mở lại JarBox.") }
    }

    /// Never combine two colliding legacy saves or launch against the wrong
    /// legacy directory. A same-filesystem move preserves RMS bytes intact.
    /// Failure leaves the original untouched and stops launch, not a blank save.
    nonisolated static func prepareRoot(jarPath: String, documents: String,
                                        cloneID: UUID? = nil) throws -> String {
        // Clone startup must never migrate or fall back to the original RMS.
        if let cloneID {
            let clones = try registeredClones(jarPath: jarPath, documents: documents)
            guard clones.contains(where: { $0.id == cloneID }) else {
                throw NSError(domain: "JarBox.GameStorage", code: 9,
                    userInfo: [NSLocalizedDescriptionKey: "Không tìm thấy bản nhân đã đăng ký."])
            }
            let privateRoot = rootPath(jarPath: jarPath, documents: documents, cloneID: cloneID)
            var isDirectory: ObjCBool = false
            guard FileManager.default.fileExists(atPath: privateRoot, isDirectory: &isDirectory),
                  isDirectory.boolValue, !isSymbolicLink(privateRoot) else {
                throw NSError(domain: "JarBox.GameStorage", code: 10,
                    userInfo: [NSLocalizedDescriptionKey: "Save của bản nhân bị thiếu hoặc không an toàn."])
            }
            return privateRoot
        }
        let fm = FileManager.default
        let root = rootPath(jarPath: jarPath, documents: documents)
        if fm.fileExists(atPath: root) {
            var directory: ObjCBool = false
            guard fm.fileExists(atPath: root, isDirectory: &directory),
                  directory.boolValue, !isSymbolicLink(root) else {
                throw NSError(domain: "JarBox.GameStorage", code: 1,
                              userInfo: [NSLocalizedDescriptionKey: "Thư mục save không an toàn."])
            }
            return root
        }
        let base = (documents as NSString).appendingPathComponent("Games Data")
        try fm.createDirectory(atPath: base, withIntermediateDirectories: true)
        let legacyName = legacyId(for: jarPath)
        // Avoid accessing Games Data or its parent for unusual dot-only names.
        if legacyName != "." && legacyName != ".." && !legacyName.isEmpty {
            let legacy = (base as NSString).appendingPathComponent(legacyName)
            if fm.fileExists(atPath: legacy) {
                let owners = legacyOwners(jarPath: jarPath, documents: documents)
                guard owners.count == 1,
                      owners[0] == exactFileName(for: jarPath),
                      !isSymbolicLink(legacy) else {
                    throw NSError(domain: "JarBox.GameStorage", code: 2,
                                  userInfo: [NSLocalizedDescriptionKey:
                                    "Save cũ có thể thuộc nhiều JAR. Không tự di chuyển để tránh ghi đè."])
                }
                // Atomic rename on the same Documents volume: no partial copy,
                // no loss of legacy RMS state if the operation fails.
                try fm.moveItem(atPath: legacy, toPath: root)
                return root
            }
        }
        try fm.createDirectory(atPath: root, withIntermediateDirectories: false)
        return root
    }

    /// Reset only the selected instance's files, not its UUID, preferences
    /// or shared JAR. Keep an empty registered clone root for next startup.
    nonisolated static func clearInstanceData(jarPath: String, documents: String,
                                                cloneID: UUID?, unrelatedTokens: [UInt64] = []) throws {
        try requireMutationSafety(unrelatedTokens: unrelatedTokens)
        let root = try prepareRoot(jarPath: jarPath, documents: documents, cloneID: cloneID)
        let fm = FileManager.default
        let tomb = root + ".reset-" + UUID().uuidString
        try fm.moveItem(atPath: root, toPath: tomb)
        do {
            try fm.createDirectory(atPath: root, withIntermediateDirectories: false)
        } catch {
            try? fm.moveItem(atPath: tomb, toPath: root)
            throw error
        }
        try fm.removeItem(atPath: tomb)
    }

    /// Retain user settings from before install-ID migration only when the
    /// legacy sanitized JAR name has one unambiguous owner on disk.
    nonisolated static func migratePreferencesIfUnique(for path: String, documents: String) {
        cloneRegistryLock.lock()
        defer { cloneRegistryLock.unlock() }
        guard FileManager.default.fileExists(atPath: path),
              !deletionPending(jarPath: path, documents: documents) else { return }
        let old = legacyId(for: path)
        let new = installId(for: path)
        guard legacyOwners(jarPath: path, documents: documents) == [exactFileName(for: path)]
              else { return }
        let defaults = UserDefaults.standard
        let prefix = ["displayName_", "ss3d_", "resW_", "resH_", "fpsLimit_"]
        for key in prefix {
            if defaults.object(forKey: key + new) == nil,
               let value = defaults.object(forKey: key + old) {
                defaults.set(value, forKey: key + new)
            }
        }
    }

    // Reset only known metadata logs, once per root in this app process.
    // SESSION_START calls this before the Java worker opens the RMS logger.
    nonisolated static let auditRunStartMillis = Int64(Date().timeIntervalSince1970 * 1000)
    nonisolated private static let auditLock = NSLock()
    nonisolated(unsafe) private static var auditRoots = Set<String>()

    // Metadata only: never save RMS bodies, passwords or arbitrary game text.
    // Records are bounded and appended only on lifecycle/settings actions.
    nonisolated static func appendSettingEvent(jarPath: String, documents: String,
                                   event: String, value: String = "",
                                   cloneID: UUID? = nil) {
        let safeEvent = event.filter { $0.isASCII && ($0.isLetter || $0 == "_") }
        guard !safeEvent.isEmpty else { return }
        do {
            let root = try prepareRoot(jarPath: jarPath, documents: documents,
                                       cloneID: cloneID)
            let logPath = (root as NSString).appendingPathComponent("settings-events.log")
            let fm = FileManager.default
            auditLock.lock()
            defer { auditLock.unlock() }
            if auditRoots.insert(root).inserted {
                for name in ["rms-events.log", "settings-events.log"] {
                    let old = (root as NSString).appendingPathComponent(name)
                    if fm.fileExists(atPath: old) { try? fm.removeItem(atPath: old) }
                }
            }
            if !fm.fileExists(atPath: logPath) {
                _ = fm.createFile(atPath: logPath, contents: nil)
            }
            let attributes = try fm.attributesOfItem(atPath: logPath)
            guard (attributes[.size] as? NSNumber)?.intValue ?? 0 < 128 * 1024
                else { return }
            let safeValue = value.filter { $0.isASCII && ($0.isNumber || $0 == "x" || $0 == "_") }
            let row = "\(Int64(Date().timeIntervalSince1970 * 1000))\tSETTINGS_\(safeEvent)\t\(safeValue)\n"
            guard let bytes = row.data(using: .utf8) else { return }
            let handle = try FileHandle(forWritingTo: URL(fileURLWithPath: logPath))
            defer { handle.closeFile() }
            handle.seekToEndOfFile()
            handle.write(bytes)
        } catch {
            // Optional diagnostics cannot alter user settings or game logic.
            NSLog("[JarBoxStorage] metadata audit unavailable: %@", error.localizedDescription)
        }
    }
}

// The parked library always uses portrait, even over an N-Gage game.
final class JarBoxLibraryNavigationController: UINavigationController {
    override var childForStatusBarHidden: UIViewController? { topViewController }
    override var supportedInterfaceOrientations: UIInterfaceOrientationMask { .portrait }
    override var preferredInterfaceOrientationForPresentation: UIInterfaceOrientation { .portrait }
}

// Shared native policy for every installed game, not a per-tab RAM quota.
enum JarBoxMemoryProtection {
    static func launchDenialMessage() -> String? {
        var bytes: UInt64 = 0
        guard jvm_bridge_memory_state(&bytes) != 0 else { return nil }
        return String(format: "RAM khả dụng: %.0f MB. Chưa đủ an toàn để mở thêm game. Hãy dừng bớt tab hoặc thử lại khi bộ nhớ phục hồi.",
                      Double(bytes) / 1_048_576)
    }

    static func statusText() -> String {
        var bytes: UInt64 = 0
        let state = jvm_bridge_memory_state(&bytes)
        if bytes == UInt64.max { return "RAM khả dụng: —" }
        let label = state == 2 ? "Nguy hiểm" : state == 1 ? "Cảnh báo" : "An toàn"
        return String(format: "RAM khả dụng: %.0f MB · %@", Double(bytes) / 1_048_576, label)
    }
}

// A status screen, not a background monitor. Sampling owns a timer only
// while the actual screen and scene are active.
// Shared profile metadata; selecting a profile does not alter live sockets.
struct JarBoxProxyProfile: Codable {
    let id: UUID
    var name: String
    var host: String
    var port: Int
    var kind: String
}

enum JarBoxProxyProfiles {
    private static let profilesKey = "jarbox.proxy.profiles.v1"
    private static let selectionKey = "jarbox.proxy.selections.v1"

    static func all() -> [JarBoxProxyProfile] {
        guard let data = UserDefaults.standard.data(forKey: profilesKey),
              let profiles = try? JSONDecoder().decode([JarBoxProxyProfile].self, from: data) else { return [] }
        return profiles
    }

    static func save(_ profiles: [JarBoxProxyProfile]) {
        guard let data = try? JSONEncoder().encode(profiles) else { return }
        UserDefaults.standard.set(data, forKey: profilesKey)
        let ids = Set(profiles.map { $0.id.uuidString })
        let selections = UserDefaults.standard.dictionary(forKey: selectionKey) as? [String: String] ?? [:]
        UserDefaults.standard.set(selections.filter { ids.contains($0.value) }, forKey: selectionKey)
    }

    static func tabKey(path: String, cloneID: UUID?) -> String {
        URL(fileURLWithPath: path).lastPathComponent + "|" + (cloneID?.uuidString ?? "original")
    }

    static func selection(for key: String) -> UUID? {
        let selections = UserDefaults.standard.dictionary(forKey: selectionKey) as? [String: String] ?? [:]
        guard let value = selections[key], let id = UUID(uuidString: value),
              all().contains(where: { $0.id == id }) else { return nil }
        return id
    }

    static func select(_ id: UUID?, for key: String) {
        if let id, !all().contains(where: { $0.id == id }) { return }
        var selections = UserDefaults.standard.dictionary(forKey: selectionKey) as? [String: String] ?? [:]
        selections[key] = id?.uuidString
        UserDefaults.standard.set(selections, forKey: selectionKey)
    }
}

final class JarBoxProxySettingsController: UITableViewController {
    private var profiles: [JarBoxProxyProfile] = []

    override func viewDidLoad() {
        super.viewDidLoad()
        title = "Proxy"
        navigationItem.leftBarButtonItem = UIBarButtonItem(title: "Đóng", style: .done, target: self, action: #selector(close))
        navigationItem.rightBarButtonItem = UIBarButtonItem(barButtonSystemItem: .add, target: self, action: #selector(addProfile))
        reloadProfiles()
    }

    private func reloadProfiles() {
        profiles = JarBoxProxyProfiles.all()
        tableView.reloadData()
    }

    @objc private func close() { dismiss(animated: true) }
    @objc private func addProfile() { editProfile(nil) }

    override func numberOfSections(in tableView: UITableView) -> Int { 1 }
    override func tableView(_ tableView: UITableView, numberOfRowsInSection section: Int) -> Int { profiles.count }
    override func tableView(_ tableView: UITableView, titleForFooterInSection section: Int) -> String? {
        "Tạo profile rồi chọn trong menu game. Hiện chỉ lưu cấu hình, chưa chuyển lưu lượng qua proxy."
    }
    override func tableView(_ tableView: UITableView, cellForRowAt indexPath: IndexPath) -> UITableViewCell {
        let profile = profiles[indexPath.row]
        let cell = UITableViewCell(style: .subtitle, reuseIdentifier: nil)
        cell.textLabel?.text = profile.name
        cell.detailTextLabel?.text = "\(profile.kind) · \(profile.host):\(profile.port)"
        cell.accessoryType = .disclosureIndicator
        return cell
    }
    override func tableView(_ tableView: UITableView, didSelectRowAt indexPath: IndexPath) {
        tableView.deselectRow(at: indexPath, animated: true)
        editProfile(profiles[indexPath.row])
    }
    override func tableView(_ tableView: UITableView, commit editingStyle: UITableViewCell.EditingStyle, forRowAt indexPath: IndexPath) {
        guard editingStyle == .delete else { return }
        let id = profiles[indexPath.row].id
        JarBoxProxyProfiles.save(JarBoxProxyProfiles.all().filter { $0.id != id })
        reloadProfiles()
    }

    private func editProfile(_ previous: JarBoxProxyProfile?) {
        let alert = UIAlertController(title: previous == nil ? "Thêm profile" : "Sửa profile",
                                      message: "Loại: HTTP hoặc SOCKS5", preferredStyle: .alert)
        alert.addTextField { $0.placeholder = "Tên"; $0.text = previous?.name }
        alert.addTextField { $0.placeholder = "Host"; $0.text = previous?.host; $0.autocapitalizationType = .none; $0.autocorrectionType = .no }
        alert.addTextField { $0.placeholder = "Port"; $0.text = previous.map { String($0.port) }; $0.keyboardType = .numberPad }
        alert.addTextField { $0.placeholder = "HTTP / SOCKS5"; $0.text = previous?.kind ?? "SOCKS5"; $0.autocapitalizationType = .allCharacters }
        alert.addAction(UIAlertAction(title: "Hủy", style: .cancel))
        alert.addAction(UIAlertAction(title: "Lưu", style: .default) { [weak self, weak alert] _ in
            guard let self, let fields = alert?.textFields, fields.count == 4 else { return }
            let values = fields.map { ($0.text ?? "").trimmingCharacters(in: .whitespacesAndNewlines) }
            let kind = values[3].uppercased()
            guard !values[0].isEmpty, !values[1].isEmpty,
                  values[1].rangeOfCharacter(from: .whitespacesAndNewlines) == nil,
                  let port = Int(values[2]), (1...65535).contains(port),
                  ["HTTP", "SOCKS5"].contains(kind) else {
                let error = UIAlertController(title: "Profile không hợp lệ", message: "Kiểm tra tên, host, port 1–65535 và loại proxy.", preferredStyle: .alert)
                error.addAction(UIAlertAction(title: "OK", style: .default))
                self.present(error, animated: true)
                return
            }
            let profile = JarBoxProxyProfile(id: previous?.id ?? UUID(), name: values[0], host: values[1], port: port, kind: kind)
            var updated = JarBoxProxyProfiles.all()
            if let index = updated.firstIndex(where: { $0.id == profile.id }) { updated[index] = profile }
            else { updated.append(profile) }
            JarBoxProxyProfiles.save(updated)
            self.reloadProfiles()
        })
        present(alert, animated: true)
    }
}

final class JarBoxStatusController: UIViewController {
    var readRAM: (() -> String)?
    var readTabCount: (() -> Int)?
    private let cpuLabel = UILabel()
    private let ramLabel = UILabel()
    private let ramAvailableLabel = UILabel()
    private let thermalLabel = UILabel()
    private let tabsLabel = UILabel()
    private let refreshButton = UIButton(type: .system)
    private var timer: Timer?
    private var generation: UInt64 = 0
    private var visible = false

    override func viewDidLoad() {
        super.viewDidLoad()
        title = "Trạng thái"
        view.backgroundColor = .systemGroupedBackground
        navigationItem.rightBarButtonItem = UIBarButtonItem(title: "Đóng", style: .done,
            target: self, action: #selector(close))
        let stack = UIStackView(arrangedSubviews: [cpuLabel, ramLabel, ramAvailableLabel, thermalLabel, tabsLabel, refreshButton])
        stack.axis = .vertical
        stack.spacing = 18
        stack.translatesAutoresizingMaskIntoConstraints = false
        for label in [cpuLabel, ramLabel, ramAvailableLabel, thermalLabel, tabsLabel] {
            label.font = .monospacedDigitSystemFont(ofSize: 17, weight: .regular)
            label.numberOfLines = 0
            label.textColor = .label
        }
        refreshButton.setTitle("Làm mới", for: .normal)
        refreshButton.addTarget(self, action: #selector(startSampling), for: .touchUpInside)
        view.addSubview(stack)
        NSLayoutConstraint.activate([
            stack.topAnchor.constraint(equalTo: view.safeAreaLayoutGuide.topAnchor, constant: 28),
            stack.leadingAnchor.constraint(equalTo: view.layoutMarginsGuide.leadingAnchor),
            stack.trailingAnchor.constraint(equalTo: view.layoutMarginsGuide.trailingAnchor)
        ])
    }

    override func viewDidAppear(_ animated: Bool) {
        super.viewDidAppear(animated)
        visible = true
        let center = NotificationCenter.default
        center.addObserver(self, selector: #selector(startSampling), name: UIApplication.didBecomeActiveNotification, object: nil)
        center.addObserver(self, selector: #selector(stopSampling), name: UIApplication.willResignActiveNotification, object: nil)
        center.addObserver(self, selector: #selector(stopSampling), name: UIApplication.didEnterBackgroundNotification, object: nil)
        center.addObserver(self, selector: #selector(sceneActivated(_:)), name: UIScene.didActivateNotification, object: nil)
        center.addObserver(self, selector: #selector(sceneDeactivated(_:)), name: UIScene.willDeactivateNotification, object: nil)
        center.addObserver(self, selector: #selector(sceneDeactivated(_:)), name: UIScene.didDisconnectNotification, object: nil)
        startSampling()
    }

    override func viewWillDisappear(_ animated: Bool) {
        super.viewWillDisappear(animated)
        visible = false
        stopSampling()
        NotificationCenter.default.removeObserver(self)
    }

    @objc private func close() { dismiss(animated: true) }
    @objc private func sceneActivated(_ note: Notification) {
        guard let scene = note.object as? UIScene, scene === view.window?.windowScene else { return }
        startSampling()
    }
    @objc private func sceneDeactivated(_ note: Notification) {
        guard let scene = note.object as? UIScene, scene === view.window?.windowScene else { return }
        stopSampling()
    }

    @objc private func startSampling() {
        guard visible, timer == nil, viewIfLoaded?.window?.windowScene?.activationState == .foregroundActive else { return }
        refreshStatus()
        let started = ProcessInfo.processInfo.systemUptime
        let cpu = treo_process_cpu_seconds()
        cpuLabel.text = "CPU App: đang đo…"
        refreshButton.isEnabled = false
        generation &+= 1
        let current = generation
        let next = Timer(timeInterval: 1, repeats: false) { [weak self] _ in
            Task { @MainActor [weak self] in
                guard let self, self.generation == current, self.timer != nil else { return }
                guard self.visible, self.viewIfLoaded?.window?.windowScene?.activationState == .foregroundActive else {
                    self.stopSampling(); return
                }
                let elapsed = ProcessInfo.processInfo.systemUptime - started
                let end = treo_process_cpu_seconds()
                self.cpuLabel.text = elapsed > 0 && cpu.isFinite && cpu >= 0 && end.isFinite && end >= cpu ?
                    String(format: "CPU App: %.1f%%", 100 * (end - cpu) / elapsed) : "CPU App: —"
                self.refreshStatus()
                self.stopSampling()
            }
        }
        next.tolerance = 0.05
        timer = next
        RunLoop.main.add(next, forMode: .common)
    }

    @objc private func stopSampling() {
        generation &+= 1
        timer?.invalidate()
        timer = nil
        refreshButton.isEnabled = true
    }

    private func refreshStatus() {
        ramLabel.text = readRAM?() ?? "RAM App: —"
        ramAvailableLabel.text = JarBoxMemoryProtection.statusText()
        let thermal: String
        switch ProcessInfo.processInfo.thermalState {
        case .nominal: thermal = "Bình thường"
        case .fair: thermal = "Tăng nhẹ"
        case .serious: thermal = "Cao"
        case .critical: thermal = "Rất cao"
        @unknown default: thermal = "Không xác định"
        }
        thermalLabel.text = "Nhiệt độ: " + thermal
        tabsLabel.text = "Tab đang chạy: " + String(readTabCount?() ?? 0)
    }
}

class AppsListViewController: UIViewController,
                      UICollectionViewDataSource,
                      UICollectionViewDelegate,
                      UIDocumentPickerDelegate {

    private var springboardCollectionView: UICollectionView!
    private let emptyStateLabel = UILabel()
    private var lastLayoutWidth: CGFloat = 0
    private weak var animatedBackground: AnimatedBackgroundView?
    private var springboardVisible = false
    private var gamePresentationInFlight = false
    private var gameTabTransitionCover: UIView?
    private var pendingManagedGameRefresh = false

    override var prefersStatusBarHidden: Bool {
        gameTabTransitionCover != nil || gamePresentationInFlight
    }

    private func updateGameHandoffStatusBar() {
        UIView.performWithoutAnimation {
            setNeedsStatusBarAppearanceUpdate()
            navigationController?.setNeedsStatusBarAppearanceUpdate()
        }
    }

    // A parked game's retirement changes the model immediately. Do not
    // rebuild collection cells under a full-screen game or transition cover.
    private func requestManagedGameRefresh() {
        pendingManagedGameRefresh = true
        flushManagedGameRefreshIfVisible()
    }

    private func flushManagedGameRefreshIfVisible() {
        guard pendingManagedGameRefresh, springboardVisible,
              gameTabTransitionCover == nil, !gamePresentationInFlight,
              presentedViewController == nil else { return }
        pendingManagedGameRefresh = false
        updateStuckSessionButton()
        springboardCollectionView.reloadData()
    }
    // Presentation preferences belong to the installed JAR, not its JVMs.
    // No persisted clone state, polling, or references to native owners.
    private var gameTabScrollOffsets: [String: CGFloat] = [:]
    private var gamePadModes: [String: GameViewController.PadMode] = [:]

    func sharedTabScrollOffset(for path: String) -> CGFloat? {
        gameTabScrollOffsets[path]
    }
    func rememberTabScrollOffset(_ x: CGFloat, for path: String) {
        guard x.isFinite else { return }
        gameTabScrollOffsets[path] = max(0, x)
    }
    func sharedPadMode(for path: String) -> GameViewController.PadMode {
        gamePadModes[path] ?? .directions
    }
    func rememberPadMode(_ mode: GameViewController.PadMode, for path: String) {
        gamePadModes[path] = mode
    }
    private var pendingTabMutation: UUID?
    private var foregroundTabDeletion: (ticket: UUID, path: String, id: UUID, token: UInt64)?
    private var pendingMutationNotice: String?
    private var contextMenuVisible = false
    private var importBarButton: UIBarButtonItem?
    private var jarBoxMenuButton: UIBarButtonItem?
    // Set only for a library presented over its *own* live GameViewController.
    // A weak reference plus the native session token prevents stale UI controls
    // from treating a subsequent game as this session.
    weak var parkedGameController: GameViewController?

    // Root library owns the controllers of all admitted tabs. UIKit modal
    // presentation is only the visible surface, never the lifetime owner.
    // Keep STARTING/STOPPING controllers until their native tokens retire.
    private var managedGames: [GameViewController] = []
    private var retainedGames: [GameViewController] {
        if let parked = parkedGameController,
           !managedGames.contains(where: { $0 === parked }) {
            return managedGames + [parked]
        }
        return managedGames
    }

    private func gameForTab(_ path: String, cloneID: UUID?) -> GameViewController? {
        retainedGames.first { $0.ownsLiveInstance(for: path, cloneID: cloneID) }
    }

    private func hasNativeGame(for path: String) -> Bool {
        retainedGames.contains { $0.holdsNativeGameSession(for: path) }
    }

    private func hasRunningGame(for path: String) -> Bool {
        retainedGames.contains { $0.ownsLiveGameSession(for: path) }
    }

    private var liveGames: [GameViewController] {
        retainedGames.filter { $0.ownsLiveGameSession() }
    }

    func managedGameDidPark(_ game: GameViewController) {
        guard managedGames.contains(where: { $0 === game }) else { return }
        // An in-game tab handoff does not change the JAR's running badge.
        // Refresh on ordinary Back or on a failed handoff to the library.
        guard gameTabTransitionCover == nil else { return }
        updateStuckSessionButton()
        springboardCollectionView.reloadData()
    }

    func managedGameDidRequestStop(_ game: GameViewController) {
        guard retainedGames.contains(where: { $0 === game }) else { return }
        JarBoxStatusNotification.refreshIfBackground(library: self)
        // Update the running badge now if the library is visible; otherwise
        // flush once when it next becomes visible.
        requestManagedGameRefresh()
    }

    func managedGameDidEnd(_ game: GameViewController) {
        // A failed/stuck cleanup must retain the controller as long as the
        // exact native token still occupies a slot.
        guard !game.holdsNativeGameSession() else {
            requestManagedGameRefresh()
            return
        }
        // Worker completion and dismissEndedGame can report the same owner.
        guard managedGames.contains(where: { $0 === game }) else { return }
        managedGames.removeAll { $0 === game }
        JarBoxStatusNotification.refreshIfBackground(library: self)
        requestManagedGameRefresh()
        if let visibleGame = presentedViewController as? GameViewController,
           visibleGame !== game {
            visibleGame.gameTabStateDidChange()
        }
    }

    private var canPresentGame: Bool {
        !gamePresentationInFlight && presentedViewController == nil &&
        viewIfLoaded?.window != nil && !isBeingDismissed && pendingTabMutation == nil
    }

    // Cover only the library during UIKit's dismiss/present handoff.
    // Retain one transient snapshot of the outgoing game view instead of
    // flashing a black interstitial. Never use it as a live game frame,
    // never persist it, and release it when presentation completes.
    func beginGameTabTransition(from source: UIView?) {
        guard gameTabTransitionCover == nil else { return }
        setSpringboardMotion(false, reason: "tab handoff")
        let container = navigationController?.view ?? view!
        let cover = UIView()
        cover.backgroundColor = .black
        cover.isOpaque = true
        cover.accessibilityViewIsModal = true
        // A transient full-container cover needs no constraint graph or
        // synchronous layout of the hidden library during every handoff.
        cover.frame = container.bounds
        cover.autoresizingMask = [.flexibleWidth, .flexibleHeight]
        container.addSubview(cover)
        if let source, source.window != nil,
           let snapshot = source.snapshotView(afterScreenUpdates: false) {
            snapshot.frame = cover.bounds
            snapshot.autoresizingMask = [.flexibleWidth, .flexibleHeight]
            snapshot.isUserInteractionEnabled = false
            snapshot.accessibilityElementsHidden = true
            cover.addSubview(snapshot)
        }
        gameTabTransitionCover = cover
        updateGameHandoffStatusBar()
    }

    func finishGameTabTransitionIfIdle() {
        guard !gamePresentationInFlight else { return }
        let cover = gameTabTransitionCover
        gameTabTransitionCover = nil
        cover?.removeFromSuperview()
        updateGameHandoffStatusBar()
        guard cover != nil else {
            flushManagedGameRefreshIfVisible()
            return
        }
        let visible = springboardVisible && presentedViewController == nil &&
            viewIfLoaded?.window?.windowScene?.activationState == .foregroundActive
        // A failed handoff returns to the library. Refresh only there;
        // normal A -> B navigation need not rebuild hidden library cells.
        if presentedViewController == nil {
            requestManagedGameRefresh()
        }
        setSpringboardMotion(visible, reason: "tab handoff complete")
    }

    private func presentGame(_ game: GameViewController, reason: String) {
        guard canPresentGame else { return }
        gamePresentationInFlight = true
        // The incoming game also hides the bar. No unowned status-bar
        // interval between the library cover and its full-screen presentation.
        updateGameHandoffStatusBar()
        setSpringboardMotion(false, reason: reason)
        present(game, animated: false) { [weak self] in
            self?.gamePresentationInFlight = false
            self?.finishGameTabTransitionIfIdle()
        }
    }

    func resumeManagedGame(_ game: GameViewController) {
        guard canPresentGame, viewIfLoaded?.window?.windowScene?.activationState == .foregroundActive,
              managedGames.contains(where: { $0 === game }),
              game.ownsLiveGameSession(),
              jvm_bridge_visible_session_token() == 0 else { return }
        presentGame(game, reason: "resume retained game")
    }

    // All registered tabs, including stopped ones. Native ownership remains
    // with the existing GameVC and token, never with a UI button.
    // Position is derived from the ordered registry; UUID and save paths
    // never change when a new tab is inserted or an old one is removed.
    private func displayTabs(_ clones: [JarBoxGameStorage.CloneRecord]) -> [(id: UUID?, title: String)] {
        [(nil, "1 Gốc")] + clones.enumerated().map { index, clone in
            let legacy = clone.label.hasPrefix("Tab ") && Int(clone.label.dropFirst(4)) != nil
            let name = legacy ? "Tab" : clone.label
            return (Optional(clone.id), String(index + 2) + " " + name)
        }
    }

    private func registeredTabs(for app: AppInfo) throws -> [(id: UUID?, title: String)] {
        let clones = try JarBoxGameStorage.registeredClones(
            jarPath: app.path, documents: Self.documentsDirectory)
        return displayTabs(clones)
    }

    func gameTabItems(for game: GameViewController) -> [(id: UUID?, title: String, running: Bool)] {
        guard let app = apps.first(where: { $0.path == game.jarPath }),
              let tabs = try? registeredTabs(for: app) else {
            return [(game.cloneID, game.appName, true)]
        }
        return tabs.map { tab in
            (tab.id, tab.title, gameForTab(app.path, cloneID: tab.id) != nil)
        }
    }

    func rememberExitedGameTab(_ game: GameViewController) {
        guard managedGames.contains(where: { $0 === game }),
              game.parkedSessionToken != nil else { return }
        JarBoxGameStorage.rememberLastTab(jarPath: game.jarPath, cloneID: game.cloneID)
    }

    // Only a foreground dismissal completion calls this. Hidden worker
    // exits must never steal focus from the tab the user is playing.
    func openNextRunningTabAfterExit(path: String, closing: UUID?) {
        if let deletion = foregroundTabDeletion, deletion.path == path, deletion.id == closing {
            completeForegroundTabDeletion(deletion)
            return
        }
        guard canPresentGame, jvm_bridge_visible_session_token() == 0,
              let app = apps.first(where: { $0.path == path }) else { return }
        do {
            let tabs = try registeredTabs(for: app)
            let running = Set(tabs.filter {
                gameForTab(path, cloneID: $0.id)?.parkedSessionToken != nil
            }.map { $0.id })
            guard let index = JarBoxGameStorage.nextRunningTabIndex(
                ordered: tabs.map { $0.id }, closing: closing, running: running),
                  let game = gameForTab(path, cloneID: tabs[index].id),
                  game.parkedSessionToken != nil else {
                // No surviving tab: future icon taps start the original.
                if running.isEmpty { JarBoxGameStorage.rememberLastTab(jarPath: path, cloneID: nil) }
                return
            }
            game.resumeParkedGame()
        } catch { presentSaveOperationError(error) }
    }

    func validateGameTabSwitch(_ source: GameViewController, target: UUID?) throws {
        guard pendingTabMutation == nil, presentedViewController === source,
              source.ownsVisibleGameSession(),
              let app = apps.first(where: { $0.path == source.jarPath }),
              try registeredTabs(for: app).contains(where: { $0.id == target }) else {
            throw mutationError("Tab hoặc phiên game đã thay đổi.")
        }
        if let game = gameForTab(app.path, cloneID: target), game.parkedSessionToken != nil {
            return
        }
        guard !retainedGames.contains(where: { $0.holdsNativeInstance(for: app.path, cloneID: target) }) else {
            throw mutationError("Tab này vẫn đang khởi động hoặc đang dừng.")
        }
        try requireNewTabSlot(for: app)
    }

    private func memoryLaunchDenial() -> String? {
        guard JarBoxMemoryProtection.launchDenialMessage() != nil else { return nil }
        _ = j2me_render_trim_memory_cache()
        restoreRetainedGamesForMemoryPressure()
        // Re-sample after trimming; never grant admission using old headroom.
        return JarBoxMemoryProtection.launchDenialMessage()
    }

    private func requireNewTabSlot(for app: AppInfo) throws {
        if let reason = memoryLaunchDenial() {
            throw mutationError(reason)
        }
        guard jvm_bridge_active_session_count() < jvm_bridge_supported_concurrent_sessions(),
              app.path.withCString({ jvm_bridge_3d_conflict_for_jar($0) }) == 0 else {
            throw mutationError("Không thể mở thêm tab. Đã hết slot JVM hoặc game phải chạy riêng.")
        }
    }

    // Creating a registered tab does not reserve a JVM or change focus.
    func createTabAtEnd(_ source: GameViewController) throws {
        guard pendingTabMutation == nil, presentedViewController === source,
              source.ownsVisibleGameSession(),
              let app = apps.first(where: { $0.path == source.jarPath }) else {
            throw mutationError("Phiên game đã thay đổi.")
        }
        let tabs = try registeredTabs(for: app)
        guard tabs.count < JarBoxGameStorage.maxTotalTabs else {
            throw JarBoxGameStorage.tabQuantityError(maximum: 0)
        }
        _ = try JarBoxGameStorage.createDefaultClones(jarPath: app.path,
            documents: Self.documentsDirectory, count: 1)
        updateRegisteredCloneCount(for: app.path, count: tabs.count)
    }

    var tabMutationInProgress: Bool { pendingTabMutation != nil }

    func setRole(_ role: String?, for source: GameViewController, target: UUID?) {
        guard pendingTabMutation == nil, presentedViewController === source,
              source.ownsVisibleGameSession(),
              let app = apps.first(where: { $0.path == source.jarPath }),
              let tabs = try? registeredTabs(for: app), tabs.contains(where: { $0.id == target }),
              gameForTab(app.path, cloneID: target) != nil else { return }
        JarBoxGameStorage.setTabRole(role, jarPath: app.path, cloneID: target)
        source.gameTabStateDidChange()
    }

    func tabDeletionToken(for source: GameViewController, target: UUID) -> UInt64? {
        mutationOwners(path: source.jarPath, ids: [target]).first?.token
    }

    func deleteTabFromVisible(_ source: GameViewController, target: UUID,
                              expectedSource: UInt64, expectedTarget: UInt64?,
                              rightmost: Bool) throws {
        guard pendingTabMutation == nil, presentedViewController === source,
              source.ownsVisibleGameSession(), source.nativeSessionToken == expectedSource,
              let app = apps.first(where: { $0.path == source.jarPath }) else {
            throw mutationError("Phiên game đã thay đổi.")
        }
        let tabs = try registeredTabs(for: app)
        guard tabs.count > 1, tabs.contains(where: { $0.id == target }),
              !rightmost || tabs.last?.id == target else {
            throw mutationError("Danh sách tab đã thay đổi. Hãy chọn lại.")
        }
        let owners = mutationOwners(path: app.path, ids: [target])
        guard owners.count <= 1, owners.first?.token == expectedTarget else {
            throw mutationError("Phiên cần xóa đã thay đổi. Hãy xác nhận lại.")
        }
        if source.cloneID == target {
            try armForegroundTabDeletion(source, expectedToken: expectedSource)
            source.stopForConfirmedDeletion()
            return
        }
        try JarBoxGameStorage.requireMutationSafety(unrelatedTokens: retainedGames.compactMap { $0.nativeSessionToken })
        let ticket = UUID()
        pendingTabMutation = ticket
        source.gameTabStateDidChange()
        if let owner = owners.first, jvm_bridge_session_is_active_for_token(owner.token) != 0,
           !owner.game.requestStopForTabMutation(expectedToken: owner.token),
           jvm_bridge_session_is_active_for_token(owner.token) != 0 {
            finishTabMutation(ticket)
            source.gameTabStateDidChange()
            throw mutationError("Không thể dừng tab cần xóa. Dữ liệu vẫn nguyên vẹn.")
        }
        Task { @MainActor [weak self, weak source] in
            guard let self else { return }
            defer { self.finishTabMutation(ticket); source?.gameTabStateDidChange() }
            do {
                let deadline = ProcessInfo.processInfo.systemUptime + 20
                while let token = expectedTarget, jvm_bridge_session_is_active_for_token(token) != 0 {
                    guard self.pendingTabMutation == ticket,
                          ProcessInfo.processInfo.systemUptime < deadline else {
                        throw self.mutationError("Chưa dừng được tab. Chưa xóa dữ liệu.")
                    }
                    try await Task.sleep(nanoseconds: 150_000_000)
                }
                guard self.pendingTabMutation == ticket,
                      self.mutationOwners(path: app.path, ids: [target]).isEmpty,
                      let source, self.presentedViewController === source,
                      source.nativeSessionToken == expectedSource, source.ownsVisibleGameSession(),
                      source.viewIfLoaded?.window?.windowScene?.activationState == .foregroundActive else {
                    throw self.mutationError("Phiên đã thay đổi. Chưa xóa dữ liệu.")
                }
                let current = try self.registeredTabs(for: app)
                guard current.contains(where: { $0.id == target }),
                      !rightmost || current.last?.id == target else {
                    throw self.mutationError("Danh sách tab đã thay đổi.")
                }
                try JarBoxGameStorage.removeClones(jarPath: app.path, documents: Self.documentsDirectory,
                    cloneIDs: [target], unrelatedTokens: self.retainedGames.compactMap { $0.nativeSessionToken })
                self.updateRegisteredCloneCount(for: app.path, count: current.count - 2)
            } catch {
                self.scanApps()
                if let source, source.viewIfLoaded?.window?.windowScene?.activationState == .foregroundActive,
                   self.presentedViewController === source { source.showTabOperationError(error) }
                else { self.pendingMutationNotice = error.localizedDescription }
            }
        }
    }

    // Deletion is armed only by explicit confirmation in the visible game.
    // The worker completion retires the token before any disk mutation.
    func armForegroundTabDeletion(_ source: GameViewController, expectedToken: UInt64) throws {
        guard pendingTabMutation == nil, presentedViewController === source,
              source.ownsVisibleGameSession(), source.nativeSessionToken == expectedToken,
              let id = source.cloneID,
              let app = apps.first(where: { $0.path == source.jarPath }) else {
            throw mutationError("Tab gốc không thể xóa hoặc phiên đã thay đổi.")
        }
        let tabs = try registeredTabs(for: app)
        guard tabs.count > 1, tabs.contains(where: { $0.id == id }) else {
            throw mutationError("Không thể xóa tab cuối cùng.")
        }
        try JarBoxGameStorage.requireMutationSafety(unrelatedTokens: retainedGames.compactMap { $0.nativeSessionToken })
        let ticket = UUID()
        pendingTabMutation = ticket
        foregroundTabDeletion = (ticket, app.path, id, expectedToken)
        springboardCollectionView.isUserInteractionEnabled = false
        importBarButton?.isEnabled = false
        jarBoxMenuButton?.isEnabled = false
    }

    private func completeForegroundTabDeletion(_ deletion: (ticket: UUID, path: String, id: UUID, token: UInt64)) {
        guard pendingTabMutation == deletion.ticket else { return }
        foregroundTabDeletion = nil
        do {
            guard jvm_bridge_session_is_active_for_token(deletion.token) == 0,
                  mutationOwners(path: deletion.path, ids: [deletion.id]).isEmpty,
                  let app = apps.first(where: { $0.path == deletion.path }) else {
                throw mutationError("Phiên chưa dừng hẳn. Chưa xóa dữ liệu.")
            }
            let tabs = try registeredTabs(for: app)
            let running = Set(tabs.filter {
                gameForTab(app.path, cloneID: $0.id)?.parkedSessionToken != nil
            }.map { $0.id })
            let index = JarBoxGameStorage.deletionNeighborIndex(
                ordered: tabs.map { $0.id }, deleting: deletion.id, running: running)
            let target = index.map { tabs[$0] }
            let unrelated = retainedGames.compactMap { $0.nativeSessionToken }
            try JarBoxGameStorage.removeClones(jarPath: app.path, documents: Self.documentsDirectory,
                                               cloneIDs: [deletion.id], unrelatedTokens: unrelated)
            updateRegisteredCloneCount(for: app.path, count: tabs.count - 2)
            finishTabMutation(deletion.ticket)
            let updated = try registeredTabs(for: app)
            guard let target, let next = updated.first(where: { $0.id == target.id }),
                  gameForTab(app.path, cloneID: next.id)?.parkedSessionToken != nil else {
                JarBoxGameStorage.rememberLastTab(jarPath: app.path, cloneID: nil)
                return
            }
            guard viewIfLoaded?.window?.windowScene?.activationState == .foregroundActive else {
                JarBoxGameStorage.rememberLastTab(jarPath: app.path, cloneID: next.id)
                return
            }
            launchGameTab(app, cloneID: next.id,
                          tabTitle: next.id == nil ? app.name : app.name + " · " + next.title)
        } catch {
            finishTabMutation(deletion.ticket)
            scanApps()
            presentSaveOperationError(error)
        }
    }

    func openGameTabAfterPark(_ source: GameViewController, cloneID: UUID?) {
        guard canPresentGame, viewIfLoaded?.window?.windowScene?.activationState == .foregroundActive,
              managedGames.contains(where: { $0 === source }),
              source.parkedSessionToken != nil, source.cloneID != cloneID,
              let app = apps.first(where: { $0.path == source.jarPath }) else { return }
        do {
            let tabs = try registeredTabs(for: app)
            guard let target = tabs.first(where: { $0.id == cloneID }) else { return }
            launchGameTab(app, cloneID: target.id,
                          tabTitle: target.id == nil ? app.name : app.name + " · " + target.title)
        } catch {
            presentSaveOperationError(error)
        }
    }

    private func stopMenu(for app: AppInfo, tabs: [(id: UUID?, title: String)]) -> UIMenuElement {
        let snapshots = tabs.compactMap { tab -> (title: String, game: GameViewController?, token: UInt64?)? in
            guard let game = gameForTab(app.path, cloneID: tab.id),
                  let token = game.parkedSessionToken else { return nil }
            return (tab.title, game, token)
        }
        func action(_ title: String, _ targets: [(title: String, game: GameViewController?, token: UInt64?)]) -> UIAction {
            let available = targets.contains { $0.token != nil }
            return UIAction(title: title, image: UIImage(systemName: "stop.fill"),
                            attributes: available ? .destructive : [.destructive, .disabled]) { [weak self] _ in
                guard let self, self.pendingTabMutation == nil else { return }
                for target in targets {
                    guard let game = target.game, let token = target.token,
                          self.retainedGames.contains(where: { $0 === game }),
                          game.parkedSessionToken == token else { continue }
                    game.stopParkedGame()
                }
                self.updateStuckSessionButton()
            }
        }
        if snapshots.count <= 1 { return action("Dừng", snapshots) }
        return UIMenu(title: "Dừng", image: UIImage(systemName: "stop.fill"),
                      children: [action("Tất cả", snapshots)] + snapshots.map { action($0.title, [$0]) })
    }

    private func clearDataMenu(for app: AppInfo, tabs: [(id: UUID?, title: String)]) -> UIMenuElement {
        func action(_ title: String, _ targets: [(id: UUID?, title: String)]) -> UIAction {
            UIAction(title: title, image: UIImage(systemName: "eraser"),
                     attributes: .destructive) { [weak self] _ in
                self?.confirmClearGameData(for: app, tabs: targets)
            }
        }
        if tabs.count == 1 { return action("Xóa dữ liệu", tabs) }
        return UIMenu(title: "Xóa dữ liệu", image: UIImage(systemName: "eraser"),
                      children: [action("Tất cả", tabs)] + tabs.map {
                          action(tabStatusTitle($0.title, path: app.path, cloneID: $0.id), [$0])
                      })
    }

    private func tabStatusTitle(_ title: String, path: String, cloneID: UUID?) -> String {
        if gameForTab(path, cloneID: cloneID) != nil { return title + " · Đang chạy" }
        if retainedGames.contains(where: { $0.holdsNativeInstance(for: path, cloneID: cloneID) }) {
            return title + " · Đang dừng"
        }
        return title
    }

    // Keep lifecycle diagnostics but do not restart any decorative work.
    func sceneActivityChanged(_ active: Bool) {
        guard springboardVisible else { return }
        setSpringboardMotion(active, reason: active ? "scene active" : "scene inactive")
    }

    private func setSpringboardMotion(_ enabled: Bool, reason: String) {
        animatedBackground?.setAnimationsActive(enabled && gameTabTransitionCover == nil, reason: reason)
    }

    /// Directory where imported JARs are stored
    private static var gamesDirectory: String {
        documentsDirectory + "/games"
    }

    override var preferredStatusBarStyle: UIStatusBarStyle { .lightContent }
    override var supportedInterfaceOrientations: UIInterfaceOrientationMask { .portrait }

    override func didReceiveMemoryWarning() {
        super.didReceiveMemoryWarning()
        restoreRetainedGamesForMemoryPressure()
    }

    private func restoreRetainedGamesForMemoryPressure() {
        // Parked controllers are retained offscreen. Forward this event to
        // each exact owner; do not depend on hidden views receiving it.
        for game in retainedGames {
            game.restoreSafeGCForMemoryPressure()
        }
    }

    private var lastMemoryNotice: TimeInterval?
    // AppDelegate receives the warning even when this library is hidden.
    // No forced stop, no destructive cleanup and no extra polling timer.
    func handleAppMemoryPressure() {
        restoreRetainedGamesForMemoryPressure()
        var bytes: UInt64 = 0
        let state = jvm_bridge_memory_state(&bytes)
        NSLog("[JarBoxMemory] warning headroom=%llu state=%d", bytes, state)
        guard springboardVisible, pendingTabMutation == nil, gameTabTransitionCover == nil, !gamePresentationInFlight, !contextMenuVisible,
              !isBeingDismissed, presentedViewController == nil,
              viewIfLoaded?.window?.windowScene?.activationState == .foregroundActive else { return }
        let now = ProcessInfo.processInfo.systemUptime
        if let last = lastMemoryNotice, now - last < 30 { return }
        lastMemoryNotice = now
        let alert = UIAlertController(title: state == 2 ? "RAM rất thấp" : "Cảnh báo bộ nhớ",
            message: "iOS đang thiếu bộ nhớ. JarBox tạm chặn mở game mới. Hãy dừng bớt tab nếu cần để tránh iOS đóng toàn bộ ứng dụng.",
            preferredStyle: .alert)
        alert.addAction(UIAlertAction(title: "OK", style: .cancel))
        present(alert, animated: true)
    }

    override func viewDidLoad() {
        super.viewDidLoad()
        view.backgroundColor = AnimatedBackgroundView.backgroundGray

        // Single opaque gray view; no raster or animation work
        let bg = AnimatedBackgroundView()
        animatedBackground = bg
        bg.translatesAutoresizingMaskIntoConstraints = false
        view.addSubview(bg)
        NSLayoutConstraint.activate([
            bg.topAnchor.constraint(equalTo: view.topAnchor),
            bg.leadingAnchor.constraint(equalTo: view.leadingAnchor),
            bg.trailingAnchor.constraint(equalTo: view.trailingAnchor),
            bg.bottomAnchor.constraint(equalTo: view.bottomAnchor),
        ])

        // "+" button — import JAR from Files
        let importButton = UIBarButtonItem(
            systemItem: .add, primaryAction: UIAction { [weak self] _ in
                self?.addAppTapped()
            })
        importBarButton = importButton
        let globalMenu = UIBarButtonItem(
            title: nil,
            image: UIImage(systemName: "ellipsis.circle"),
            primaryAction: nil,
            menu: nil)
        globalMenu.accessibilityLabel = "Menu tổng JarBox"
        jarBoxMenuButton = globalMenu
        updateStuckSessionButton()

        let layout = UICollectionViewFlowLayout()
        layout.scrollDirection = .vertical
        layout.minimumInteritemSpacing = 0
        layout.minimumLineSpacing = 10

        springboardCollectionView = UICollectionView(frame: .zero, collectionViewLayout: layout)
        springboardCollectionView.dataSource = self
        springboardCollectionView.delegate = self
        springboardCollectionView.backgroundColor = .clear
        springboardCollectionView.alwaysBounceVertical = true
        springboardCollectionView.showsVerticalScrollIndicator = false
        springboardCollectionView.register(SpringboardCell.self,
                                           forCellWithReuseIdentifier: SpringboardCell.reuseID)
        springboardCollectionView.contentInsetAdjustmentBehavior = .always
        springboardCollectionView.translatesAutoresizingMaskIntoConstraints = false
        view.addSubview(springboardCollectionView)

        NSLayoutConstraint.activate([
            springboardCollectionView.topAnchor.constraint(equalTo: view.topAnchor),
            springboardCollectionView.leadingAnchor.constraint(equalTo: view.leadingAnchor),
            springboardCollectionView.trailingAnchor.constraint(equalTo: view.trailingAnchor),
            springboardCollectionView.bottomAnchor.constraint(equalTo: view.bottomAnchor),
        ])

        // Empty state
        emptyStateLabel.text = "No Games Yet\nTap + to add a .jar file"
        emptyStateLabel.textColor = .secondaryLabel
        emptyStateLabel.font = .systemFont(ofSize: 17)
        emptyStateLabel.textAlignment = .center
        emptyStateLabel.numberOfLines = 0
        emptyStateLabel.isHidden = true
        emptyStateLabel.translatesAutoresizingMaskIntoConstraints = false
        view.addSubview(emptyStateLabel)
        NSLayoutConstraint.activate([
            emptyStateLabel.centerXAnchor.constraint(equalTo: view.centerXAnchor),
            emptyStateLabel.centerYAnchor.constraint(equalTo: view.centerYAnchor, constant: -40),
            emptyStateLabel.leadingAnchor.constraint(greaterThanOrEqualTo: view.leadingAnchor, constant: 40),
        ])

        // Ensure games directory exists
        try? FileManager.default.createDirectory(atPath: Self.gamesDirectory,
                                                  withIntermediateDirectories: true)
        do { try JarBoxGameStorage.recoverGameDeletions(documents: Self.documentsDirectory) }
        catch { pendingMutationNotice = error.localizedDescription }
        scanApps()
    }

    override func viewDidAppear(_ animated: Bool) {
        super.viewDidAppear(animated)
        springboardVisible = true
        let sceneActive = view.window?.windowScene?.activationState == .foregroundActive
        setSpringboardMotion(sceneActive, reason: sceneActive
                             ? "springboard visible and scene active"
                             : "springboard visible, waiting for active scene")
        NotificationCenter.default.addObserver(self, selector: #selector(appDidBecomeActive),
                                               name: UIApplication.didBecomeActiveNotification, object: nil)
        NotificationCenter.default.addObserver(self, selector: #selector(springboardThermalChanged),
                                               name: ProcessInfo.thermalStateDidChangeNotification, object: nil)
        if gameTabTransitionCover != nil { return }
        flushManagedGameRefreshIfVisible()
        logSpringboardEnergyState("library appeared")
        showPendingStatusNotification()
        updateStuckSessionButton()
        if let notice = pendingMutationNotice {
            pendingMutationNotice = nil
            presentSaveOperationError(mutationError(notice))
        }
    }

    override func viewWillDisappear(_ animated: Bool) {
        super.viewWillDisappear(animated)
        springboardVisible = false
        contextMenuVisible = false
        setSpringboardMotion(false, reason: "springboard disappearing")
    }

    override func viewDidDisappear(_ animated: Bool) {
        super.viewDidDisappear(animated)
        NotificationCenter.default.removeObserver(self, name: UIApplication.didBecomeActiveNotification, object: nil)
        NotificationCenter.default.removeObserver(self, name: ProcessInfo.thermalStateDidChangeNotification, object: nil)
    }

    @objc private func appDidBecomeActive() {
        scanApps()
        updateStuckSessionButton()
        logSpringboardEnergyState("app became active")
        showPendingStatusNotification()
        if let notice = pendingMutationNotice, presentedViewController == nil, springboardVisible {
            pendingMutationNotice = nil
            presentSaveOperationError(mutationError(notice))
        }
    }

    // Event-driven refresh only. Ordinary stop/resume actions do not occupy
    // the navigation bar; exceptional native recovery remains reachable.
    private func updateStuckSessionButton() {
        navigationItem.title = "Thư viện"
        navigationItem.leftBarButtonItem = nil
        navigationItem.rightBarButtonItems = [importBarButton, jarBoxMenuButton].compactMap { $0 }
        jarBoxMenuButton?.menu = makeLibraryMenu()
    }

    private func makeLibraryMenu() -> UIMenu {
        var actions: [UIMenuElement] = [
            UIAction(title: "Ẩn ứng dụng",
                     image: UIImage(systemName: "arrow.down.right.square")) { [weak self] _ in
                self?.hideApplication()
            },
            UIAction(title: "Trạng thái",
                     image: UIImage(systemName: "chart.bar.xaxis")) { [weak self] _ in
                self?.showJarBoxOverview()
            },
            UIAction(title: "Cài đặt", image: UIImage(systemName: "gearshape")) { [weak self] _ in
                self?.showJarBoxSettings()
            }
        ]
        if liveGames.isEmpty, jvm_bridge_session_is_active() != 0 {
            actions.append(UIAction(title: "Xử lý phiên kẹt",
                                    image: UIImage(systemName: "exclamationmark.triangle")) { [weak self] _ in
                self?.openStuckSessionRecovery()
            })
        }
        return UIMenu(title: "JarBox", children: actions)
    }

    private func hideApplication() {
        guard springboardVisible, canPresentGame, gameTabTransitionCover == nil else { return }
        // Sideload-only convenience; UIKit has no public Home action.
        // Never exit or stop a JVM to hide the app.
        let app = UIApplication.shared
        let selector = NSSelectorFromString("suspend")
        if app.responds(to: selector) {
            _ = app.perform(selector)
        } else {
            let alert = UIAlertController(title: "Ẩn ứng dụng",
                message: "Hãy vuốt về màn hình chính. Các game vẫn được giữ nguyên.",
                preferredStyle: .alert)
            alert.addAction(UIAlertAction(title: "OK", style: .default))
            present(alert, animated: true)
        }
    }

    func backgroundRunningSummary() -> (games: Int, tabs: Int) {
        let running = liveGames
        return (Set(running.map { $0.jarPath }).count, running.count)
    }

    func showPendingStatusNotification() {
        guard JarBoxStatusNotification.pendingDetails, springboardVisible,
              viewIfLoaded?.window?.windowScene?.activationState == .foregroundActive,
              canPresentGame, gameTabTransitionCover == nil else { return }
        JarBoxStatusNotification.pendingDetails = false
        showJarBoxOverview()
    }

    private func showJarBoxLog() {
        let reports = liveGames.map { $0.deepHeadlessReport() }
        let message = reports.isEmpty ? "Không có phiên game đang chạy." : reports.joined(separator: "\n\n")
        JarBoxBackgroundDiagnostics.showLog(from: self, current: message)
    }

    private func showJarBoxSettings() {
        guard pendingTabMutation == nil else { return }
        let picker = UIAlertController(title: "Cài đặt", message: nil, preferredStyle: .actionSheet)
        let proxy = UIAlertAction(title: "Proxy", style: .default) { [weak self] _ in
            guard let self else { return }
            let settings = JarBoxProxySettingsController(style: .insetGrouped)
            let nav = JarBoxLibraryNavigationController(rootViewController: settings)
            nav.modalPresentationStyle = .fullScreen
            self.present(nav, animated: true)
        }
        picker.addAction(proxy)
        picker.addAction(UIAlertAction(title: "Đóng", style: .cancel))
        if let popover = picker.popoverPresentationController {
            popover.barButtonItem = jarBoxMenuButton
        }
        present(picker, animated: true)
    }

    private func showAnotherGameBlocked(_ app: AppInfo) {
        let limit = jvm_bridge_supported_concurrent_sessions()
        let alert = UIAlertController(
            title: "Đã đạt giới hạn phiên JVM",
            message: "JarBox hiện cho phép tối đa " + String(limit) +
                " phiên đồng thời. Hãy giữ icon game đang chạy và chọn Dừng trước khi mở " +
                app.name + ".",
            preferredStyle: .alert)
        alert.addAction(UIAlertAction(title: "OK", style: .cancel))
        present(alert, animated: true)
    }

    @objc private func openStuckSessionRecovery() {
        guard liveGames.isEmpty, jvm_bridge_session_is_active() != 0 else {
            updateStuckSessionButton()
            return
        }
        let blockedToken = jvm_bridge_session_token()
        let alert = UIAlertController(
            title: "Phiên game cũ chưa dừng",
            message: "Bạn đã về thư viện nhưng JVM vẫn tồn tại (pha \(jvm_bridge_session_phase())). " +
                     "Hãy thử ngắt Java thread trước. Nếu không thể dừng, " +
                     "bạn có thể đóng JarBox để giải phóng toàn bộ tiến trình.",
            preferredStyle: .alert)
        alert.addAction(UIAlertAction(title: "Ngắt luồng Java", style: .default) { _ in
            let signalled = jvm_bridge_request_stop_for_token(blockedToken)
            DispatchQueue.global(qos: .userInitiated).async {
                let interrupted = signalled != 0
                    ? jvm_bridge_interrupt_active_threads_for_token(blockedToken) : 0
                NSLog("[JarBoxVM][Lifecycle] library_interrupt=%d", interrupted)
            }
        })
        alert.addAction(UIAlertAction(title: "Buộc đóng JarBox", style: .destructive) { [weak self] _ in
            self?.confirmLibraryEmergencyExit()
        })
        alert.addAction(UIAlertAction(title: "Đóng", style: .cancel))
        present(alert, animated: true)
    }

    private func confirmLibraryEmergencyExit() {
        guard jvm_bridge_session_is_active() != 0 else { return }
        let expectedToken = jvm_bridge_session_token()
        guard expectedToken != 0 else { return }
        let alert = UIAlertController(
            title: "Đóng toàn bộ JarBox?",
            message: "Dữ liệu game chưa lưu có thể mất. JarBox sẽ tắt hẳn " +
                     "để kết thúc mọi luồng JVM và socket. Bạn cần tự mở lại.",
            preferredStyle: .alert)
        alert.addAction(UIAlertAction(title: "Không", style: .cancel))
        alert.addAction(UIAlertAction(title: "Đóng JarBox ngay", style: .destructive) { _ in
            guard jvm_bridge_session_token() == expectedToken else { return }
            NSLog("[JarBoxVM][Lifecycle] library_process_exit_confirmed")
            Darwin.exit(0)
        })
        present(alert, animated: true)
    }

    @objc private func springboardThermalChanged() {
        logSpringboardEnergyState("thermal state changed")
    }

    func collectionView(_ collectionView: UICollectionView,
                        willDisplayContextMenu configuration: UIContextMenuConfiguration,
                        animator: UIContextMenuInteractionAnimating?) {
        contextMenuVisible = true
    }

    func collectionView(_ collectionView: UICollectionView,
                        willEndContextMenu configuration: UIContextMenuConfiguration,
                        animator: UIContextMenuInteractionAnimating?) {
        let finished: () -> Void = { [weak self] in
            self?.contextMenuVisible = false
        }
        if let animator { animator.addCompletion(finished) } else { finished() }
    }

    // mach task footprint includes the native and Java heaps of this process.
    // Read only during a requested status sample.
    private func jarBoxRAMText() -> String {
        var vm = task_vm_info_data_t()
        var count = mach_msg_type_number_t(MemoryLayout<task_vm_info_data_t>.size /
                                           MemoryLayout<integer_t>.size)
        let result = withUnsafeMutablePointer(to: &vm) { pointer in
            pointer.withMemoryRebound(to: integer_t.self, capacity: Int(count)) {
                task_info(mach_task_self_, task_flavor_t(TASK_VM_INFO), $0, &count)
            }
        }
        let total = ProcessInfo.processInfo.physicalMemory
        guard result == KERN_SUCCESS, total > 0, vm.phys_footprint > 0 else {
            return "RAM: Chưa có dữ liệu"
        }
        let bytes = Double(vm.phys_footprint)
        return String(format: "RAM: %.1f%% (%.0f MB)", 100 * bytes / Double(total),
                      bytes / 1_048_576)
    }

    private func showJarBoxOverview() {
        guard presentedViewController == nil, pendingTabMutation == nil,
              gameTabTransitionCover == nil else { return }
        let status = JarBoxStatusController()
        status.readRAM = { [weak self] in self?.jarBoxRAMText().replacingOccurrences(of: "RAM:", with: "RAM App:") ?? "RAM App: —" }
        status.readTabCount = { [weak self] in self?.liveGames.count ?? 0 }
        let nav = JarBoxLibraryNavigationController(rootViewController: status)
        nav.modalPresentationStyle = .fullScreen
        present(nav, animated: true)
    }

    private func logSpringboardEnergyState(_ reason: String) {
        guard springboardVisible else { return }
        // Event-based only. No timer, continuous sampling, GPU profiling, or
        // recurring work is introduced on the low-power library screen.
        let thermalName: String
        switch ProcessInfo.processInfo.thermalState {
        case .nominal: thermalName = "nominal"
        case .fair: thermalName = "fair"
        case .serious: thermalName = "serious"
        case .critical: thermalName = "critical"
        @unknown default: thermalName = "unknown"
        }
        NSLog("[JarBoxBG][Idle] %@ thermal=%@ brightness=%.2f idle_timer_disabled=%d jvm_phase=%d bg_animated=%d bg_animation_layers=%d",
              reason, thermalName, UIScreen.main.brightness,
              UIApplication.shared.isIdleTimerDisabled ? 1 : 0,
              jvm_bridge_session_phase(),
              AnimatedBackgroundView.springboardAnimating ? 1 : 0,
              animatedBackground?.activeAnimationLayers ?? -1)
    }

    override func viewDidLayoutSubviews() {
        super.viewDidLayoutSubviews()
        let width = springboardCollectionView.bounds.width
        guard width > 0, width != lastLayoutWidth else { return }
        lastLayoutWidth = width

        let columns: CGFloat = 4
        let iconSize = SpringboardCell.iconSize
        let cellWidth = (width + iconSize) / (columns + 1)
        let horizontalInset = (cellWidth - iconSize) / 2

        guard let layout = springboardCollectionView.collectionViewLayout as? UICollectionViewFlowLayout else { return }
        layout.itemSize = CGSize(width: cellWidth, height: 96)
        layout.sectionInset = UIEdgeInsets(top: 20, left: horizontalInset,
                                            bottom: 20, right: horizontalInset)
    }

    // ============================================================
    // MARK: - Import JAR from Files
    // ============================================================

    private func addAppTapped() {
        let jarType = UTType(filenameExtension: "jar") ?? .data
        let picker = UIDocumentPickerViewController(forOpeningContentTypes: [jarType])
        picker.delegate = self
        picker.allowsMultipleSelection = true
        present(picker, animated: true)
    }

    func documentPicker(_ controller: UIDocumentPickerViewController,
                        didPickDocumentsAt urls: [URL]) {
        let fm = FileManager.default
        var imported = 0
        var blockedRunningJAR = false
        var blockedClonedJAR = false

        for url in urls {
            guard url.pathExtension.lowercased() == "jar" else { continue }
            let accessing = url.startAccessingSecurityScopedResource()
            defer { if accessing { url.stopAccessingSecurityScopedResource() } }

            let destURL = URL(fileURLWithPath: Self.gamesDirectory)
                .appendingPathComponent(url.lastPathComponent)

            // Never overwrite the JAR that the still-running JVM owns.
            if hasNativeGame(for: destURL.path) ||
               JarBoxGameStorage.deletionPending(jarPath: destURL.path, documents: Self.documentsDirectory) {
                blockedRunningJAR = true
                continue
            }

            // The JAR bytes are shared by all tabs in this group.
            // Never silently replace a binary while its clone group exists.
            do {
                let clones = try JarBoxGameStorage.registeredClones(
                    jarPath: destURL.path, documents: Self.documentsDirectory)
                if !clones.isEmpty {
                    blockedClonedJAR = true
                    continue
                }
            } catch {
                blockedClonedJAR = true
                continue
            }

            // Stage first; a failed copy must not destroy the installed JAR.
            let pending = destURL.deletingLastPathComponent().appendingPathComponent(
                ".import-" + UUID().uuidString + ".jar")
            do {
                try fm.copyItem(at: url, to: pending)
                if fm.fileExists(atPath: destURL.path) {
                    _ = try fm.replaceItemAt(destURL, withItemAt: pending)
                } else {
                    try fm.moveItem(at: pending, to: destURL)
                }
                imported += 1
            } catch {
                try? fm.removeItem(at: pending)
                NSLog("[JarBoxStorage] JAR import failed: %@", error.localizedDescription)
            }
        }

        if imported > 0 {
            scanApps()
        }
        if blockedRunningJAR || blockedClonedJAR {
            let alert = UIAlertController(
                title: "Không thể thay JAR",
                message: blockedClonedJAR
                    ? "JAR này còn bản nhân đang tham chiếu. Hãy xóa các Tab nhân bản trước hoặc nhập bằng tên JAR khác."
                    : "Hãy dừng game trước khi thay thế JAR của phiên đó.",
                preferredStyle: .alert)
            alert.addAction(UIAlertAction(title: "OK", style: .default))
            present(alert, animated: true)
        }
    }

    // ============================================================
    // MARK: - App scanning (Documents/games/)
    // ============================================================

    struct AppInfo {
        let name: String
        let path: String
        let fileName: String
        let version: String?
        let vendor: String?
        let icon: UIImage
        let cloneCount: Int
    }
    private var apps: [AppInfo] = []
    private var appScanGeneration: UInt64 = 0

    // Tab mutations change only the registry count, not the JAR, icon or
    // manifest. Do not launch a whole-library JAR scan on the handoff path.
    private func updateRegisteredCloneCount(for path: String, count: Int) {
        guard let index = apps.firstIndex(where: { $0.path == path }) else { return }
        appScanGeneration &+= 1
        let app = apps[index]
        apps[index] = AppInfo(name: app.name, path: app.path, fileName: app.fileName,
                              version: app.version, vendor: app.vendor, icon: app.icon,
                              cloneCount: max(0, count))
        // The library is covered or offscreen during tab handoff.
        springboardCollectionView.reloadData()
    }

    private func scanApps() {
        let gamesDir = Self.gamesDirectory
        appScanGeneration &+= 1
        let generation = appScanGeneration

        DispatchQueue.global(qos: .userInitiated).async {
            var jarPaths: [(name: String, path: String)] = []

            if let files = try? FileManager.default.contentsOfDirectory(atPath: gamesDir) {
                for file in files where file.hasSuffix(".jar") {
                    let path = gamesDir + "/" + file
                    guard !file.hasPrefix(".import-"),
                          !JarBoxGameStorage.deletionPending(jarPath: path, documents: Self.documentsDirectory) else { continue }
                    jarPaths.append((name: String(file.dropLast(4)), path: path))
                }
            }

            var unsorted = jarPaths.map { jar -> (String, String, String, String?, String?, UIImage?) in
                let meta = JARMetadata.read(from: jar.path)
                let jarIcon = meta?.readIcon(from: jar.path)
                let fileName = URL(fileURLWithPath: jar.path).lastPathComponent
                JarBoxGameStorage.migratePreferencesIfUnique(
                    for: jar.path, documents: Self.documentsDirectory)
                let defaultName = meta?.midletName ?? jar.name
                let key = "displayName_" + Self.gameId(forPath: jar.path)
                let savedName = UserDefaults.standard.string(forKey: key)?
                    .trimmingCharacters(in: .whitespacesAndNewlines)
                // A display alias never changes the JAR filename, RMS path,
                // or per-game preferences. Safe to read while scanning.
                let appName = (savedName?.isEmpty == false) ? savedName! : defaultName
                return (appName, jar.path, fileName, meta?.version, meta?.vendor, jarIcon)
            }
            unsorted.sort { $0.0.localizedCaseInsensitiveCompare($1.0) == .orderedAscending }

            let scannedApps = unsorted.enumerated().map { (index, t) in
                AppInfo(name: t.0, path: t.1, fileName: t.2,
                        version: t.3, vendor: t.4,
                        icon: Self.springboardIcon(t.5, name: t.0, index: index),
                        cloneCount: (try? JarBoxGameStorage.registeredClones(
                            jarPath: t.1, documents: Self.documentsDirectory).count) ?? 0)
            }

            DispatchQueue.main.async { [weak self] in
                guard let self, self.appScanGeneration == generation else { return }
                self.apps = scannedApps.filter {
                    FileManager.default.fileExists(atPath: $0.path) &&
                    !JarBoxGameStorage.deletionPending(jarPath: $0.path, documents: Self.documentsDirectory)
                }
                let installedPaths = Set(self.apps.map { $0.path })
                self.gameTabScrollOffsets = self.gameTabScrollOffsets.filter { installedPaths.contains($0.key) }
                self.gamePadModes = self.gamePadModes.filter { installedPaths.contains($0.key) }
                self.springboardCollectionView.reloadData()
                self.emptyStateLabel.isHidden = !self.apps.isEmpty
                print("[Swift] Found \(scannedApps.count) MIDlet JARs in \(gamesDir)")
            }
        }
    }

    // ============================================================
    // MARK: - Icon generation
    // ============================================================

    private static let iconSize: CGFloat = SpringboardCell.iconSize

    private static func springboardIcon(_ jarIcon: UIImage?, name: String, index: Int) -> UIImage {
        let size = CGSize(width: iconSize, height: iconSize)
        let renderer = UIGraphicsImageRenderer(size: size)
        return renderer.image { ctx in
            let rect = CGRect(origin: .zero, size: size)

            UIBezierPath(roundedRect: rect, cornerRadius: SpringboardCell.iconCornerRadius).addClip()

            if let img = jarIcon {
                UIColor(white: 0.22, alpha: 1).setFill()
                UIBezierPath(rect: rect).fill()
                img.draw(in: rect)
            } else {
                // Missing-icon fallback: one muted gray fill, drawn only
                // when the library icon is prepared, not per frame.
                UIColor(white: 0.29, alpha: 1).setFill()
                ctx.fill(rect)
                let letter = String(name.prefix(1)).uppercased()
                let attrs: [NSAttributedString.Key: Any] = [
                    .foregroundColor: UIColor.white.withAlphaComponent(0.9),
                    .font: UIFont.systemFont(ofSize: iconSize * 0.42, weight: .semibold)
                ]
                let strSize = (letter as NSString).size(withAttributes: attrs)
                (letter as NSString).draw(
                    at: CGPoint(x: (iconSize - strSize.width) / 2,
                                y: (iconSize - strSize.height) / 2),
                    withAttributes: attrs)
            }

            let borderPath = UIBezierPath(roundedRect: rect.insetBy(dx: 0.5, dy: 0.5),
                                           cornerRadius: SpringboardCell.iconCornerRadius - 0.5)
            UIColor(white: 1.0, alpha: 0.12).setStroke()
            borderPath.lineWidth = 1
            borderPath.stroke()
        }
    }

    // ============================================================
    // MARK: - UICollectionView
    // ============================================================

    func collectionView(_ collectionView: UICollectionView,
                        numberOfItemsInSection section: Int) -> Int {
        apps.count
    }

    func collectionView(_ collectionView: UICollectionView,
                        cellForItemAt indexPath: IndexPath) -> UICollectionViewCell {
        let cell = collectionView.dequeueReusableCell(
            withReuseIdentifier: SpringboardCell.reuseID, for: indexPath) as! SpringboardCell
        let app = apps[indexPath.item]
        // Clone count was resolved during the existing background JAR scan.
        // Cell reuse and scrolling do no filesystem I/O or timer polling.
        cell.configure(name: app.name, icon: app.icon,
                       tabCount: app.cloneCount + 1,
                       running: hasRunningGame(for: app.path))
        return cell
    }

    func collectionView(_ collectionView: UICollectionView,
                        contextMenuConfigurationForItemsAt indexPaths: [IndexPath],
                        point: CGPoint) -> UIContextMenuConfiguration? {
        guard pendingTabMutation == nil, let indexPath = indexPaths.first,
              apps.indices.contains(indexPath.item) else { return nil }
        let app = apps[indexPath.item]
        return UIContextMenuConfiguration(actionProvider: { [weak self] _ in
            guard let self else { return nil }
            let clones: [JarBoxGameStorage.CloneRecord]
            let tabs: [(id: UUID?, title: String)]
            do {
                clones = try JarBoxGameStorage.registeredClones(
                    jarPath: app.path, documents: Self.documentsDirectory)
                tabs = self.displayTabs(clones)
            } catch {
                return UIMenu(children: [UIAction(title: "Không đọc được các tab",
                                                   attributes: .disabled) { _ in }])
            }
            let stop = self.stopMenu(for: app, tabs: tabs)
            let infoAction = UIAction(title: "Thông tin trò chơi",
                                      image: UIImage(systemName: "info.circle")) { [weak self] _ in
                if clones.isEmpty { self?.showGameInformation(app) }
                else { self?.showTabInformationPicker(for: app, clones: clones) }
            }
            let cloneMenu = self.makeCloneMenu(for: app, cloneCount: clones.count)
            let delete = UIAction(title: "Xóa game", image: UIImage(systemName: "trash"),
                                  attributes: .destructive) { [weak self] _ in
                self?.confirmDeleteApp(for: app)
            }
            let rename = UIAction(title: "Đổi tên", image: UIImage(systemName: "pencil")) { [weak self] _ in
                self?.promptRenameApp(app)
            }
            return UIMenu(children: [stop, infoAction, cloneMenu, rename,
                                     self.clearDataMenu(for: app, tabs: tabs), delete])
        })
    }

    // Read metadata and current counters only on demand from the long-press
    // "Thông tin" entry. Never start a timer for game badges or telemetry.
    private func showGameInformation(_ app: AppInfo, cloneID: UUID? = nil,
                                     tabName: String = "1 Gốc") {
        let resolution = Self.resolution(for: app)
        let fps = Self.fpsLimit(for: app)
        let fileBytes = (try? FileManager.default.attributesOfItem(atPath: app.path)[.size] as? NSNumber)?.int64Value
        let sizeText = fileBytes.map {
            String(format: "%.2f MB", Double($0) / 1_048_576)
        } ?? "Không đọc được"
        let activeGame = gameForTab(app.path, cloneID: cloneID)
        let active = activeGame != nil
        var lines: [String] = [
            "Tab: " + tabName,
            "Tệp JAR: " + app.fileName,
            "Dung lượng: " + sizeText,
            "Phiên bản: " + (app.version ?? "Không khai báo"),
            "Nhà phát triển: " + (app.vendor ?? "Không khai báo"),
            "Màn hình: " + String(resolution.w) + " × " + String(resolution.h),
            "Giới hạn FPS: " + (fps == 0 ? "Không giới hạn" : String(fps)),
            "Treo: Tự động khi ẩn",
            "Trạng thái: " + (active ? "Đang chạy ẩn" : "Không chạy ẩn")
        ]
        // Filesystem metadata only: never inspect binary RMS contents.
        let rmsPath = (JarBoxGameStorage.rootPath(
            jarPath: app.path, documents: Self.documentsDirectory,
            cloneID: cloneID) as NSString)
            .appendingPathComponent("rms")
        if let files = try? FileManager.default.contentsOfDirectory(atPath: rmsPath) {
            let storeCount = files.filter { $0.hasSuffix(".rsh") }.count
            let recordCount = files.filter { $0.hasSuffix(".rsr") }.count
            lines.append("RMS: " + String(storeCount) + " kho, " +
                         String(recordCount) + " bản ghi trên đĩa")
        } else {
            lines.append("RMS: chưa có hoặc chưa chuyển dữ liệu cũ")
        }
        if let game = activeGame {
            lines.append("")
            lines.append(game.parkedSessionInformation())
        }
        let alert = UIAlertController(title: "Thông tin · " + app.name + " · " + tabName,
                                      message: lines.joined(separator: "\n"),
                                      preferredStyle: .alert)
        alert.addAction(UIAlertAction(title: "Đóng", style: .cancel))
        present(alert, animated: true)
    }

    /// On-demand metadata log stored under the same *install-specific* root.
    /// It contains no saved record bodies; the user can inspect or copy it.
    private func showSaveLog(for app: AppInfo, cloneID: UUID? = nil,
                             tabName: String = "1 Gốc") {
        let root = JarBoxGameStorage.rootPath(
            jarPath: app.path, documents: Self.documentsDirectory, cloneID: cloneID)
        // The JVM and Swift use different append files to avoid cross-thread
        // seek/write races. Both files belong only to this instance.
        let fm = FileManager.default
        var entries: [String] = []
        for file in ["rms-events.log", "settings-events.log"] {
            let path = (root as NSString).appendingPathComponent(file)
            guard let attr = try? fm.attributesOfItem(atPath: path),
                  let size = attr[.size] as? NSNumber,
                  size.intValue <= 128 * 1024,
                  let contents = try? String(contentsOfFile: path, encoding: .utf8)
            else { continue }
            for row in contents.split(separator: "\n", omittingEmptySubsequences: true) {
                // Roots not yet opened in this process may still have an old
                // bounded audit file; never mix it into this run's report.
                let timestamp = Int64(row.split(separator: "\t").first ?? "") ?? 0
                if timestamp >= JarBoxGameStorage.auditRunStartMillis {
                    entries.append(String(row))
                }
            }
        }
        // Both sources start with Unix milliseconds. Nothing is polled
        // while a game is in Treo; this sorts only on user request.
        entries.sort {
            let left = Int64($0.split(separator: "\t").first ?? "") ?? 0
            let right = Int64($1.split(separator: "\t").first ?? "") ?? 0
            return left < right
        }
        var lines = entries.isEmpty
            ? "Chưa có nhật ký. Chỉ ghi thao tác RMS và cài đặt từ bản hỗ trợ."
            : entries.suffix(24).joined(separator: "\n")
        if entries.count > 24 {
            lines = "24 sự kiện gần nhất / " + String(entries.count) + " sự kiện\n\n" + lines
        }
        let alert = UIAlertController(title: "Save & cài đặt · " + app.name + " · " + tabName,
                                      message: lines, preferredStyle: .alert)
        alert.addAction(UIAlertAction(title: "Sao chép", style: .default) { _ in
            UIPasteboard.general.string = lines
        })
        alert.addAction(UIAlertAction(title: "Đóng", style: .cancel))
        present(alert, animated: true)
    }

    // MARK: - Per-game settings

    private static func gameId(forPath path: String) -> String {
        JarBoxGameStorage.installId(for: path)
    }

    private static func gameId(for app: AppInfo) -> String {
        gameId(forPath: app.path)
    }

    private func promptRenameApp(_ app: AppInfo) {
        let alert = UIAlertController(title: "Đổi tên game",
                                      message: "Chỉ đổi tên hiển thị, không đổi JAR hoặc dữ liệu lưu.",
                                      preferredStyle: .alert)
        alert.addTextField { field in
            field.text = app.name
            field.placeholder = "Tên game"
            field.clearButtonMode = .whileEditing
            field.autocapitalizationType = .words
        }
        alert.addAction(UIAlertAction(title: "Hủy", style: .cancel))
        alert.addAction(UIAlertAction(title: "Lưu", style: .default) { [weak self, weak alert] _ in
            guard let raw = alert?.textFields?.first?.text else { return }
            let name = raw.trimmingCharacters(in: .whitespacesAndNewlines)
            guard !name.isEmpty, name.count <= 80 else {
                self?.showRenameError()
                return
            }
            UserDefaults.standard.set(name, forKey: "displayName_\(Self.gameId(for: app))")
            JarBoxGameStorage.appendSettingEvent(jarPath: app.path,
                documents: Self.documentsDirectory, event: "RENAME")
            self?.scanApps()
        })
        present(alert, animated: true)
    }

    private func showRenameError() {
        let alert = UIAlertController(title: "Tên không hợp lệ",
                                      message: "Tên phải dài từ 1 đến 80 ký tự.",
                                      preferredStyle: .alert)
        alert.addAction(UIAlertAction(title: "OK", style: .default))
        present(alert, animated: true)
    }

    static func is3DSupersampling(for app: AppInfo) -> Bool {
        JarBoxGameStorage.shared3D(jarPath: app.path)
    }

    static func set3DSupersampling(_ enabled: Bool, for app: AppInfo) {
        JarBoxGameStorage.setShared3D(enabled, jarPath: app.path)
        JarBoxGameStorage.appendSettingEvent(jarPath: app.path,
            documents: documentsDirectory, event: "SUPERSAMPLING", value: enabled ? "1" : "0")
    }

    private static let resolutionOptions: [(label: String, w: Int, h: Int)] = [
        // Common J2ME resolutions (portrait / square only)
        ("101×80",   101,  80),
        ("128×128",  128, 128),
        ("128×160",  128, 160),
        ("132×176",  132, 176),
        ("160×128",  160, 128),
        ("176×208",  176, 208),
        ("176×220",  176, 220),
        ("208×208",  208, 208),
        ("220×220",  220, 220),
        ("240×266",  240, 266),
        ("240×320",  240, 320),
        ("240×400",  240, 400),
        ("320×480",  320, 480),
        ("352×416",  352, 416),
        ("360×640",  360, 640),
        ("480×800",  480, 800),
    ]

    static func resolution(for app: AppInfo) -> (w: Int, h: Int) {
        JarBoxGameStorage.sharedResolution(jarPath: app.path)
    }

    private static func setResolution(w: Int, h: Int, for app: AppInfo) {
        JarBoxGameStorage.setSharedResolution(w: w, h: h, jarPath: app.path)
        JarBoxGameStorage.appendSettingEvent(jarPath: app.path,
            documents: documentsDirectory, event: "RESOLUTION",
            value: String(w) + "x" + String(h))
    }

    private static let fpsLimitOptions: [(label: String, value: Int)] = [
        ("Unlimited", 0),
        ("15 FPS",   15),
        ("20 FPS",   20),
        ("30 FPS",   30),
        ("60 FPS",   60),
    ]

    static func fpsLimit(for app: AppInfo) -> Int {
        JarBoxGameStorage.sharedFPS(jarPath: app.path)
    }

    private static func setFpsLimit(_ fps: Int, for app: AppInfo) {
        JarBoxGameStorage.setSharedFPS(fps, jarPath: app.path)
        JarBoxGameStorage.appendSettingEvent(jarPath: app.path,
            documents: documentsDirectory, event: "FPS", value: String(fps))
    }

    private static var documentsDirectory: String {
        FileManager.default.urls(for: .documentDirectory, in: .userDomainMask).first!.path
    }

    private func presentSaveOperationError(_ error: Error) {
        let alert = UIAlertController(title: "Không thể thay đổi dữ liệu lưu",
                                      message: error.localizedDescription,
                                      preferredStyle: .alert)
        alert.addAction(UIAlertAction(title: "Đóng", style: .default))
        present(alert, animated: true)
    }

    // Main-actor admission and filesystem mutation are serialized. Include
    // stopping slots: a zero visible token does not imply an empty registry.
    private func mutationOwners(path: String, ids: [UUID?]) -> [(game: GameViewController, token: UInt64)] {
        retainedGames.compactMap { game in
            guard game.jarPath == path, ids.contains(game.cloneID),
                  let token = game.nativeSessionToken else { return nil }
            return (game, token)
        }
    }

    private func mutationError(_ text: String) -> NSError {
        NSError(domain: "JarBox.GameStorage", code: 19,
                userInfo: [NSLocalizedDescriptionKey: text])
    }

    private func confirmTabMutation(app: AppInfo, tabs: [(id: UUID?, title: String)],
                                    title: String, message: String, action: String,
                                    restartAfter: Bool = false,
                                    operation: @escaping ([UInt64]) throws -> Void) {
        guard pendingTabMutation == nil, !tabs.isEmpty else { return }
        let ids = tabs.map { $0.id }
        let owners = mutationOwners(path: app.path, ids: ids)
        let warning = owners.isEmpty ? "" : (restartAfter
            ? "\n\nBạn muốn dừng, áp dụng cấu hình rồi mở lại các tab đang chạy của game này không? Game khác vẫn chạy."
            : "\n\nCó tab đang chạy hoặc đang dừng. Bạn muốn dừng các tab được chọn rồi " +
                action.lowercased() + " không? Các tab khác vẫn chạy.")
        let alert = UIAlertController(title: title, message: message + warning, preferredStyle: .alert)
        alert.addAction(UIAlertAction(title: "Hủy", style: .cancel))
        alert.addAction(UIAlertAction(title: owners.isEmpty || restartAfter ? action : "Dừng và " + action.lowercased(),
                                     style: .destructive) { [weak self] _ in
            guard let self, self.pendingTabMutation == nil else { return }
            do {
                let current = try self.registeredTabs(for: app)
                guard ids.allSatisfy({ id in current.contains { $0.id == id } }) else {
                    throw self.mutationError("Danh sách tab đã thay đổi. Hãy chọn lại.")
                }
                let now = self.mutationOwners(path: app.path, ids: ids)
                guard now.allSatisfy({ owner in owners.contains {
                    $0.game === owner.game && $0.token == owner.token
                } }) else { throw self.mutationError("Phiên game đã thay đổi. Hãy xác nhận lại.") }
                try JarBoxGameStorage.requireMutationSafety(
                    unrelatedTokens: self.retainedGames.compactMap { $0.nativeSessionToken })
                let restartIDs = restartAfter ? now.filter { $0.game.parkedSessionToken == $0.token }.map { $0.game.cloneID } : []
                let ticket = UUID()
                self.pendingTabMutation = ticket
                self.navigationItem.prompt = now.isEmpty ? "Đang xử lý…" : "Đang dừng tab…"
                self.springboardCollectionView.isUserInteractionEnabled = false
                self.importBarButton?.isEnabled = false
                self.jarBoxMenuButton?.isEnabled = false
                for owner in now {
                    if jvm_bridge_session_is_active_for_token(owner.token) == 0 { continue }
                    guard owner.game.requestStopForTabMutation(expectedToken: owner.token) ||
                          jvm_bridge_session_is_active_for_token(owner.token) == 0 else {
                        self.finishTabMutation(ticket)
                        throw self.mutationError("Không thể dừng phiên đã chọn. Chưa áp dụng thay đổi.")
                    }
                }
                self.waitForTabMutation(ticket, app: app, ids: ids,
                    tokens: now.map { $0.token }, restartIDs: restartIDs, operation: operation)
            } catch { self.presentSaveOperationError(error) }
        })
        present(alert, animated: true)
    }

    private func finishTabMutation(_ ticket: UUID) {
        guard pendingTabMutation == ticket else { return }
        pendingTabMutation = nil
        navigationItem.prompt = nil
        springboardCollectionView.isUserInteractionEnabled = true
        importBarButton?.isEnabled = true
        jarBoxMenuButton?.isEnabled = true
    }

    private func waitForTabMutation(_ ticket: UUID, app: AppInfo, ids: [UUID?],
                                    tokens: [UInt64], restartIDs: [UUID?] = [], operation: @escaping ([UInt64]) throws -> Void) {
        Task { @MainActor [weak self] in
            guard let self else { return }
            let deadline = ProcessInfo.processInfo.systemUptime + 20
            defer { self.finishTabMutation(ticket) }
            do {
                while true {
                    guard self.pendingTabMutation == ticket else { return }
                    guard ProcessInfo.processInfo.systemUptime < deadline else {
                        throw self.mutationError("Chưa dừng được phiên trong 20 giây. Chưa áp dụng thay đổi.")
                    }
                    let retired = tokens.allSatisfy { jvm_bridge_session_is_active_for_token($0) == 0 }
                    if retired && self.presentedViewController == nil { break }
                    try await Task.sleep(nanoseconds: 150_000_000)
                }
                guard self.viewIfLoaded?.window?.windowScene?.activationState == .foregroundActive,
                      self.pendingTabMutation == ticket, !self.gamePresentationInFlight else {
                    throw self.mutationError("Thư viện không còn ở trạng thái an toàn. Chưa áp dụng thay đổi.")
                }
                let current = try self.registeredTabs(for: app)
                guard ids.allSatisfy({ id in current.contains { $0.id == id } }),
                      self.mutationOwners(path: app.path, ids: ids).isEmpty else {
                    throw self.mutationError("Tab hoặc phiên đã thay đổi. Chưa áp dụng thay đổi.")
                }
                // No suspension between the ownership proof and disk mutation.
                let unrelated = self.retainedGames.compactMap { $0.nativeSessionToken }
                try JarBoxGameStorage.requireMutationSafety(unrelatedTokens: unrelated)
                try operation(unrelated)
                self.scanApps()
                if !restartIDs.isEmpty {
                    self.navigationItem.prompt = "Đang khởi động lại…"
                    try await self.restartConfiguredTabs(ticket, app: app, ids: restartIDs)
                }
            } catch {
                self.scanApps()
                if self.viewIfLoaded?.window?.windowScene?.activationState == .foregroundActive,
                   self.presentedViewController == nil {
                    self.presentSaveOperationError(error)
                } else {
                    self.pendingMutationNotice = error.localizedDescription
                    NSLog("[JarBoxStorage] mutation cancelled: %@", error.localizedDescription)
                }
            }
        }
    }

    private func confirmClearGameData(for app: AppInfo, tabs: [(id: UUID?, title: String)]) {
        let names = tabs.map { $0.title }.joined(separator: ", ")
        confirmTabMutation(app: app, tabs: tabs, title: "Xóa dữ liệu",
            message: app.name + " · " + names + ". Không thể hoàn tác. Giữ nguyên JAR, tab và cài đặt.",
            action: "Xóa dữ liệu") { unrelated in
            for tab in tabs {
                _ = try JarBoxGameStorage.prepareRoot(jarPath: app.path,
                    documents: Self.documentsDirectory, cloneID: tab.id)
            }
            for tab in tabs {
                try JarBoxGameStorage.clearInstanceData(jarPath: app.path,
                    documents: Self.documentsDirectory, cloneID: tab.id,
                    unrelatedTokens: unrelated)
            }
        }
    }

    private func confirmDeleteApp(for app: AppInfo) {
        do {
            let clones = try JarBoxGameStorage.registeredClones(jarPath: app.path, documents: Self.documentsDirectory)
            let tabs = displayTabs(clones)
            let ids = tabs.map { $0.id }
            guard retainedGames.filter({ $0.jarPath == app.path && $0.nativeSessionToken != nil })
                .allSatisfy({ ids.contains($0.cloneID) }) else {
                throw mutationError("Có phiên không khớp danh sách tab. Chưa xóa game.")
            }
            let running = mutationOwners(path: app.path, ids: ids).count
            confirmTabMutation(app: app, tabs: tabs, title: "Xóa game",
                message: "Xóa " + app.name + " và toàn bộ " + String(tabs.count) + " tab (" + String(running) +
                    " đang chạy/dừng)? JAR, RMS, dữ liệu và cài đặt riêng sẽ bị xóa vĩnh viễn.",
                action: "Xóa game") { [weak self] unrelated in
                guard let self, !self.hasNativeGame(for: app.path) else {
                    throw NSError(domain: "JarBox.GameStorage", code: 19,
                        userInfo: [NSLocalizedDescriptionKey: "Phiên game chưa dừng hẳn."])
                }
                try JarBoxGameStorage.deleteGame(jarPath: app.path, documents: Self.documentsDirectory,
                    expectedClones: clones.map { $0.id }, unrelatedTokens: unrelated)
                self.apps.removeAll { $0.path == app.path }
                self.gameTabScrollOffsets.removeValue(forKey: app.path)
                self.gamePadModes.removeValue(forKey: app.path)
                self.springboardCollectionView.reloadData()
                self.emptyStateLabel.isHidden = !self.apps.isEmpty
            }
        } catch { presentSaveOperationError(error) }
    }

    func collectionView(_ collectionView: UICollectionView,
                        didSelectItemAt indexPath: IndexPath) {
        guard canPresentGame, apps.indices.contains(indexPath.item) else { return }
        let app = apps[indexPath.item]
        // Resume the minimized tab only if it is still live. Otherwise
        // prefer the first running tab in display order; if none, original.
        do {
            let tabs = try registeredTabs(for: app)
            let remembered = JarBoxGameStorage.lastTab(jarPath: app.path,
                                                       registered: tabs.compactMap { $0.id })
            let running = Set(tabs.filter {
                gameForTab(app.path, cloneID: $0.id)?.parkedSessionToken != nil
            }.map { $0.id })
            guard let index = JarBoxGameStorage.entryTabIndex(
                ordered: tabs.map { $0.id }, remembered: remembered, running: running) else { return }
            let target = tabs[index]
            let id = target.id
            launchGameTab(app, cloneID: id,
                          tabTitle: id == nil ? app.name : app.name + " · " + target.title)
        } catch {
            presentSaveOperationError(error)
        }
    }

    private func showTabInformationPicker(for app: AppInfo,
                                          clones: [JarBoxGameStorage.CloneRecord]) {
        let picker = UIAlertController(title: "Thông tin các tab · " + app.name,
                                       message: "Cài đặt và nhật ký riêng của mỗi tab.",
                                       preferredStyle: .actionSheet)
        for tab in displayTabs(clones) {
            picker.addAction(UIAlertAction(title: tab.title, style: .default) { [weak self] _ in
                self?.showGameInformation(app, cloneID: tab.id, tabName: tab.title)
            })
        }
        picker.addAction(UIAlertAction(title: "Hủy", style: .cancel))
        if let popover = picker.popoverPresentationController {
            popover.sourceView = springboardCollectionView
            popover.sourceRect = CGRect(x: springboardCollectionView.bounds.midX,
                                        y: springboardCollectionView.bounds.midY,
                                        width: 1, height: 1)
        }
        present(picker, animated: true)
    }

    private func showShared3DOptions(for app: AppInfo) {
        let current = Self.is3DSupersampling(for: app)
        showSharedOptions(app: app, title: "3D", options: [
            ("Bình thường", !current, { Self.set3DSupersampling(false, for: app) }),
            ("Nâng chất lượng 3D", current, { Self.set3DSupersampling(true, for: app) })
        ])
    }

    private func showSharedResolutionOptions(for app: AppInfo) {
        let current = Self.resolution(for: app)
        showSharedOptions(app: app, title: "Độ phân giải", options: Self.resolutionOptions.map { option in
            (option.label, option.w == current.w && option.h == current.h,
             { Self.setResolution(w: option.w, h: option.h, for: app) })
        })
    }

    private func showSharedFPSOptions(for app: AppInfo) {
        let current = Self.fpsLimit(for: app)
        showSharedOptions(app: app, title: "FPS", options: Self.fpsLimitOptions.map { option in
            (option.label, option.value == current, { Self.setFpsLimit(option.value, for: app) })
        })
    }

    private func showSharedOptions(app: AppInfo, title: String,
                                   options: [(label: String, selected: Bool, apply: () -> Void)]) {
        guard pendingTabMutation == nil else { return }
        let picker = UIAlertController(title: title + " · " + app.name,
                                       message: "Áp dụng chung cho tất cả tab.",
                                       preferredStyle: .actionSheet)
        for option in options {
            picker.addAction(UIAlertAction(title: option.label + (option.selected ? " ✓" : ""),
                                           style: .default) { [weak self] _ in
                guard !option.selected else { return }
                self?.changeSharedGameSetting(app, title: title, apply: option.apply)
            })
        }
        picker.addAction(UIAlertAction(title: "Hủy", style: .cancel))
        if let popover = picker.popoverPresentationController {
            popover.sourceView = springboardCollectionView
            popover.sourceRect = CGRect(x: springboardCollectionView.bounds.midX,
                                        y: springboardCollectionView.bounds.midY, width: 1, height: 1)
        }
        present(picker, animated: true)
    }

    private func changeSharedGameSetting(_ app: AppInfo, title: String, apply: @escaping () -> Void) {
        guard pendingTabMutation == nil, !gamePresentationInFlight else { return }
        do {
            let tabs = try registeredTabs(for: app)
            let owners = mutationOwners(path: app.path, ids: tabs.map { $0.id })
            try JarBoxGameStorage.requireMutationSafety(unrelatedTokens: retainedGames.compactMap { $0.nativeSessionToken })
            if owners.isEmpty {
                apply()
                scanApps()
                return
            }
            confirmTabMutation(app: app, tabs: tabs, title: title,
                message: "Cần khởi động lại các tab đang chạy để áp dụng thay đổi. Game sẽ mở lại từ đầu, không tự đăng nhập.",
                action: "Khởi động lại", restartAfter: true) { _ in apply() }
        } catch { presentSaveOperationError(error) }
    }

    // Reuse native admission and the ordinary Back/Treo transition.
    private func restartConfiguredTabs(_ ticket: UUID, app: AppInfo, ids: [UUID?]) async throws {
        let before = try registeredTabs(for: app)
        let selected = JarBoxGameStorage.lastTab(jarPath: app.path, registered: before.compactMap { $0.id })
        // Automatic parking is not a user navigation choice.
        defer { JarBoxGameStorage.rememberLastTab(jarPath: app.path, cloneID: selected) }
        for id in ids {
            // Native retirement was verified before settings mutation.
            // No arbitrary relaunch cooldown after the old owner has retired.
            guard pendingTabMutation == ticket, springboardVisible,
                  let scene = view.window?.windowScene, scene.activationState == .foregroundActive,
                  presentedViewController == nil else {
                throw mutationError("Đã lưu cấu hình; việc mở lại tab bị gián đoạn.")
            }
            let tabs = try registeredTabs(for: app)
            guard let target = tabs.first(where: { $0.id == id }) else {
                throw mutationError("Tab cần mở lại không còn tồn tại.")
            }
            let previous = Set(managedGames.map { ObjectIdentifier($0) })
            // Only this synchronous launch is allowed through the mutation gate.
            pendingTabMutation = nil
            launchGameTab(app, cloneID: id,
                          tabTitle: id == nil ? app.name : app.name + " · " + target.title)
            pendingTabMutation = ticket
            guard let game = managedGames.first(where: {
                !previous.contains(ObjectIdentifier($0)) && $0.jarPath == app.path && $0.cloneID == id
            }) else {
                throw mutationError("Đã lưu cấu hình nhưng không thể mở lại " + target.title + ".")
            }
            let deadline = ProcessInfo.processInfo.systemUptime + 35
            while true {
                // The root and modal view may briefly have no window during
                // presentation. Track the same scene instead of treating that
                // transition as a trip into the background.
                guard pendingTabMutation == ticket, scene.activationState == .foregroundActive else {
                    throw mutationError("Đã lưu cấu hình; việc mở lại tab bị gián đoạn.")
                }
                if game.parkedSessionToken != nil, springboardVisible,
                   presentedViewController == nil, !gamePresentationInFlight { break }
                guard managedGames.contains(where: { $0 === game }),
                      ProcessInfo.processInfo.systemUptime < deadline else {
                    throw mutationError("Đã lưu cấu hình nhưng chưa mở lại hết tab. Kiểm tra game và mở các tab còn lại.")
                }
                if !gamePresentationInFlight { game.parkAfterSettingsRestart() }
                try await Task.sleep(nanoseconds: 150_000_000)
            }
        }
    }


    private func makeCloneMenu(for app: AppInfo, cloneCount: Int) -> UIMenu {
        let canAdd = JarBoxGameStorage.allowedAddCount(cloneCount: cloneCount) > 0
        let canRemove = cloneCount > 0
        let add = UIAction(title: "Thêm", attributes: canAdd ? [] : .disabled) { [weak self] _ in
            self?.addDefaultTabs(for: app, count: 1)
        }
        let remove = UIAction(title: "Xóa", attributes: canRemove ? .destructive : [.destructive, .disabled]) { [weak self] _ in
            self?.presentTabDeletion(for: app)
        }
        let addMany = UIAction(title: "Thêm theo số lượng", attributes: canAdd ? [] : .disabled) { [weak self] _ in
            self?.promptTabQuantity(for: app, removing: false)
        }
        let removeMany = UIAction(title: "Xóa theo số lượng",
            attributes: canRemove ? .destructive : [.destructive, .disabled]) { [weak self] _ in
            self?.promptTabQuantity(for: app, removing: true)
        }
        return UIMenu(title: "Nhân bản", image: UIImage(systemName: "plus.square.on.square"),
                      children: [add, remove, addMany, removeMany])
    }

    private func addDefaultTabs(for app: AppInfo, count: Int) {
        guard pendingTabMutation == nil else { return }
        do {
            let clones = try JarBoxGameStorage.createDefaultClones(
                jarPath: app.path, documents: Self.documentsDirectory, count: count)
            scanApps()
            let alert = UIAlertController(title: "Đã thêm " + String(clones.count) + " tab",
                message: nil, preferredStyle: .alert)
            alert.addAction(UIAlertAction(title: "OK", style: .default))
            present(alert, animated: true)
        } catch {
            presentSaveOperationError(error)
        }
    }

    private func promptTabQuantity(for app: AppInfo, removing: Bool) {
        guard pendingTabMutation == nil else { return }
        do {
            let clones = try JarBoxGameStorage.registeredClones(
                jarPath: app.path, documents: Self.documentsDirectory)
            let maximum = removing ? clones.count :
                JarBoxGameStorage.allowedAddCount(cloneCount: clones.count)
            guard maximum > 0 else { throw JarBoxGameStorage.tabQuantityError(maximum: maximum) }
            let title = removing ? "Xóa theo số lượng" : "Thêm theo số lượng"
            let message = "Nhập số nguyên từ 1 đến " + String(maximum) +
                (removing ? ". Chọn các tab cuối danh sách, không xóa tab gốc." : ".")
            let alert = UIAlertController(title: title, message: message, preferredStyle: .alert)
            alert.addTextField { field in
                field.keyboardType = .numberPad
                field.placeholder = "1–" + String(maximum)
            }
            alert.addAction(UIAlertAction(title: "Hủy", style: .cancel))
            alert.addAction(UIAlertAction(title: "Tiếp tục", style: .default) { [weak self, weak alert] _ in
                guard let self else { return }
                let input = alert?.textFields?.first?.text?.trimmingCharacters(in: .whitespacesAndNewlines) ?? ""
                guard let count = Int(input),
                      JarBoxGameStorage.validTabQuantity(count, maximum: maximum) else {
                    self.presentSaveOperationError(JarBoxGameStorage.tabQuantityError(maximum: maximum))
                    return
                }
                if removing {
                    do {
                        let current = try JarBoxGameStorage.registeredClones(
                            jarPath: app.path, documents: Self.documentsDirectory)
                        guard JarBoxGameStorage.validTabQuantity(count, maximum: current.count) else {
                            throw JarBoxGameStorage.tabQuantityError(maximum: current.count)
                        }
                        self.confirmDeleteTabs(app, clones: Array(current.suffix(count)))
                    } catch { self.presentSaveOperationError(error) }
                } else {
                    self.addDefaultTabs(for: app, count: count)
                }
            })
            present(alert, animated: true)
        } catch { presentSaveOperationError(error) }
    }

    private func presentTabDeletion(for app: AppInfo) {
        do {
            let clones = try JarBoxGameStorage.registeredClones(
                jarPath: app.path, documents: Self.documentsDirectory)
            guard !clones.isEmpty else { throw JarBoxGameStorage.tabQuantityError(maximum: 0) }
            if clones.count == 1 {
                confirmDeleteTabs(app, clones: clones)
                return
            }
            let picker = UIAlertController(title: "Xóa · " + app.name,
                message: "Chọn bản nhân cần xóa cùng dữ liệu và cài đặt.",
                preferredStyle: .actionSheet)
            let display = displayTabs(clones)
            for clone in clones {
                let title = display.first(where: { $0.id == clone.id })?.title ?? clone.label
                picker.addAction(UIAlertAction(title: "Xóa " + tabStatusTitle(title, path: app.path, cloneID: clone.id),
                    style: .destructive) { [weak self] _ in
                    self?.confirmDeleteTabs(app, clones: [clone])
                })
            }
            picker.addAction(UIAlertAction(title: "Hủy", style: .cancel))
            if let popover = picker.popoverPresentationController {
                popover.sourceView = springboardCollectionView
                popover.sourceRect = CGRect(x: springboardCollectionView.bounds.midX,
                                            y: springboardCollectionView.bounds.midY,
                                            width: 1, height: 1)
            }
            present(picker, animated: true)
        } catch { presentSaveOperationError(error) }
    }

    private func confirmDeleteTabs(_ app: AppInfo, clones: [JarBoxGameStorage.CloneRecord]) {
        guard !clones.isEmpty else { return }
        guard let registered = try? registeredTabs(for: app) else { return }
        let ids = Set(clones.map { $0.id })
        let tabs = registered.filter { tab in tab.id.map { ids.contains($0) } ?? false }
        guard tabs.count == clones.count else { return }
        let names = tabs.map { $0.title }.joined(separator: ", ")
        confirmTabMutation(app: app, tabs: tabs, title: "Xóa " + String(clones.count) + " tab?",
            message: names + "\n\nDữ liệu và cài đặt của các tab này sẽ bị xóa vĩnh viễn. Tab gốc được giữ nguyên.",
            action: "Xóa tab") { unrelated in
            try JarBoxGameStorage.removeClones(jarPath: app.path, documents: Self.documentsDirectory,
                                              cloneIDs: clones.map { $0.id }, unrelatedTokens: unrelated)
        }
    }

    private func launchGameTab(_ app: AppInfo, cloneID: UUID?, tabTitle: String) {
        let launchRequestedAt = ProcessInfo.processInfo.systemUptime
        guard canPresentGame else { return }
        guard !JarBoxGameStorage.deletionPending(jarPath: app.path, documents: Self.documentsDirectory) else {
            presentSaveOperationError(mutationError("Game đang chờ phục hồi thao tác xóa. Hãy mở lại JarBox."))
            return
        }
        // The same JAR may have several independent clone roots. Resume
        // exactly the selected instance; never start another worker for it.
        if let game = gameForTab(app.path, cloneID: cloneID) {
            game.resumeParkedGame()
            return
        }
        if parkedGameController != nil {
            // Legacy overlay is only a fallback for externally-created VCs.
            showAnotherGameBlocked(app)
            return
        }
        if retainedGames.contains(where: { $0.holdsNativeInstance(for: app.path, cloneID: cloneID) }) {
            let alert = UIAlertController(title: "Đang đóng phiên cũ",
                message: "Tab này vẫn đang khởi động hoặc dừng; không thể dùng chung dữ liệu.",
                preferredStyle: .alert)
            alert.addAction(UIAlertAction(title: "OK", style: .default))
            present(alert, animated: true)
            return
        }
        let count = jvm_bridge_active_session_count()
        JarBoxBackgroundDiagnostics.recordIncident("launch_requested")
        if count > 0 && app.path.withCString({ jvm_bridge_3d_conflict_for_jar($0) }) != 0 {
            let alert = UIAlertController(title: "Chưa hỗ trợ chạy song song game 3D",
                message: "Game 3D hoặc game chưa xác định phải chạy riêng. Hãy giữ icon các game đang chạy và chọn Dừng trước khi mở game khác.",
                preferredStyle: .alert)
            alert.addAction(UIAlertAction(title: "OK", style: .cancel))
            present(alert, animated: true)
            return
        }
        if count >= jvm_bridge_supported_concurrent_sessions() {
            if liveGames.isEmpty {
                updateStuckSessionButton()
                openStuckSessionRecovery()
            } else {
                showAnotherGameBlocked(app)
            }
            return
        }

        if let reason = memoryLaunchDenial() {
            let alert = UIAlertController(title: "Không đủ RAM", message: reason, preferredStyle: .alert)
            alert.addAction(UIAlertAction(title: "OK", style: .cancel))
            present(alert, animated: true)
            return
        }

        // The startup worker validates the exact save root before native init.
        // Do not repeat that filesystem work on the UI thread.

        let render3dScale = Self.is3DSupersampling(for: app) ? 3 : 1
        let res = Self.resolution(for: app)
        let fps = Self.fpsLimit(for: app)
        let gameVC = GameViewController(jarPath: app.path, appName: tabTitle,
            appIcon: app.icon, canvasWidth: res.w, canvasHeight: res.h,
            render3dScale: render3dScale, fpsLimit: fps, cloneID: cloneID)
        gameVC.modalPresentationStyle = .fullScreen
        gameVC.sessionLibrary = self
        gameVC.startupRequestedAt = launchRequestedAt
        managedGames.append(gameVC)
        presentGame(gameVC, reason: "game launching")
    }
}
