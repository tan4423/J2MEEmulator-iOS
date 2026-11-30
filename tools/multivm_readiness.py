#!/usr/bin/env python3
"""Non-deceptive Multi-JVM isolation gate for JarBox.

Reports which independently-owned native subsystems exist in this checkout.
This is a *source-shape* audit, not an iPhone concurrency or memory-safety
test. Do not unlock multiple active JVMs merely because one subsystem passes.
"""
from __future__ import annotations

import argparse
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FILES = {
    "lifecycle": "J2MEEmulator/NativeBridge/jvm_bridge.c",
    "input": "J2MEEmulator/NativeBridge/j2me_input.c",
    "audio": "J2MEEmulator/NativeBridge/j2me_audio.m",
    "render": "J2MEEmulator/NativeBridge/j2me_render.m",
    "lcd_ui": "J2MEEmulator/NativeBridge/j2me_ui.m",
    "gc": "J2MEEmulator/minijvm/jvm/garbage.c",
    "runtime": "J2MEEmulator/minijvm/jvm/runtime.c",
    "input_runtime": "J2MEEmulator/NativeBridge/j2me_input.c",
    "vm_jvm": "J2MEEmulator/minijvm/jvm/jvm.h",
    "vm": "J2MEEmulator/minijvm/jvm/jvm.h",
    "session": "J2MEEmulator/minijvm/jvm/jarbox_session.h",
    "3d": "J2MEEmulator/NativeBridge/jvm_bridge.c",
    "m3g": "J2MEEmulator/NativeBridge/m3g/j2me_m3g_jni.c",
    "egl": "J2MEEmulator/NativeBridge/m3g/m3g_egl_ios.m",
}


def audit(root=ROOT):
    src = {label: (root / path).read_text(encoding="utf-8")
           for label, path in FILES.items()}
    lifecycle = ("typedef struct {" in src["lifecycle"]
                 and "JarBoxVMContext" in src["lifecycle"]
                 and "g_bridge_slots[JARBOX_REGISTRY_MAX_SLOTS]" in src["lifecycle"]
                 and "bridge_claim_worker_locked" in src["lifecycle"]
                 and "slot->stop_requested" in src["lifecycle"]
                 and "jvm_bridge_is_stop_requested_for_vm" in src["lifecycle"])
    input_owned = all(x in src["input"] for x in (
        "JarBoxInputRing ring;", "context_for_runtime(runtime)",
        "j2me_input_binding_generation", "j2me_input_release_vm"))
    legacy_audio_owned = all(x in src["audio"] for x in (
        "g_audio_owners", "g_midi_owners",
        "j2me_audio_stop_for_vm(MiniJVM *vm)",
        "audio_owned_by_vm(runtime->jvm", "j2me_input_post_key_to_vm"))
    # Silent media has no native per-game player to own. Verify the inert
    # ABI and that per-VM teardown cannot stop another session's ambient.
    audio = src["audio"]
    game_abi = audio.split("// Game media ABI:", 1)[-1]
    stop = game_abi.split("void j2me_audio_stop_for_vm(MiniJVM *vm) {", 1)[-1].split("\n}", 1)[0]
    silent_audio = (
        "// Game media ABI:" in audio
        and "void j2me_audio_stop_for_vm(MiniJVM *vm) {" in game_abi
        and "j2me_audio_background_revalidate()" in stop
        and "j2me_audio_background_stop()" not in stop
        and "AVMIDIPlayer" not in audio
        and "AVAudioPlayer" not in game_abi
        and all(re.search(r'"' + name + r'"[^\n]+n_audioDiscard', game_abi)
                for name in ("audioStart", "audioStop", "audioClose", "audioSetLoop",
                             "audioSetVolume", "audioMidiStart", "audioMidiStop",
                             "audioMidiClose", "audioPlayTone"))
        and all(re.search(r'"' + name + r'"[^\n]+n_audioZero', game_abi)
                for name in ("audioCreatePlayer", "audioCreateMidiPlayer"))
        and "j2me_audio_stop_for_vm(slot->jvm)" in src["lifecycle"]
        and "j2me_audio_stop_all();" not in src["lifecycle"])
    audio_owned = legacy_audio_owned or silent_audio
    runtime_generation_owned = (
        "uint64_t jarbox_native_generation;" in src["vm_jvm"]
        and "runtime->thrd_info->jarbox_native_generation" in src["runtime"]
        and "jarbox_native_heap_key_for_runtime(runtime)" in src["render"]
        and "jarbox_native_heap_key_for_runtime(runtime)" in src["lcd_ui"]
        and "context_for_runtime(runtime)" in src["input_runtime"]
        and '#include "garbage.h"' in src["input_runtime"])
    native_heap_owned = all(x in src["gc"] for x in (
        "jarbox_native_heap_register_vm(MiniJVM *jvm)",
        "jarbox_native_heap_for_vm(collector->jvm)",
        "slot->key == key")) and all(x in src["render"] for x in (
        "uint64_t heap_key;", "jarbox_native_heap_key_for_vm(owner)",
        "native_heap_sub(rc->heap_key, pixels)"))
    treo_gc_owned = ("JarBoxTreoState treo_state;" in src["session"]
                     and "JarBoxSession *session;" in src["vm"]
                     and "jarbox_treo_smart_period(&jvm->session->treo_state)" in src["gc"]
                     and "jarbox_treo_probe_period(&jvm->session->treo_state)" in src["gc"]
                     and "jvm_bridge_visit_running_vm" in src["gc"]
                     and "treo_apply_mode_locked(vm, change->mode, change->now_ns);" in src["render"]
                      and "jarbox_treo_smart_set(state,0);" in src["render"]
                      and "__atomic_store_n(&state->angel_sleep_requested,requested,__ATOMIC_RELEASE);" in src["render"])
    ui_owned = all(x in src["lcd_ui"] for x in (
        "JarBoxUIScreenContext", "ui_slot_for_vm(vm)",
        "j2me_ui_release_vm(MiniJVM *vm)",
        "j2me_ui_focus_vm(MiniJVM *vm)",
        "g_ui_thread_key = valid ? key : 0;",
        "jarbox_ui_generation_matches(key, slot_key)",
    ))
    render_scale_owned = (
        "int render_3d_scale;" in src["session"]
        and "jarbox_session_configure_render_scale(slot->jvm->session, render_3d_scale)" in src["3d"]
        and "jarbox_session_render_scale(slot->jvm->session)" in src["3d"]
        and src["m3g"].count("jarbox_session_render_scale(runtime->jvm->session)") == 3)
    blockers = {
        "render_single_flush_callback":
            "static j2me_flush_callback g_flush_callback" in src["render"],
        "render_global_stop_and_cleanup":
            "void j2me_render_stop(void)" in src["render"]
            and "atomic_store_explicit(&g_render_stopped, 1, memory_order_release)" in src["render"]
            and "void j2me_render_cleanup(void)" in src["render"]
            and "g_live_rc_count = 0" in src["render"].rsplit(
                "void j2me_render_cleanup(void) {", 1)[-1]
            and "g_live_img_count = 0" in src["render"].rsplit(
                "void j2me_render_cleanup(void) {", 1)[-1],
        "render_global_haptic_teardown":
            "g_hapticEngine stopWithCompletionHandler" in src["render"],
        "render_global_stop_barrier":
            "atomic_store_explicit(&g_render_stopped, 1, memory_order_release)" in src["render"]
            and "static _Atomic int g_render_stopped = 0" in src["render"],
        # Device/queue/vertex buffers remain shared but serialized. Per-owner
        # render targets and texture caches alone are not proof of full isolation.
        "render_shared_metal_workspace":
            "static id<MTLCommandQueue> treo_live_queue" in src["render"]
            and "static id<MTLBuffer> treo_live_vertices" in src["render"],
        "render_raw_unscoped_handle_acquire":
            "RenderContext *rc = (RenderContext *)(intptr_t)handle;" in src["render"]
            and "RenderImage *img = (RenderImage *)(intptr_t)handle;" in src["render"],
        "lcd_ui_single_form_state":
            "static char g_form_title" in src["lcd_ui"],
        "lcd_ui_single_callback":
            "static j2me_ui_callback g_ui_callback" in src["lcd_ui"],
        "treo_single_global_mode":
            "_Atomic int treo_afk_mode" in src["render"],
        "gc_single_native_memory_account":
            "s64 g_native_extra_heap = 0" in src["gc"],
        "gc_single_smart_treo_scheduler":
            "static int treo_gc_smart_enabled, treo_gc_smart_fallback" in src["gc"],
        # The legacy M3G cleanup destroys process-wide engine resources.
        # Stopping a 2D session must not tear down another session's 3D state.
        "3d_global_m3g_cleanup":
            "j2me_m3g_cleanup();" in src["3d"],
        "3d_single_supersampling":
            "g_render_3d_scale" in src["3d"] or "g_render_3d_scale" in src["m3g"],
        "3d_shared_m3g_pixel_buffer":
            "static uint8_t *g_m3g_pixels" in src["m3g"],
        "3d_shared_egl_context":
            "static EAGLContext *g_m3g_eagl_context" in src["egl"],
    }
    # Report the configured test capacity separately from actual safety.
    admission_wired = ("bridge_reserve_slot_locked(" in src["lifecycle"]
                       and "(unsigned)jvm_bridge_supported_concurrent_sessions()" in src["lifecycle"])
    configured_cap = None
    if admission_wired:
        match = re.search(r"int jvm_bridge_supported_concurrent_sessions\(void\)\s*\{\s*return\s+(\d+|JARBOX_REGISTRY_MAX_SLOTS);", src["lifecycle"])
        if match:
            value = match.group(1)
            if value.isdigit():
                configured_cap = int(value)
            else:
                registry = root / "J2MEEmulator/NativeBridge/jarbox_session_registry.h"
                if registry.is_file():
                    ceiling = re.search(r"^#define JARBOX_REGISTRY_MAX_SLOTS (\d+)", registry.read_text(encoding="utf-8"), re.M)
                    if ceiling:
                        configured_cap = int(ceiling.group(1))
    one_vm_gate = configured_cap == 1
    # A source-shape gate may only block unsafe concurrency; it cannot certify
    # thread safety or device behavior. All known owned components must pass,
    # shared-state blockers and runtime validation remain relevant even
    # when an experimental device build explicitly permits multiple sessions.
    owned = {
        "vm_lifecycle": bool(lifecycle),
        "input_queue_display_wait": bool(input_owned),
        "wav_midi_players": bool(audio_owned),
        "lcd_ui_screen_buffers": bool(ui_owned),
        "gc_native_graphics_accounting": bool(native_heap_owned),
        "java_runtime_generation": bool(runtime_generation_owned),
        "treo_gc_afk_state": bool(treo_gc_owned),
        "3d_supersampling_config": bool(render_scale_owned),
    }
    # Separate the 2D target from the full (including legacy 3D) audit.
    # This only reports a source guard, not proof that every 3D entry point
    # is unreachable, nor that the opt-in flag was used for a device build.
    policy_path = root / "J2MEEmulator/NativeBridge/jarbox_2d_policy.h"
    policy_source = policy_path.read_text(encoding="utf-8") if policy_path.is_file() else ""
    exclusion_guard_present = (
        "return active != 0 && (existing_exclusive || requested_exclusive);" in policy_source
        and "bridge_3d_conflict_locked(exclusive)" in src["lifecycle"]
        and "slot->exclusive_3d = exclusive != 0;" in src["lifecycle"]
        and "if (jarbox_legacy_3d_allowed((unsigned)jvm_bridge_supported_concurrent_sessions()," in src["lifecycle"]
        and "if (slot->legacy_3d_registered) {" in src["lifecycle"])
    blockers_2d = {name: found for name, found in sorted(blockers.items())
                   if found and (not name.startswith("3d_") or not exclusion_guard_present)}
    source_prerequisites_met = all(owned.values()) and not any(blockers.values())
    ready = source_prerequisites_met and configured_cap is not None and configured_cap > 1
    # No automated source scan proves safe concurrent execution on iOS.
    # Require a separately reviewed runtime/device validation before enabling.
    runtime_device_validated = False
    ready = ready and runtime_device_validated
    return {
        "schema": "jarbox-multivm-readiness-v1",
        "concurrent_jvms_safe_to_enable": bool(ready),
        "enforced_single_active_jvm": bool(one_vm_gate),
        "configured_session_cap": configured_cap,
        "experimental_multi_session_enabled": configured_cap is not None and configured_cap > 1,
        "verified_source_structure_only": True,
        "runtime_device_concurrency_validated": runtime_device_validated,
        "owned_native_components": owned,
        "game_audio_backend": "silent" if silent_audio else "owner_scoped" if legacy_audio_owned else "unverified",
        "source_prerequisites_met": source_prerequisites_met,
        "2d_only_legacy_3d_exclusion_guard_present": bool(exclusion_guard_present),
        "2d_only_candidate_blockers": blockers_2d,
        "2d_only_runtime_validated": False,
        "unisolated_native_blockers": {
            name: found for name, found in sorted(blockers.items()) if found
        },
        "notes": [
            "Native context capacity is not proof of working JVM sessions.",
            "2D handles and AFK raster modes are keyed by generation; Metal targets/caches are per owner but GPU queue, UIKit destination and haptic engine remain shared.",
            "LCDUI slot bindings, Form/List buffers and queued URL actions now check VM generation; UIKit controller registration remains process-wide.",
            "MIDP List icons and ordinary 2D Canvas/Image acquire paths now validate JVM generation; live handle address reuse after a zombie thread and VM pointer reuse still require lifetime binding.",
            "Smart GC/probe, NSO signature, Canvas auto-fallback and 2D AFK mode are per session; JAR diagnostic worker, Metal replay and process-level renderer configuration remain shared.",
            "Java thread roots snapshot native generation; nested Runtime frames share it. Render, LCDUI and Display Input reject stale runtime generations after pointer reuse.",
            "3D supersampling configuration is session-owned; M3G pixel buffers, EGL contexts and global cleanup remain separate blockers.",
            "Network, classloader, JIT, sockets, native image handles, and teardown still need device validation.",
            "3D or unknown archives reserve exclusive access until retirement. Shared 2D launches cannot register the legacy 3D backends when cap > 1.",
            "This branch uses a technical ceiling and fresh RAM admission for experimental device validation, not certified production concurrency.",
            "2d_only_candidate_blockers excludes 3D source markers only if the exclusion guard is present. It is not a certification of 3D reachability or runtime safety.",
            "Do not treat an experimental admission cap as proof of runtime safety; do not ship multi-session while blockers remain.",
        ],
    }


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--json", action="store_true",
                    help="Machine-readable JSON (also default output)")
    ap.add_argument("--require-ready", action="store_true",
                    help="Exit nonzero when true multi-JVM safety is not established")
    args = ap.parse_args(argv)
    result = audit()
    print(json.dumps(result, ensure_ascii=False, indent=2, sort_keys=True))
    return 0 if not args.require_ready or result["concurrent_jvms_safe_to_enable"] else 2


if __name__ == "__main__":
    raise SystemExit(main())
