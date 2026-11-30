#ifndef J2ME_AUDIO_H
#define J2ME_AUDIO_H

#include "jvm.h"

#ifdef __cplusplus
extern "C" {
#endif

/// Register audio-related native methods with the JVM.
void j2me_audio_reg_natives(MiniJVM *jvm);

/// Revalidate ambient playback after this JVM stops. Game media is silent;
/// cleanup must never stop another JVM's ambient eligibility.
void j2me_audio_stop_for_vm(MiniJVM *vm);

// Explicit user-controlled ambient playback, separate from silent Java media.
// These control/snapshot entry points are main-thread only.
typedef struct {
    int requested, playing, interrupted, policy, reason;
    int volume_percent, player_volume_percent; // player=-1 if absent
    int retry_pending, retry_attempts, route_suppressed, thermal_suppressed;
    int session_ready, session_category, last_error_stage, last_error_code;
    uint64_t volume_changes, retry_total, suspended_deactivations, resume_without_should_resume;
    uint64_t starts, stops, interruptions, route_changes, media_resets, failures;
} JarBoxBackgroundAudioSnapshot;
int j2me_audio_background_start(void);
// 0..100, clamped and persisted; does not start or stop playback.
void j2me_audio_background_set_volume(int percent);
void j2me_audio_background_stop(void);
void j2me_audio_background_revalidate(void);
void j2me_audio_background_gc_checkpoint(void);
JarBoxBackgroundAudioSnapshot j2me_audio_background_snapshot(void);

/// Global emergency cleanup only; not used by ordinary game shutdown.
void j2me_audio_stop_all(void);

#ifdef __cplusplus
}
#endif

#endif /* J2ME_AUDIO_H */
