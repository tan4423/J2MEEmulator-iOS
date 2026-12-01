#ifndef JVM_BRIDGE_H
#define JVM_BRIDGE_H
#include <stdint.h>
#include <stddef.h>
#include "../minijvm/jvm/jarbox_cpu_window.h"
#include "../minijvm/jvm/jarbox_background_trace.h"

#ifdef __cplusplus
extern "C" {
#endif

/// Legacy exclusive session admission BEFORE dispatching the worker.
/// Returns 1 if acquired, 0 if admission is denied.
int jvm_bridge_try_begin_session(void);
/// Atomic launch admission + immutable session token for the Swift worker.
/// Never infer a worker's token from the global visible/foreground session.
int jvm_bridge_try_begin_session_with_token(uint64_t *out_token);
/// Classify the JAR before admission. 1 acquired, -1 exclusive 3D conflict,
/// -2 memory budget denied,
/// 0 other admission failure. No existing session is stopped automatically.
int jvm_bridge_try_begin_session_for_jar(const char *path, uint64_t *out_token);
/// Current process headroom in bytes (UINT64_MAX on non-iOS host).
/// 0 safe, 1 warning (<=300 MiB or recent system warning), 2 critical (<150 MiB).
/// Samples fresh; no timer or heap traversal. Zero headroom is critical.
int jvm_bridge_memory_state(uint64_t *out_available);
/// Shared GC/render sample (normally at most one refresh per second process-wide).
/// Native launch admission must continue using the fresh API above.
int jvm_bridge_memory_state_cached(void);
/// Record a process-wide memory warning; admissions re-evaluate after 15s.
void jvm_bridge_memory_note_warning(void);
/// Drop only regenerable read-only classpath readers; never touch JVM heaps.
void jvm_bridge_trim_classpath_cache(void);
/// Advisory UI check only; admission rechecks under the lifecycle lock.
int jvm_bridge_3d_conflict_for_jar(const char *path);
/// Per-worker execution/cleanup entry points claim one native executor slot
/// by immutable token. Shared 2D admission is memory-gated.
/// Init returns -12 if the memory budget became unsafe before allocation.
int jvm_bridge_init_for_token(uint64_t token, const char *res_root,
                              const char *save_root, const char *midlet_jar,
                              int screen_width, int screen_height,
                              int render_3d_scale, int fps_limit);
int jvm_bridge_run_midlet_for_token(uint64_t token, const char *midlet_jar_path);
void jvm_bridge_invalidate_startup_archive(const char *jarpath);
int jvm_bridge_is_stop_requested_for_token(uint64_t token);
int jvm_bridge_destroy_for_token(uint64_t token);
int jvm_bridge_finish_session_for_token(uint64_t token);
/// 0 idle, 1 starting, 2 running, 3 tearing down.
int jvm_bridge_session_phase(void);
struct _MiniJVM;
// Synchronous visitor, allowed only while this session is RUNNING. The VM
// pointer is never returned; the callback lease protects it until the
// synchronous visitor finishes. No new poller/thread.
void jvm_bridge_visit_running_vm(void (*visitor)(struct _MiniJVM *, void *),
                                 void *arg);
/// Explicit token-scoped visitor; returns 1 only if the exact owner was
/// pinned and visited during RUNNING. Never returns a heap pointer.
int jvm_bridge_visit_running_vm_for_token(
    uint64_t token, void (*visitor)(struct _MiniJVM *, void *), void *arg);
/// Checks whether a token still occupies a claimed/starting/running/stopping
/// slot without dereferencing a JVM. Useful to retain a parked VC identity.
int jvm_bridge_session_is_active_for_token(uint64_t token);
/// Last GC-measured Java heap + accounted native bytes (not physical footprint).
/// Returns 1 with a sample, 0 if unavailable. Does not walk or collect the heap.
int jvm_bridge_status_heap_bytes_for_token(uint64_t token, uint64_t *out_bytes);
// Cumulative owner-specific counters. Smart GC totals cover its latest enabled
// interval, while qualified requests/skips cover the lifetime of the session.
typedef struct {
    uint64_t repaint_requests, repaint_skips, service_skips, paint_skips;
    uint64_t smart_gc_cycles, smart_gc_cpu_ns;
    uint64_t gc_worker_cycles, gc_worker_aborts, gc_worker_cpu_ns;
    uint64_t int_leaf_fast_calls, ref_leaf_fast_calls;
    uint64_t aload_field_fusions;
    int mode, family, canvas, smart_period_ms, smart_fallback;
    int sleep_requested, sleep_active, sleep_gc_period_ms, sleep_pressure;
    uint64_t sleep_gc_budget_hits, paint_calls, paint_cpu_ns;
    int energy_enabled;
    uint64_t energy_eligible, energy_normalized, energy_skipped, energy_already_low;
    uint64_t energy_applies, energy_restores, energy_errors, energy_restore_errors;
    // Legacy field names: counts of the configured low QoS (Background in V5).
    uint64_t energy_java_utility, energy_gc_utility, energy_runner_utility;
    uint64_t energy_java_live, energy_gc_live, energy_runner_live;
    // Status-only live OS readback, not cumulative policy counters.
    uint64_t energy_idle, energy_pending, energy_error_live, energy_excluded;
    uint64_t energy_unknown, energy_utility_other, energy_normal;
    uint64_t energy_waiting_total, energy_wait_unknown;
    uint64_t energy_network_live, energy_network_normal;
} JarBoxTreoSnapshot;
int jvm_bridge_treo_snapshot_for_token(uint64_t token, JarBoxTreoSnapshot *out);
int jvm_bridge_energy_status_for_token(uint64_t token, JarBoxTreoSnapshot *out);
// Separate on-demand CPU snapshot; never called by periodic HUD polling.
struct JarBoxSession;
void jvm_bridge_cpu_worker_begin(struct JarBoxSession *session,int kind);
void jvm_bridge_cpu_worker_end(struct JarBoxSession *session);
void jvm_bridge_energy_checkpoint(struct JarBoxSession *session);
void jvm_bridge_network_worker(struct JarBoxSession *session);
void jvm_bridge_gc_critical(struct JarBoxSession *session,int active);
void jvm_bridge_mark_dedicated_runner(void);
int jvm_bridge_scene_is_active(void);
void jvm_bridge_set_scene_active(int active);
int jvm_bridge_cpu_is_java_worker(struct JarBoxSession *session);
void jvm_bridge_cpu_mode_changed(struct JarBoxSession *session);
int jvm_bridge_cpu_snapshot_for_token(uint64_t token,JarBoxCpuSnapshot *out);
int jvm_bridge_health_snapshot_for_token(uint64_t token,JarBoxGameHealth *out);
/* Visible-session-only passive TCP RTT in ms, or -1. */
int jvm_bridge_ping_ms_for_token(uint64_t token,int reset);
int jvm_bridge_combat_report_for_token(uint64_t token,char *out,size_t cap);
// Scene-boundary diagnostics: immutable tokens only, including parked owners.
// A failed sample is unavailable, never a zero-activity observation.
typedef struct {
    JarBoxCpuPoint cpu;
    JarBoxBackgroundProgress progress;
    JarBoxBackgroundProgress world_progress, auto_progress;
    int world_trace_ok, auto_trace_ok;
    uint64_t gc_aborts;
    int mode, family, canvas, trace_ok;
} JarBoxBackgroundSample;
// Negative count means busy registry, not an empty application.
typedef struct {
    uint64_t wall_ns, process_ns, headroom_bytes, footprint_bytes;
    int process_ok, footprint_ok, memory_state;
} JarBoxFlightProcess;
typedef struct {
    uint64_t token, runner_ns, java_ns, gc_ns, gc_cycles, gc_aborts, repaint_requests;
    uint64_t array_lookup_mode1_calls, char_leaf_calls;
    int gc_phase_ok, canvas_phase_ok;
    uint64_t canvas_phase_frames, canvas_phase_pre_ns, canvas_phase_paint_ns, canvas_phase_post_ns;
    uint64_t canvas_phase_invalid, canvas_phase_busy;
    uint64_t gc_phase_busy;
    uint64_t gc_phase_invalid;
    uint64_t gc_phase_aborted;
    uint64_t gc_phase_cycles;
    uint64_t gc_phase_scanned;
    uint64_t gc_phase_reclaimed;
    uint64_t gc_phase_freed_bytes;
    uint64_t gc_phase_pause_cpu_ns;
    uint64_t gc_phase_pause_wall_ns;
    uint64_t gc_phase_roots_cpu_ns;
    uint64_t gc_phase_roots_wall_ns;
    uint64_t gc_phase_mark_cpu_ns;
    uint64_t gc_phase_mark_wall_ns;
    uint64_t gc_phase_resume_cpu_ns;
    uint64_t gc_phase_resume_wall_ns;
    uint64_t gc_phase_deferred_cpu_ns;
    uint64_t gc_phase_deferred_wall_ns;
    uint64_t gc_phase_sweep_cpu_ns;
    uint64_t gc_phase_sweep_wall_ns;
    uint64_t const_arith_fusions, const_branch_fusions, decoded_int_calls;
    uint64_t event_sleep_handled, event_sleep_fallbacks;
    uint64_t afk_profile_paint_calls, afk_profile_paint_cpu_ns, compatible_font_reuses;
    uint64_t compatible_crop_hits, compatible_crop_misses, compatible_state_reuses, compatible_region_culls;
    uint64_t binary_sprite_fast, binary_sprite_checks, binary_sprite_mismatch;
    uint64_t region_stage_seen, region_stage_samples, region_stage_hit_samples;
    uint64_t region_stage_hit_ns, region_stage_miss_ns, region_stage_draw_ns, region_stage_invalid;
    uint64_t hot_samples, hot_busy, hot_invalid;
    uint64_t core_aba_start_ns, core_aba_elapsed_ns;
    unsigned core_aba_phase;
    int hot_ok;
    char hot_rows[1280];
    uint64_t qos_paint_attempts, qos_paint_applied, qos_paint_already_utility, qos_paint_unrestorable, qos_paint_errors, qos_paint_restore_errors;
    uint64_t qos_paint_completed, qos_paint_cpu_ns, qos_paint_wall_ns, qos_paint_over_budget, qos_paint_backoff, qos_original_class;
    uint64_t qos_observed_class, qos_paint_normal_completed, qos_paint_normal_wall_ns, compatible_text_attr_reuses;
    uint64_t nso_core_profile, nso_core_armed, nso_core_rejected, nso_core_frames, nso_core_faults, scoped_native_draw_skips, scoped_vm_draw_skips;
    uint64_t residual_verified, residual_ready, residual_compiles, residual_calls, residual_skips, residual_deopts, residual_faults;
    uint64_t residual_seen_mask, residual_admission_mask, residual_binding_mask, residual_code_mask, residual_wrapper_mask, residual_target_mask, residual_visible_ready;
    uint64_t residual_bg_refusal;
    uint64_t block_ir_seen, block_ir_plans, block_ir_shared_hits, block_ir_bytes;
    uint64_t render_island_plans, render_island_skips, render_island_ops, render_wrapper_skips, render_island_bytes;
    uint64_t glyph_loops, glyph_chars, glyph_draws, glyph_attempts;
    uint64_t glyph_scope_refusals, glyph_link_refusals, glyph_data_refusals;
    uint64_t native_diag_seen, native_diag_selected_frames, native_diag_selected_cpu_ns, native_diag_plain_frames;
    uint64_t native_diag_plain_cpu_ns, native_diag_discarded_frames, native_diag_draw_calls, native_diag_draw_ns;
    uint64_t native_diag_lcd_other_calls, native_diag_lcd_other_ns, native_diag_other_calls, native_diag_other_ns;
    uint64_t native_diag_drawrgb_calls, native_diag_drawrgb_pixels, native_diag_getrgb_calls, native_diag_getrgb_pixels;
    uint64_t nso_repaint_skips, nso_service_skips, nso_paint_skips;
    uint64_t shared_zip_probes, shared_zip_hits, shared_zip_negative_hits;
    uint64_t shared_prepared_candidates, shared_prepared_hits;
    uint64_t startup_image_decodes, startup_image_hits, startup_image_decode_ns;
    unsigned workers;
    int phase, stop_requested, mode, counters_ok, cpu_ok;
} JarBoxFlightSlot;
int jvm_bridge_flight_sample(JarBoxFlightProcess *process, JarBoxFlightSlot *slots, int capacity, int detail);
const char *jvm_bridge_flight_hot_text(const JarBoxFlightSlot *slot);
/// Bounded gzip export. Free result using the matching function.
uint8_t *jvm_bridge_flight_gzip(const uint8_t *input,size_t input_size,size_t *output_size);
void jvm_bridge_flight_gzip_free(uint8_t *bytes);
int jvm_bridge_background_tokens(uint64_t *out,int capacity);
int jvm_bridge_background_sample(uint64_t token,int entering,JarBoxBackgroundSample *out);
/// Check the actual ownership flag (phase may briefly be idle during start).
int jvm_bridge_session_is_active(void);
/// Truthful number of reserved live native VM slots.
int jvm_bridge_active_session_count(void);
/// Technical registry ceiling, not a guaranteed safe live count.
/// Fresh RAM headroom and 3D exclusivity additionally gate admission.
int jvm_bridge_supported_concurrent_sessions(void);
/// Monotonically increasing ID of the active session, zero if none.
/// Used to reject callbacks from a previously closed game instance.
uint64_t jvm_bridge_session_token(void);
/// Scoped to the current Java pthread; binds a token, never a VM pointer.
/// push/pop must be paired along all Java worker exit paths.
uint64_t jvm_bridge_thread_token(void);
uint64_t jvm_bridge_push_java_thread_token(uint64_t token);
void jvm_bridge_pop_java_thread_token(uint64_t previous);
/// Focus invariant: at most one JVM is visible, all others stay parked.
/// A zero visible token means library: every live session is in Treo.
/// Operations resolve a slot by token; only one session is visible.
int jvm_bridge_park_session(uint64_t token);
int jvm_bridge_focus_session(uint64_t token);
/// -1 = stale/unknown token, 0 = focused, 1 = parked.
int jvm_bridge_session_is_parked(uint64_t token);
// Existing admission classification, never authorize unknown/exclusive 3D.
int jvm_bridge_is_2d_running_for_token(uint64_t token);
// 0: no owner or exclusive/unknown 3D, 1: known 2D but not ready,
// 2: at least one running 2D, no STARTING owner, no exclusive owner.
// STOPPING/CLEANUP 2D peers do not revoke a different running 2D owner.
int jvm_bridge_background_audio_policy(void);
uint64_t jvm_bridge_visible_session_token(void);
int jvm_bridge_request_stop_for_token(uint64_t token);
/// Stop state as seen by one concrete native JVM. Foreign/stale JVMs must
/// not see a subsequent game's stop state; they report stop requested.
int jvm_bridge_is_stop_requested_for_vm(const void *vm);
int jvm_bridge_interrupt_active_threads_for_token(uint64_t token);
/// Must only be called by the owning worker AFTER native cleanup.
void jvm_bridge_finish_session(void);
/// After user cancellation grace period, interrupt Java wait/sleep/loops.
/// Returns 1 when active Java threads were interrupted, 0 otherwise.
int jvm_bridge_interrupt_active_threads(void);

/// Record a Java launcher failure and return its UTF-8 diagnostic to Swift.
/// The message belongs to this token and survives cleanup until retirement.
void jvm_bridge_set_launch_error(const char *message);
// Launch-only diagnostic: trace Class_ek delegate assignment vs first paint.
// Keeps bounded events across JVM teardown until the next launch.
void jvm_bridge_note_nso_init_trace(const char *detail);
const char *jvm_bridge_nso_init_trace(void);
const char *jvm_bridge_last_error(void);
/// Snapshot the exact worker's diagnostics before its session retires.
const char *jvm_bridge_last_error_for_token(uint64_t token);
const char *jvm_bridge_nso_init_trace_for_token(uint64_t token);
const char *jvm_bridge_net_trace_for_token(uint64_t token);

// Network event diagnostics live outside the Java stack, one bounded
// record per token. Only connection attempts and failures are stored.
void jvm_bridge_note_net_trace(const char *detail);
const char *jvm_bridge_net_trace(void);

// Sampled on demand from the debug menu. An atomic game-loop counter is
// cheaper and safer than polling/walking live Java threads or their stack.
void jvm_bridge_mod_popup_tick(void);
uint64_t jvm_bridge_mod_popup_tick_count(void);
// Four exact method-call-site counters in the known mod's game-loop thread.
// 1: modal update, 2: repaint, 3: serviceRepaints, 4: Thread.sleep.
void jvm_bridge_mod_loop_note_stage(int stage);
uint64_t jvm_bridge_mod_loop_stage_count(int stage);
int jvm_bridge_mod_loop_last_stage(void);
// Bound exception notes to the first 12 per session; no Java heap access.
int jvm_bridge_mod_loop_exception_log_slot(void);
// One-shot JVM method-resolution diagnostics for the mod. These counters
// are independent of the repeating UI exception notes.
int jvm_bridge_mod_dispatch_probe_slot(void);
int jvm_bridge_mod_method_missing_slot(void);
// Bounded, content-free diagnostics for the mod's version-response branches.
int jvm_bridge_mod_protocol_note_slot(void);

/// Initialize miniJVM with the given resource and save directories.
/// @param res_root         Path to directory containing runtime JARs
/// @param save_root        Path to writable directory for app data
/// @param midlet_jar       Path to the MIDlet JAR to include in classpath
/// @param screen_width     J2ME virtual screen width (e.g. 240)
/// @param screen_height    J2ME virtual screen height (e.g. 320)
/// @param render_3d_scale  3D supersampling factor for M3G & MC3D (1=native, 2=2x, 3=3x)
/// @param fps_limit        Max frames per second (0 = unlimited)
/// @return 0 on success, non-zero on failure
int jvm_bridge_init(const char *res_root, const char *save_root, const char *midlet_jar,
                    int screen_width, int screen_height, int render_3d_scale,
                    int fps_limit);

/// Run a MIDlet from a JAR file via MIDletRunner.
/// @param midlet_jar_path Path to the MIDlet JAR file
/// @return 0 on success, non-zero on failure
int jvm_bridge_run_midlet(const char *midlet_jar_path);

/// Destroy the JVM instance and free resources.
void jvm_bridge_destroy(void);

/// Request graceful MIDlet stop (non-blocking, thread-safe).
/// Can be called from any thread (e.g. main UI thread).
/// The Display event loop will detect this and call notifyDestroyed().
void jvm_bridge_request_stop(void);

/// Check if stop has been requested. Called from native methods on JVM thread.
int jvm_bridge_is_stop_requested(void);

// Set by NSO family-resource matching; Canvas structure is checked separately.
int treo_ninja_deep_verified(void);

// Passive verification for code-signed interpreter fast dispatch.
// Counts of interpreted Java method invocations are batched in groups of 64.
int treo_vm_direct_dispatch_build(void);
int treo_vm_paint_bridge_build(void);
uint64_t treo_vm_fast_method_calls(void);
int treo_vm_utf16_fast_build(void);
uint64_t treo_vm_utf16_fast_calls(void);
int treo_vm_array_lookup_build(void);
uint64_t treo_vm_array_lookup_fast_calls(void);
const char *treo_vm_array_lookup_diag_report(void);
uint64_t treo_vm_switch_method_calls(void);
uint64_t treo_vm_monitor_contentions(void);
uint64_t treo_vm_monitor_retries(void);

// Bounded one-in-32 Canvas.paint call-tree CPU sampler. No extra timer.
void treo_vm_paint_sample_reset(void);
void treo_vm_paint_sample_begin(void);
// 1 sampled, 0 unsampled mode-8, -1 if no scope.
int treo_vm_paint_sample_end(void);
void treo_vm_paint_sample_note_duration(int sampled, uint64_t elapsed_ns);
const char *treo_vm_paint_sample_report(void);

#ifdef __cplusplus
}
#endif

#endif /* JVM_BRIDGE_H */
