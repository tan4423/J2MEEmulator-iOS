//
//  SceneDelegate.swift
//  J2MEEmulator
//
//  Created by Alexander Goremykin on 19.03.2026.
//

import UIKit
import Darwin

/// Forwards orientation queries to the top view controller
private class OrientationNavigationController: UINavigationController {
    // A full-screen game owns its own bar. During the dismiss/present gap
    // the library owns the policy, not the navigation controller default.
    override var childForStatusBarHidden: UIViewController? { topViewController }
    override var supportedInterfaceOrientations: UIInterfaceOrientationMask {
        topViewController?.supportedInterfaceOrientations ?? .portrait
    }
}

// Bounded, event-driven evidence; a notification not delivered while the
// process is suspended is not an observation. No timers or wake requests.
struct JarBoxPowerEvidence {
    private(set) var worstThermal = -1
    private(set) var lowPowerSeen = false
    private(set) var powerChanges = 0
    private(set) var thermalChanges = 0
    private var previousLowPower: Bool?
    private var previousThermal: Int?
    mutating func observe(thermal: Int, lowPower: Bool) {
        if thermal >= 0 {
            worstThermal = max(worstThermal, thermal)
            if let previousThermal, previousThermal != thermal { thermalChanges += 1 }
            previousThermal = thermal
        }
        if let previousLowPower, previousLowPower != lowPower { powerChanges += 1 }
        previousLowPower = lowPower
        lowPowerSeen = lowPowerSeen || lowPower
    }
    var log: String {
        "worst_thermal_observed=\(worstThermal),low_power_seen=\(lowPowerSeen ? 1 : 0),power_changes_observed=\(powerChanges),thermal_changes_observed=\(thermalChanges)"
    }
}

// Two full app runs, no size rotation within either run. Serial queue only.
nonisolated final class JarBoxFlightStore {
    let directory: URL
    private let fm = FileManager.default
    private var current: URL { directory.appendingPathComponent("current.log") }
    private var previous: URL { directory.appendingPathComponent("previous.log") }
    init(directory: URL) { self.directory = directory }

    // A killed/suspended process cannot reliably execute termination callbacks.
    // On next launch atomically replace the old previous run with the old current.
    func beginRun() throws {
        try fm.createDirectory(at: directory, withIntermediateDirectories: true)
        #if os(iOS)
        var folder = directory
        var values = URLResourceValues()
        values.isExcludedFromBackup = true
        try? folder.setResourceValues(values)
        #endif
        if fm.fileExists(atPath: current.path) {
            let result = current.path.withCString { src in
                previous.path.withCString { dst in rename(src, dst) }
            }
            guard result == 0 else { throw NSError(domain: NSPOSIXErrorDomain, code: Int(errno)) }
        }
    }
    func append(_ line: String, durable: Bool) throws {
        let data = Data((line + "\n").utf8)
        try fm.createDirectory(at: directory, withIntermediateDirectories: true)
        if !fm.fileExists(atPath: current.path) {
            #if os(iOS)
            let attributes: [FileAttributeKey: Any] = [.protectionKey: FileProtectionType.completeUntilFirstUserAuthentication]
            #else
            let attributes: [FileAttributeKey: Any] = [:]
            #endif
            guard fm.createFile(atPath: current.path, contents: nil, attributes: attributes) else {
                throw CocoaError(.fileWriteUnknown)
            }
        }
        let file = try FileHandle(forWritingTo: current)
        defer { try? file.close() }
        try file.seekToEnd()
        try file.write(contentsOf: data)
        if durable { try file.synchronize() }
    }
    // Export on the same queue as append. Stream the two runs in bounded chunks.
    func exportFile(prefix: String, includePrevious: Bool) throws -> URL {
        let url = fm.temporaryDirectory.appendingPathComponent("JarBox-Flight-\(UUID().uuidString).txt")
        guard fm.createFile(atPath: url.path, contents: nil) else {
            throw CocoaError(.fileWriteUnknown)
        }
        do {
            let output = try FileHandle(forWritingTo: url)
            defer { try? output.close() }
            try output.write(contentsOf: Data(prefix.utf8))
            let sources = includePrevious ? [("PREVIOUS APP RUN", previous), ("CURRENT APP RUN", current)] : [("CURRENT APP RUN", current)]
            for (label, source) in sources {
                try output.write(contentsOf: Data(("\n\n--- " + label + " ---\n").utf8))
                guard fm.fileExists(atPath: source.path) else {
                    try output.write(contentsOf: Data("unavailable\n".utf8))
                    continue
                }
                let input = try FileHandle(forReadingFrom: source)
                defer { try? input.close() }
                while let chunk = try input.read(upToCount: 256 * 1024), !chunk.isEmpty {
                    try output.write(contentsOf: chunk)
                }
            }
            try output.synchronize()
            return url
        } catch {
            try? fm.removeItem(at: url)
            throw error
        }
    }
    // Only these journal files. Never remove the parent directory or game data.
    func clear() throws {
        for url in [previous, current] where fm.fileExists(atPath: url.path) {
            try fm.removeItem(at: url)
        }
    }
}

nonisolated struct JarBoxFlightPolicy {
    private var lastWall: UInt64 = 0
    private var lastCPU: UInt64 = 0
    private var lastValid = false
    private var lastSaved: UInt64 = 0
    private var lastSignature = ""
    mutating func observe(wall: UInt64, cpu: UInt64, valid: Bool, signature: String,
                          urgent: Bool) -> (percent: Double?, gap: UInt64, save: Bool) {
        let gap = lastWall > 0 && wall > lastWall ? wall - lastWall : 0
        let percent: Double? = valid && lastValid && gap > 0 && cpu >= lastCPU
            ? Double(cpu - lastCPU) * 100 / Double(gap) : nil
        let high = (percent ?? 0) >= 60
        let changed = signature != lastSignature
        let due = lastSaved == 0 || wall < lastSaved || wall - lastSaved >= 60_000_000_000
        let save = high || urgent || changed || due || gap > 15_000_000_000
        lastWall = wall
        lastCPU = cpu
        lastValid = valid
        lastSignature = signature
        if save { lastSaved = wall }
        return (percent, gap, save)
    }
}

// All mutable state and disk I/O are confined to queue. No game payloads.
nonisolated final class JarBoxFlightRecorder: @unchecked Sendable {
    static let shared = JarBoxFlightRecorder()
    private let queue = DispatchQueue(label: "app.jarbox.flight", qos: .utility)
    private let run = UUID().uuidString
    private let store: JarBoxFlightStore
    private var sequence: UInt64 = 0
    private var writeFailures = 0
    private var build = "unknown"
    private var perf = "unknown"
    private var booted = false
    private var storeReady = false
    private init() {
        let root = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first
            ?? FileManager.default.temporaryDirectory
        store = JarBoxFlightStore(directory: root.appendingPathComponent("JarBoxFlight-v1", isDirectory: true))
    }
    private func write(_ content: String, durable: Bool = true) {
        sequence &+= 1
        let line = "run=\(run) build=\(build) perf=\(perf) seq=\(sequence) epoch=\(Date().timeIntervalSince1970) " + content
        guard storeReady else { writeFailures += 1; return }
        do { try store.append(line, durable: durable) }
        catch { writeFailures += 1 }
    }
    func event(_ name: String, token: UInt64 = 0) {
        queue.async {
            self.write("event=\(name) token=\(token)")
        }
    }
    func boot(build: String, model: String, os: String) {
        queue.async {
            guard !self.booted else { return }
            self.booted = true
            // Preserve the whole last app run; never rotate during a run.
            do { try self.store.beginRun(); self.storeReady = true }
            catch { self.writeFailures += 1 }
            self.sequence = 0
            self.build = build
            self.perf = Bundle.main.object(forInfoDictionaryKey: "JarBoxPerfProfile") as? String ?? "unknown"
            self.write("event=boot schema=2 device=\(model) ios=\(os) ram=\(ProcessInfo.processInfo.physicalMemory)")
        }
    }
    func recordReport(kind: String, report: String) {
        queue.async {
            self.write("event=report_begin kind=\(kind)\n" + report + "\nevent=report_end kind=\(kind)")
        }
    }
    func nativeSample(_ line: String) {
        queue.async {
            self.write(line, durable: false)
        }
    }
    func combatSample(token: UInt64, line: String) {
        queue.async {
            self.write("event=combat_sample token=\(token) " + line, durable: false)
        }
    }
    func export(extra: String, fullHistory: Bool = true, completion: @escaping @Sendable (URL?) -> Void) {
        queue.async {
            self.write("event=manual_export")
            let scope = fullHistory ? "previous_and_current" : "current_run"
            let header = "JarBox Flight Recorder v2\nexport_scope=\(scope) run=\(self.run)\nwrite_failures_this_run=\(self.writeFailures) store_ready=\(self.storeReady ? 1 : 0)\ncombat=all observed canonical player samples; per token; gaps may be suspension\n"
            do {
                completion(try self.store.exportFile(prefix: extra + "\n\n" + header, includePrevious: fullHistory))
            } catch {
                self.writeFailures += 1
                completion(nil)
            }
        }
    }
    func clearHistory(completion: @escaping @Sendable (Bool) -> Void) {
        queue.async {
            do {
                try self.store.clear()
                self.storeReady = true
                self.write("event=history_cleared")
                completion(true)
            } catch {
                self.writeFailures += 1
                completion(false)
            }
        }
    }
}

// Copy the stack-backed native sample before returning to the game worker.
@_cdecl("jarbox_flight_combat_sample")
nonisolated func jarbox_flight_combat_sample(_ token: UInt64, _ line: UnsafePointer<CChar>?) {
    guard token != 0, let line else { return }
    JarBoxFlightRecorder.shared.combatSample(token: token, line: String(cString: line))
}

@_cdecl("jarbox_flight_startup_sample")
nonisolated func jarbox_flight_startup_sample(_ token: UInt64, _ line: UnsafePointer<CChar>?) {
    guard token != 0, let line else { return }
    let uptime = ProcessInfo.processInfo.systemUptime
    JarBoxFlightRecorder.shared.nativeSample("event=startup_java token=\(token) uptime_ms=\(String(format: "%.3f", uptime * 1000)) " + String(cString: line))
}
@_cdecl("jarbox_flight_health_sample")
nonisolated func jarbox_flight_health_sample(_ token: UInt64, _ line: UnsafePointer<CChar>?) {
    guard token != 0, let line else { return }
    JarBoxFlightRecorder.shared.nativeSample("event=health_gc_sample token=\(token) " + String(cString: line))
}
@_cdecl("jarbox_flight_audio_sample")
nonisolated func jarbox_flight_audio_sample(_ line: UnsafePointer<CChar>?) {
    guard let line else { return }
    JarBoxFlightRecorder.shared.nativeSample(String(cString: line))
}

// Main-actor, process-wide diagnostic. No timer, background task or audio
// is started here. Retained values contain tokens and counters, not VM pointers.
@MainActor enum JarBoxBackgroundDiagnostics {
    static func healthEvents(_ h: JarBoxGameHealth, scope: String) -> String {
        let net: [(String, JarBoxHealthEvent)] = [
            ("rx_timeout",h.rx_timeout),
            ("rx_terminal",h.rx_terminal),
            ("tx_terminal",h.tx_terminal),
            ("connect_failure",h.connect_failure),
            ("rx_wait_long",h.rx_wait_long),
            ("rx_resume_ms",h.rx_resume_ms),
            ("gc_gate_ms",h.gc_gate_ms)]
        let game: [(String, JarBoxHealthEvent)] = [
            ("stone_s0",h.stone_s0),
            ("stone_s1",h.stone_s1),
            ("stone_s2",h.stone_s2),
            ("stone_s3",h.stone_s3),
            ("stone_ready_flag",h.stone_ready_flag),
            ("auto_mode",h.auto_mode),
            ("map_id",h.map_id),
            ("route_on",h.route_on),
            ("route_off",h.route_off),
            ("map_loading_on",h.map_loading_on),
            ("map_loading_off",h.map_loading_off),
            ("route_begin",h.route_begin),
            ("route_ok",h.route_ok),
            ("route_fail",h.route_fail),
            ("route_exception",h.route_exception),
            ("map_wait_begin",h.map_wait_begin),
            ("map_wait_end",h.map_wait_end),
            ("stone_submit_begin",h.stone_submit_begin),
            ("stone_submit_end",h.stone_submit_end),
            ("stone_reply_begin",h.stone_reply_begin),
            ("stone_reply_ok",h.stone_reply_ok),
            ("stone_reply_fail",h.stone_reply_fail),
            ("stone_reply_exception",h.stone_reply_exception),
            ("auto_gate_ready",h.auto_gate_ready),
            ("auto_gate_blocked",h.auto_gate_blocked),
            ("auto_gate_exception",h.auto_gate_exception),
            ("auto_strategy_exception",h.auto_strategy_exception),
            ("skill_q_return",h.skill_q_return),
            ("skill_q_exception",h.skill_q_exception),
            ("combat_service_return",h.combat_service_return),("combat_service_exception",h.combat_service_exception),
            ("combat_auto_a",h.combat_auto_a),("combat_auto_n",h.combat_auto_n),
            ("combat_direct_exception",h.combat_direct_exception),("combat_e4_ready",h.combat_e4_ready),
            ("combat_e4_blocked",h.combat_e4_blocked),("combat_e4_exception",h.combat_e4_exception),
            ("combat_fs",h.combat_fs),("combat_bang",h.combat_bang)]
        func render(_ pairs: [(String, JarBoxHealthEvent)]) -> String {
            pairs.map { name, e in
                let last = e.last == 0 ? "unobserved" : "\(e.last >> 16):\(Int16(bitPattern: UInt16(truncatingIfNeeded: e.last)))"
                return "\(name)=\(e.count):\(last)"
            }.joined(separator: ",")
        }
        func bins(_ hist: JarBoxLatencyHistogram) -> String {
            withUnsafeBytes(of: hist.bins) { raw in
                raw.bindMemory(to: UInt64.self).map { String($0) }.joined(separator: ":")
            }
        }
        let latency = "\nnet_latency_\(scope):schema=1,us_bounds=1:2:5:10:20:50:100:250:500:1000:2000:5000:10000:20000:50000:over" +
            ",rx_resume=\(bins(h.rx_resume_latency)),tx_native=\(bins(h.tx_native_latency)),gc_gate=\(bins(h.gc_gate_latency))"
        return "health_events_\(scope):schema=2,count:last_monotonic_ms:value,exact_nick=\(h.exact_nick)," + render(net) + latency +
            (h.exact_nick != 0 ? "\nhealth_nick_\(scope):" + render(game) : "\nhealth_nick_\(scope)=unavailable")
    }


    // Explicit paired measurement. Uses the existing owner-leased snapshots
    // and semantic trace; no new worker, timer, game mutation or QoS policy.
    private static var abStarts: [UInt64: JarBoxBackgroundSample] = [:]
    private static var abA: [UInt64: JarBoxCpuWindow] = [:]
    private static var abModeStarts: [UInt64: UInt64] = [:]
    private static var abTokens: [UInt64] = []
    private static var abOwner: UInt64 = 0
    private static var abWaiting = false
    private static var abValid = false
    private static var abReport = ""
    private static var abPowerChanged = false

    private static func runningTokens() -> [UInt64] {
        var tokens = [UInt64](repeating: 0, count: 64)
        let capacity = Int32(tokens.count)
        let count = tokens.withUnsafeMutableBufferPointer {
            jvm_bridge_background_tokens($0.baseAddress, capacity)
        }
        return Array(tokens.prefix(max(0, min(Int(count), tokens.count))).filter { $0 != 0 }).sorted()
    }
    static func startAB(owner: UInt64) {
        guard entered == nil, jvm_bridge_scene_is_active() != 0,
              owner != 0, owner == jvm_bridge_visible_session_token() else { return }
        for token in abStarts.keys {
            var ignored = JarBoxBackgroundSample()
            _ = jvm_bridge_background_sample(token, 0, &ignored)
        }
        abStarts.removeAll()
        abA.removeAll()
        abModeStarts.removeAll()
        abTokens = runningTokens()
        abOwner = owner
        abWaiting = false
        abValid = abTokens.contains(owner)
        abPowerChanged = false
        abReport = "JarBox Effectiveness A/B v1\nbuild=\(build)\ntrial=\(UUID().uuidString)\nstatus=FOREGROUND_STARTED\nselected_token=\(owner),tokens=\(abTokens)\n" + environmentLine("A_begin")
        for token in abTokens {
            var p = JarBoxBackgroundSample()
            if jvm_bridge_background_sample(token, 1, &p) != 0 {
                abStarts[token] = p
                var history = JarBoxCpuSnapshot()
                if jvm_bridge_cpu_snapshot_for_token(token, &history) != 0 && history.current.valid != 0 {
                    abModeStarts[token] = history.current.start_ns
                } else { abValid = false }
                if (token == owner && p.mode != 0) || (token != owner && p.mode == 0) { abValid = false }
            } else { abValid = false }
        }
        if abStarts.isEmpty { abReport += "\nstatus=INVALID_NO_START_SNAPSHOT" }
        JarBoxFlightRecorder.shared.event("ab_foreground_started", token: owner)
    }
    private static func cadence(_ label: String, _ p: JarBoxBackgroundProgress, valid: Bool, count: UInt64) -> String {
        guard valid, p.end_ns >= p.start_ns else { return "\(label)=unavailable" }
        let bins = withUnsafeBytes(of: p.gap_bins) { Array($0.bindMemory(to: UInt64.self)) }
        let bounds = [10,20,30,40,50,75,100,150,200,250,350,500,750,1000,2000]
        let n = bins.reduce(UInt64(0), +)
        func quantile(_ percent: UInt64) -> String {
            guard n > 0 else { return "unavailable" }
            let rank = (n * percent + 99) / 100
            var sum: UInt64 = 0
            for (i, value) in bins.enumerated() {
                sum += value
                if sum >= rank { return i < bounds.count ? String(bounds[i]) : ">2000" }
            }
            return "unavailable"
        }
        func ms(_ value: UInt64) -> String { String(format: "%.3f", Double(value) / 1e6) }
        let first = p.samples > 0 && p.first_ns >= p.start_ns ? ms(p.first_ns - p.start_ns) : "unavailable"
        let tail = p.samples > 0 && p.end_ns >= p.last_ns ? ms(p.end_ns - p.last_ns) : "unavailable"
        let interior = n > 0 ? ms(p.interior_max_ns) : "unavailable"
        let coverage = count > 0 ? String(format: "%.2f", Double(p.samples) * 100 / Double(count)) : "unavailable"
        return "\(label):trace_samples=\(p.samples),count_delta=\(count),coverage_pct=\(coverage),interior_intervals=\(n),p50_ms_upper=\(quantile(50)),p95_ms_upper=\(quantile(95)),p99_ms_upper=\(quantile(99)),interior_max_ms=\(interior),first_gap_ms=\(first),tail_gap_ms=\(tail),window_max_ms=\(ms(p.max_gap_ns))"
    }
    private static func abWindow(_ name: String, token: UInt64, before: JarBoxBackgroundSample, after: JarBoxBackgroundSample, window: JarBoxCpuWindow) -> String {
        guard window.valid != 0, window.elapsed_ns > 0,
              before.cpu.health.profile == after.cpu.health.profile else { return "\(name):token=\(token),status=unavailable" }
        let h = window.health
        let seconds = Double(window.elapsed_ns)/1e9
        let rate: (UInt64) -> String = { String(format: "%.3f", Double($0)/seconds) }
        let known = h.profile >= 1 && h.profile <= 4
        let world = h.profile == 2
        let cpu = window.threads_ok != 0 ? String(format: "%.3f", Double(window.java_ns)/Double(window.elapsed_ns)*100) : "unavailable"
        let process = window.process_ok != 0 ? String(format: "%.3f", Double(window.process_ns)/Double(window.elapsed_ns)*100) : "unavailable"
        var lines = ["\(name):token=\(token),profile=\(h.profile),seconds=\(seconds),mode_start=\(before.mode),mode_end=\(after.mode),world_s=\(world ? rate(h.world_ticks) : "unavailable"),auto_s=\(world ? rate(h.auto_calls) : "unavailable"),character_s=\(known ? rate(h.character_updates) : "unavailable"),queue_s=\(known ? rate(h.queue_calls) : "unavailable"),rx_ops_s=\(rate(h.rx_ops)),tx_ops_s=\(rate(h.tx_ops)),rx_bytes_s=\(rate(h.rx_bytes)),tx_bytes_s=\(rate(h.tx_bytes)),rx_end_or_error=\(h.rx_end_or_error),tx_error=\(h.tx_error),connects_ok=\(h.connects_ok),connects_failed=\(h.connects_failed),java_cpu_pct=\(cpu),process_cpu_pct_not_additive=\(process)"]
        if world {
            lines.append(cadence("\(name)_world", after.world_progress, valid: before.world_trace_ok != 0 && after.world_trace_ok != 0, count: h.world_ticks))
            lines.append(cadence("\(name)_auto", after.auto_progress, valid: before.auto_trace_ok != 0 && after.auto_trace_ok != 0, count: h.auto_calls))
        }
        if h.exact_nick != 0 {
            let gate = h.auto_gate_ready.count + h.auto_gate_blocked.count
            let ready = gate > 0 ? String(format: "%.2f", Double(h.auto_gate_ready.count)*100/Double(gate)) : "unavailable"
            let strategy = h.auto_gate_ready.count > 0 ? String(format: "%.3f", Double(h.auto_calls)/Double(h.auto_gate_ready.count)) : "unavailable"
            lines.append("\(name)_nick_opportunity:token=\(token),gate_ready_pct=\(ready),ready_checks_s=\(rate(h.auto_gate_ready.count)),blocked_checks_s=\(rate(h.auto_gate_blocked.count)),strategy_per_ready_check=\(strategy),skill_q_return_s=\(rate(h.skill_q_return.count)),strategy_exception=\(h.auto_strategy_exception.count),interpretation=gate_checks_not_unique_actions_or_server_results")
        }
        lines.append(healthEvents(h, scope: name))
        // Last state observation may predate this window. Keep timestamps.
        lines.append(healthEvents(after.cpu.health, scope: name + "_end_cumulative"))
        return lines.joined(separator: "\n")
    }
    static func finishABForeground() {
        guard !abStarts.isEmpty else { return }
        abValid = abValid && abTokens == runningTokens() && abOwner == jvm_bridge_visible_session_token()
        abReport += "\n" + environmentLine("A_end")
        for token in abTokens {
            var after = JarBoxBackgroundSample()
            let ok = jvm_bridge_background_sample(token, 0, &after) != 0
            guard let before = abStarts[token], ok else {
                abValid = false
                abReport += "\nA:token=\(token),status=missing_snapshot"
                continue
            }
            let w = jarbox_cpu_window(before.cpu, after.cpu, before.mode)
            // Detect a mode change even if the user returned to the same tab.
            var history = JarBoxCpuSnapshot()
            let historyOK = jvm_bridge_cpu_snapshot_for_token(token, &history) != 0
            // Compare mode-history clocks only with the same clock domain.
            let modeChanged = !historyOK || history.current.valid == 0 || abModeStarts[token] != history.current.start_ns
            if w.valid == 0 || before.mode != after.mode || modeChanged || before.cpu.health.profile != after.cpu.health.profile { abValid = false }
            abA[token] = w
            abReport += "\n" + abWindow("A", token: token, before: before, after: after, window: w)
        }
        abStarts.removeAll()
        abModeStarts.removeAll()
        abWaiting = true
        abReport += "\nstatus=WAITING_BACKGROUND"
        JarBoxFlightRecorder.shared.event("ab_foreground_finished", token: abOwner)
    }
    static func cancelABIfNoBackground() {
        if abWaiting && entered == nil {
            abWaiting = false
            abReport += "\nstatus=INVALID_NO_BACKGROUND_TRANSITION"
            JarBoxFlightRecorder.shared.recordReport(kind: "effectiveness_ab", report: abReport)
            abA.removeAll()
        }
    }
    private static func abRatio(_ token: UInt64, _ b: JarBoxCpuWindow) -> String {
        guard let a = abA[token], a.valid != 0, b.valid != 0, a.elapsed_ns > 0, b.elapsed_ns > 0,
              a.health.profile == b.health.profile else { return "AB:token=\(token),status=unavailable" }
        func ratio(_ x: UInt64, _ y: UInt64) -> String {
            guard x > 0 else { return "unavailable" }
            return String(format: "%.2f", Double(y)/Double(x)*Double(a.elapsed_ns)/Double(b.elapsed_ns)*100)
        }
        let h = a.health, j = b.health, known = h.profile >= 1 && h.profile <= 4
        let world = h.profile == 2 ? ratio(h.world_ticks,j.world_ticks) : "unavailable"
        let auto = h.profile == 2 ? ratio(h.auto_calls,j.auto_calls) : "unavailable"
        let character = known ? ratio(h.character_updates,j.character_updates) : "unavailable"
        let queue = known ? ratio(h.queue_calls,j.queue_calls) : "unavailable"
        return "AB:token=\(token),role_A=\(token == abOwner ? "visible" : "hidden"),A_seconds=\(Double(a.elapsed_ns)/1e9),B_seconds=\(Double(b.elapsed_ns)/1e9),world_B_over_A_pct=\(world),auto_B_over_A_pct=\(auto),character_B_over_A_pct=\(character),queue_B_over_A_pct=\(queue),rx_bytes_B_over_A_pct=\(ratio(h.rx_bytes,j.rx_bytes)),tx_bytes_B_over_A_pct=\(ratio(h.tx_bytes,j.tx_bytes)),interpretation=observed_execution_not_combat_or_exp"
    }

    private static let key = "jarbox.background.report.v1"
    private static let incidentKey = "jarbox.background.incidents.v1"
    private static var entered: Date?
    private static var visible: UInt64 = 0
    private static var starts: [(UInt64, JarBoxBackgroundSample?)] = []
    private static var audioStart = JarBoxBackgroundAudioSnapshot()
    private static var environmentStart = ""
    private static var energyStart = ""
    private static var powerEvidence = JarBoxPowerEvidence()
    private static var observers: [NSObjectProtocol] = []
    private static func thermalCode() -> Int {
        switch ProcessInfo.processInfo.thermalState {
        case .nominal: return 0
        case .fair: return 1
        case .serious: return 2
        case .critical: return 3
        @unknown default: return -1
        }
    }
    private static func machineIdentifier() -> String {
        var info = utsname()
        guard uname(&info) == 0 else { return "unknown" }
        let capacity = MemoryLayout.size(ofValue: info.machine)
        return withUnsafePointer(to: &info.machine) {
            $0.withMemoryRebound(to: CChar.self, capacity: capacity) { String(cString: $0) }
        }
    }
    private static func environmentLine(_ label: String) -> String {
        // Battery monitoring is a shared UIKit setting used by existing
        // dashboards/audits. Borrow synchronously and restore immediately;
        // never hold a competing lease across background transitions.
        let device = UIDevice.current
        let previous = device.isBatteryMonitoringEnabled
        if !previous { device.isBatteryMonitoringEnabled = true }
        defer { if !previous { device.isBatteryMonitoringEnabled = false } }
        let level = device.batteryLevel
        let battery = level >= 0 && level <= 1 ? String(Int((level * 100).rounded())) : "unknown"
        let state: String
        switch device.batteryState {
        case .unplugged: state = "unplugged"
        case .charging: state = "charging"
        case .full: state = "full"
        default: state = "unknown"
        }
        let info = ProcessInfo.processInfo
        var available: UInt64 = 0
        let memoryState = jvm_bridge_memory_state(&available)
        return "environment_\(label):battery_percent=\(battery),battery_state=\(state),low_power=\(info.isLowPowerModeEnabled ? 1 : 0),thermal=\(thermalCode()),headroom_bytes=\(available),memory_state=\(memoryState)"
    }
    static func installEnvironmentObservers() {
        guard observers.isEmpty else { return }
        // Keep all exported diagnostics scoped to the current app process.
        UserDefaults.standard.removeObject(forKey: key)
        UserDefaults.standard.removeObject(forKey: incidentKey)
        _ = JarBoxGameStorage.auditRunStartMillis
        JarBoxFlightRecorder.shared.boot(build: build, model: machineIdentifier(), os: UIDevice.current.systemVersion)
        let center = NotificationCenter.default
        for name in [ProcessInfo.thermalStateDidChangeNotification, Notification.Name.NSProcessInfoPowerStateDidChange] {
            observers.append(center.addObserver(forName: name, object: nil, queue: nil) { _ in
                DispatchQueue.main.async { JarBoxBackgroundDiagnostics.environmentChanged() }
            })
        }
    }
    private static func environmentChanged() {
        JarBoxFlightRecorder.shared.event("power_or_thermal_change")
        if !abStarts.isEmpty || abWaiting { abPowerChanged = true }
        if entered != nil {
            powerEvidence.observe(thermal: thermalCode(), lowPower: ProcessInfo.processInfo.isLowPowerModeEnabled)
        }
        // Revalidate on both Low Power Mode and thermal transitions. Native
        // policy preserves critical-thermal suppression and retries on recovery.
        j2me_audio_background_revalidate()
    }
    private static func audioLine(_ name: String, _ a: JarBoxBackgroundAudioSnapshot) -> String {
        let state = "requested=\(a.requested),playing=\(a.playing),interrupted=\(a.interrupted),policy=\(a.policy),reason=\(a.reason)"
        let counts = "starts=\(a.starts),stops=\(a.stops),interruptions=\(a.interruptions),route_changes=\(a.route_changes),media_resets=\(a.media_resets),failures=\(a.failures)"
        let volume = "volume_percent=\(a.volume_percent),player_volume_percent=\(a.player_volume_percent),volume_changes=\(a.volume_changes)"
        let recovery = "retry_pending=\(a.retry_pending),retry_attempts=\(a.retry_attempts),retry_total=\(a.retry_total),suspended_deactivations=\(a.suspended_deactivations),resume_without_should_resume=\(a.resume_without_should_resume),route_suppressed=\(a.route_suppressed),thermal_suppressed=\(a.thermal_suppressed),session_ready=\(a.session_ready),session_category=\(a.session_category),last_error_stage=\(a.last_error_stage),last_error_code=\(a.last_error_code)"
        return "audio_\(name):" + state + "," + counts + "," + recovery + "," + volume
    }
    private static var build: String {
        Bundle.main.object(forInfoDictionaryKey: "JarBoxBuildCommit") as? String ?? "unknown"
    }
    private static func save(_ report: String) {
        UserDefaults.standard.set(report, forKey: key)
        JarBoxFlightRecorder.shared.recordReport(kind: "background", report: report)
        NSLog("%@", report)
    }
    static func begin() {
        guard entered == nil else { return }
        visible = jvm_bridge_visible_session_token()
        var tokens = [UInt64](repeating: 0, count: 64)
        let capacity = Int32(tokens.count)
        let count = tokens.withUnsafeMutableBufferPointer {
            jvm_bridge_background_tokens($0.baseAddress, capacity)
        }
        // Do not overwrite the previous game report when an empty library
        // is backgrounded (including after an interrupted/relaunched app).
        guard count > 0 else { return }
        entered = Date()
        audioStart = j2me_audio_background_snapshot()
        environmentStart = environmentLine("begin")
        powerEvidence = JarBoxPowerEvidence()
        powerEvidence.observe(thermal: thermalCode(), lowPower: ProcessInfo.processInfo.isLowPowerModeEnabled)
        starts = tokens.prefix(max(0, min(Int(count), tokens.count))).filter { $0 != 0 }.map { token in
            var point = JarBoxBackgroundSample()
            let ok = jvm_bridge_background_sample(token, 1, &point) != 0
            return (token, ok ? point : nil)
        }
        let ids = starts.map { String($0.0) }.joined(separator: ",")
        energyStart = starts.map { energyLine($0.0, "begin") }.joined(separator: "\n")
        if abWaiting {
            if abTokens != starts.map({ $0.0 }).sorted() || visible != abOwner { abValid = false }
            abReport += "\n" + environmentStart + "\n" + audioLine("B_begin", audioStart)
        }
        save("JarBox Background v1\nbuild=\(build)\nstatus=INCOMPLETE_NO_RESUME_RECORDED\nentered=\(entered!)\nvisible_token=\(visible)\ntokens=\(ids)\n\(audioLine("begin", audioStart))\n\(environmentStart)\n\(energyStart)")
    }
    private static func energyLine(_ token: UInt64, _ phase: String) -> String {
        var state = JarBoxTreoSnapshot()
        guard jvm_bridge_energy_status_for_token(token, &state) != 0 else {
            return "qos_\(phase):token=\(token),unavailable"
        }
        let java = "\(state.energy_java_utility)/\(state.energy_java_live)"
        let gc = "\(state.energy_gc_utility)/\(state.energy_gc_live)"
        let runner = "\(state.energy_runner_utility)/\(state.energy_runner_live)"
        return "qos_\(phase):token=\(token),target=background,sleep=\(state.sleep_requested),java=\(java),gc=\(gc),runner=\(runner),idle=\(state.energy_idle),pending=\(state.energy_pending),error=\(state.energy_error_live),normal=\(state.energy_normal),utility=\(state.energy_utility_other),unknown=\(state.energy_unknown)"
    }
    private static func delta(_ a: UInt64, _ b: UInt64) -> String {
        b >= a ? String(b - a) : "unavailable"
    }
    static func end() {
        guard let startDate = entered else { return }
        entered = nil
        let seconds = Date().timeIntervalSince(startDate)
        powerEvidence.observe(thermal: thermalCode(), lowPower: ProcessInfo.processInfo.isLowPowerModeEnabled)
        var lines = ["JarBox Background v1", "build=\(build)", "status=RETURNED",
                     "device_model=\(machineIdentifier()),ios=\(UIDevice.current.systemVersion),physical_ram_bytes=\(ProcessInfo.processInfo.physicalMemory)",
                     environmentStart, environmentLine("end"), energyStart, "power_observations:" + powerEvidence.log,
                     "source=\(visible == 0 ? "library" : "game")", "visible_token=\(visible)",
                     "wall_seconds=\(seconds)", "sessions=\(starts.count)",
                     audioLine("begin", audioStart),
                     audioLine("end", j2me_audio_background_snapshot())]
        var paired: [String] = []
        if abWaiting { abValid = abValid && abTokens == runningTokens() }
        for (token, before) in starts {
            lines.append(energyLine(token, "end"))
            var after = JarBoxBackgroundSample()
            let ok = jvm_bridge_background_sample(token, 0, &after) != 0
            guard let before, ok else {
                if abWaiting { abValid = false }
                let stillActive = jvm_bridge_session_is_active_for_token(token) != 0
                lines.append("token=\(token),status=\(stillActive ? "unavailable" : "retired"),start_sample=\(before == nil ? 0 : 1),end_sample=\(ok ? 1 : 0)")
                continue
            }
            let p = after.progress
            let valid = before.trace_ok != 0 && after.trace_ok != 0 && p.start_ns != 0
            let cpu = jarbox_cpu_window(before.cpu, after.cpu, before.mode)
            let h = cpu.health
            if abWaiting {
                if cpu.valid == 0 || before.mode == 0 || after.mode == 0 || before.cpu.health.profile != after.cpu.health.profile { abValid = false }
                paired.append(abWindow("B", token: token, before: before, after: after, window: cpu))
                paired.append(abRatio(token, cpu))
            }
            let status = cpu.valid == 0 ? "health_window_unavailable" :
                h.profile == 2 && h.world_ticks > 0 ? "world_updates_observed" :
                h.profile == 2 ? "no_world_updates_observed" :
                h.profile >= 1 && h.profile <= 4 && h.character_updates > 0 ? "character_updates_observed" :
                "semantic_tick_unavailable"
            let first = valid && p.samples > 0 ? delta(p.start_ns, p.first_ns) : "unavailable"
            let last = valid && p.samples > 0 ? delta(p.start_ns, p.last_ns) : "unavailable"
            lines.append("token=\(token),status=\(status),mode_before=\(before.mode),mode_after=\(after.mode),family=\(after.family),canvas=\(after.canvas)")
            lines.append("legacy_repaint_trace_elapsed_ns=\(valid ? delta(p.start_ns,p.end_ns) : "unavailable"),samples=\(p.samples),first_offset_ns=\(first),last_offset_ns=\(last),max_observed_gap_ns=\(valid ? String(p.max_gap_ns) : "unavailable")")
            let duration = Double(cpu.elapsed_ns)/1e9
            let rate: (UInt64) -> String = { n in duration > 0 ? String(format: "%.2f",Double(n)/duration) : "unavailable" }
            let semantic = h.profile == 2 && cpu.valid != 0
            let supported = h.profile >= 1 && h.profile <= 4 && cpu.valid != 0
            lines.append("health:profile=\(h.profile),world_ticks=\(semantic ? String(h.world_ticks) : "unavailable"),world_ticks_s=\(semantic ? rate(h.world_ticks) : "unavailable"),screen_updates_s=\(semantic ? rate(h.screen_updates) : "unavailable"),auto_strategy_calls=\(semantic ? String(h.auto_calls) : "unavailable"),auto_strategy_calls_s=\(semantic ? rate(h.auto_calls) : "unavailable"),character_updates=\(supported ? String(h.character_updates) : "unavailable"),queue_calls=\(supported ? String(h.queue_calls) : "unavailable"),rx_ops=\(h.rx_ops),tx_ops=\(h.tx_ops),rx_bytes=\(h.rx_bytes),tx_bytes=\(h.tx_bytes),rx_end_or_error=\(h.rx_end_or_error),tx_error=\(h.tx_error),connects_ok=\(h.connects_ok),connects_failed=\(h.connects_failed)")
            if cpu.valid != 0 {
                lines.append(healthEvents(h, scope: "background_delta"))
                lines.append(healthEvents(after.cpu.health, scope: "background_end_cumulative"))
                lines.append("health_monotonic_window_ms=\(p.start_ns/1_000_000):\(p.end_ns/1_000_000),trace_valid=\(valid ? 1 : 0)")
            }
            let worldValid = semantic && before.world_trace_ok != 0 && after.world_trace_ok != 0
            let autoValid = semantic && before.auto_trace_ok != 0 && after.auto_trace_ok != 0
            let w = after.world_progress, a = after.auto_progress
            lines.append("world_trace_samples=\(worldValid ? String(w.samples) : "unavailable"),world_gap_max_ns=\(worldValid ? String(w.max_gap_ns) : "unavailable"),auto_trace_samples=\(autoValid ? String(a.samples) : "unavailable"),auto_gap_max_ns=\(autoValid ? String(a.max_gap_ns) : "unavailable"),gap_includes_scene_boundaries=1")
            lines.append("requests_delta=\(delta(before.cpu.requests,after.cpu.requests)),skips_delta=\(delta(before.cpu.skips,after.cpu.skips)),cpu_valid=\(cpu.threads_ok),runner_cpu_ns=\(cpu.runner_ns),java_cpu_ns=\(cpu.java_ns),gc_cpu_ns=\(cpu.gc_ns),sample_errors=\(cpu.sample_errors)")
            // Process CPU includes every JVM and app/audio/UI overhead.
            // It overlaps across token windows: never sum these values.
            lines.append("gc_cycles_delta=\(delta(before.cpu.gc_cycles,after.cpu.gc_cycles)),gc_aborts_delta=\(delta(before.gc_aborts,after.gc_aborts)),process_cpu_valid=\(cpu.process_ok),process_cpu_ns=\(cpu.process_ns)")
        }
        if abWaiting {
            abReport += "\n" + environmentLine("B_end") + "\n" + audioLine("B_end", j2me_audio_background_snapshot())
            abReport += "\n" + paired.joined(separator: "\n")
            abReport += "\nstatus=\(abValid ? "PAIRED_WINDOWS_RECORDED" : "INVALID_OR_INCOMPLETE_PAIR"),power_or_thermal_notification=\(abPowerChanged ? 1 : 0),no_gameplay_equivalence_verdict=1"
            abWaiting = false
            abA.removeAll()
            JarBoxFlightRecorder.shared.recordReport(kind: "effectiveness_ab", report: abReport)
            JarBoxFlightRecorder.shared.event("ab_background_finished", token: abOwner)
        }
        starts.removeAll()
        save(lines.joined(separator: "\n"))
    }
    // Bounded main-thread breadcrumbs at existing lifecycle boundaries.
    // Best-effort persistence, not a crash handler or a watchdog timer.
    static func recordIncident(_ event: String, token: UInt64 = 0) {
        JarBoxFlightRecorder.shared.event(event, token: token)
        let defaults = UserDefaults.standard
        var recent = defaults.stringArray(forKey: incidentKey) ?? []
        var headroom: UInt64 = 0
        let memoryState = jvm_bridge_memory_state(&headroom)
        var tokens = [UInt64](repeating: 0, count: 64)
        let capacity = Int32(tokens.count)
        let count = tokens.withUnsafeMutableBufferPointer {
            jvm_bridge_background_tokens($0.baseAddress, capacity)
        }
        var owners: [String] = []
        for owner in tokens.prefix(max(0, min(Int(count), tokens.count))) where owner != 0 {
            var bytes: UInt64 = 0
            let sampled = jvm_bridge_status_heap_bytes_for_token(owner, &bytes) != 0
            let heap = sampled ? String(bytes) : "unavailable"
            owners.append("\(owner):\(heap):\(treo_mode_for_token(owner))")
        }
        let line = "time=\(Date()),build=\(build),event=\(event),token=\(token),headroom_bytes=\(headroom),memory_state=\(memoryState),owners(token:heap_bytes:mode)=\(owners.joined(separator: ";"))"
        recent.append(line)
        defaults.set(Array(recent.suffix(8)), forKey: incidentKey)
        NSLog("%@", line)
    }
    static func report() -> String {
        let defaults = UserDefaults.standard
        let background = defaults.string(forKey: key) ?? "Chưa có lần thử tắt màn hình. Hãy khóa máy rồi mở lại."
        let incidents = defaults.stringArray(forKey: incidentKey) ?? []
        let paired = abReport.isEmpty ? "" : "\n\n" + abReport
        return background + paired + "\n\nRecent lifecycle events (best effort):\n" + incidents.joined(separator: "\n")
    }
    // Single user-facing log: live owner snapshots + full current/previous journal
    // + last scene transition evidence. No continuous sample timer.
    static func showLog(from controller: UIViewController, current: String) {
        guard controller.presentedViewController == nil else { return }
        let extra = current + "\n" + environmentLine("current") + "\n\n" + report()
        JarBoxFlightRecorder.shared.export(extra: extra, fullHistory: true) { [weak controller] url in
            DispatchQueue.main.async {
                guard let controller, controller.presentedViewController == nil else {
                    if let url { try? FileManager.default.removeItem(at: url) }
                    return
                }
                guard let url else {
                    let alert = UIAlertController(title: "Log export failed", message: "Unable to write the session report. Check available storage.", preferredStyle: .alert)
                    alert.addAction(UIAlertAction(title: "OK", style: .default))
                    controller.present(alert, animated: true)
                    return
                }
                let activity = UIActivityViewController(activityItems: [url], applicationActivities: nil)
                activity.completionWithItemsHandler = { _, _, _, _ in
                    try? FileManager.default.removeItem(at: url)
                }
                activity.popoverPresentationController?.sourceView = controller.view
                activity.popoverPresentationController?.sourceRect = CGRect(x: controller.view.bounds.midX, y: controller.view.bounds.midY, width: 1, height: 1)
                controller.present(activity, animated: true)
            }
        }
    }
}

class SceneDelegate: UIResponder, UIWindowSceneDelegate {

    var window: UIWindow?


    func scene(_ scene: UIScene, willConnectTo session: UISceneSession, options connectionOptions: UIScene.ConnectionOptions) {
        guard let windowScene = (scene as? UIWindowScene) else { return }
        JarBoxBackgroundDiagnostics.installEnvironmentObservers()

        let vc = AppsListViewController()
        let nav = OrientationNavigationController(rootViewController: vc)
        nav.navigationBar.prefersLargeTitles = false

        // Opaque navigation bar in the same neutral gray, avoiding
        // transparent-bar backdrop blending over the library.
        let appearance = UINavigationBarAppearance()
        appearance.configureWithOpaqueBackground()
        appearance.backgroundColor = AnimatedBackgroundView.backgroundGray
        appearance.shadowColor = .clear
        appearance.titleTextAttributes = [.foregroundColor: UIColor.white]
        nav.navigationBar.standardAppearance = appearance
        nav.navigationBar.scrollEdgeAppearance = appearance
        nav.navigationBar.tintColor = .white

        window = UIWindow(windowScene: windowScene)
        window?.rootViewController = nav
        window?.makeKeyAndVisible()
    }

    func sceneDidDisconnect(_ scene: UIScene) {
        JarBoxFlightRecorder.shared.event("scene_disconnect")
        // Called as the scene is being released by the system.
        // This occurs shortly after the scene enters the background, or when its session is discarded.
        j2me_render_set_2d_scene_active(0)
        activeGameViewController?.sceneSuspendGameInput()
        jvm_bridge_set_scene_active(0)
        // An activation failure before the scene became inactive could not
        // schedule a retry; reconcile now, before didEnterBackground.
        j2me_audio_background_revalidate()
        updateSpringboardSceneActivity(false)
    }

    private func updateSpringboardSceneActivity(_ active: Bool) {
        // Only the visible springboard has decorative work to resume.
        // Game lifecycle is handled independently by the scene callbacks.
        guard let nav = window?.rootViewController as? UINavigationController,
              let springboard = nav.viewControllers.first as? AppsListViewController else { return }
        springboard.sceneActivityChanged(active)
    }

    func sceneDidBecomeActive(_ scene: UIScene) {
        JarBoxFlightRecorder.shared.event("scene_active")
        JarBoxBackgroundDiagnostics.end()
        JarBoxBackgroundDiagnostics.cancelABIfNoBackground()
        j2me_audio_background_stop()
        JarBoxStatusNotification.clear()
        j2me_render_set_2d_scene_active(1)
        jvm_bridge_set_scene_active(1)
        updateSpringboardSceneActivity(true)
        if let nav = window?.rootViewController as? UINavigationController,
           let library = nav.viewControllers.first as? AppsListViewController {
            library.showPendingStatusNotification()
        }
    }

    func sceneWillResignActive(_ scene: UIScene) {
        JarBoxFlightRecorder.shared.event("scene_inactive")
        JarBoxBackgroundDiagnostics.finishABForeground()
        // Start before suspension; retain the existing audio eligibility checks.
        if jvm_bridge_background_audio_policy() == 2 {
            _ = j2me_audio_background_start()
        }
        j2me_render_set_2d_scene_active(0)
        activeGameViewController?.sceneSuspendGameInput()
        jvm_bridge_set_scene_active(0)
        updateSpringboardSceneActivity(false)
    }

    func sceneWillEnterForeground(_ scene: UIScene) {
        JarBoxFlightRecorder.shared.event("scene_foreground")
        // Called as the scene transitions from the background to the foreground.
        // Freeze the report before foreground rendering and Treo recovery.
        JarBoxBackgroundDiagnostics.end()
    }

    func sceneDidEnterBackground(_ scene: UIScene) {
        JarBoxFlightRecorder.shared.event("scene_background")
        // Called as the scene transitions from the foreground to the background.
        // Idempotent fallback if the inactive notification was missed.
        // Do not override an interruption/route-loss on the ordinary path.
        if jvm_bridge_scene_is_active() != 0, jvm_bridge_background_audio_policy() == 2 {
            _ = j2me_audio_background_start()
        }
        j2me_render_set_2d_scene_active(0)
        activeGameViewController?.sceneSuspendGameInput()
        jvm_bridge_set_scene_active(0)
        j2me_audio_background_revalidate()
        JarBoxBackgroundDiagnostics.begin()
        if let nav = window?.rootViewController as? UINavigationController,
           let library = nav.viewControllers.first as? AppsListViewController {
            JarBoxStatusNotification.publish(library: library)
        }
        updateSpringboardSceneActivity(false)
    }


}

