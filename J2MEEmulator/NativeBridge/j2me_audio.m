//
// j2me_audio.m — Ambient audio and silent game-media ABI
//
// Ambient playback uses AVFoundation. Game media is deliberately silent.
//

#import <AVFoundation/AVFoundation.h>
#include "j2me_audio.h"
#include "jvm_bridge.h"
#include "jarbox_ambient_pcm.h"
#include "j2me_input.h"
#include "jvm.h"
#include "jvm_util.h"
#include <stdio.h>
#include <stdint.h>
#include <time.h>

// ============================================================
// Audio session setup
// ============================================================

// AVAudioSession is process-wide. Only the user-controlled ambient player
// uses it; game media is a Java-side silent compatibility service.
// It preserves intent across transient system failures and only clears intent
// on an explicit foreground stop or loss of eligibility.
enum {
    BG_AUDIO_OFF=0, BG_AUDIO_PLAYING=1, BG_AUDIO_INELIGIBLE=2,
    BG_AUDIO_INTERRUPTED=3, BG_AUDIO_ROUTE_LOST=4, BG_AUDIO_RESET=5,
    BG_AUDIO_FAILED=6, BG_AUDIO_RESUME_DENIED=7, BG_AUDIO_THERMAL_CRITICAL=8,
    BG_AUDIO_RETRY_PENDING=9, BG_AUDIO_SUSPENDED_RECOVERY=10, BG_AUDIO_RETRY_EXHAUSTED=11
};
enum {
    BG_AUDIO_ERROR_NONE=0, BG_AUDIO_ERROR_CATEGORY=1, BG_AUDIO_ERROR_ACTIVATION=2,
    BG_AUDIO_ERROR_CREATE=3, BG_AUDIO_ERROR_PREPARE=4, BG_AUDIO_ERROR_PLAY=5,
    BG_AUDIO_ERROR_DECODE=6, BG_AUDIO_ERROR_FINISHED=7
};
static AVAudioPlayer *g_background_player;
static BOOL g_background_requested, g_audio_interrupted, g_audio_session_ready;
static BOOL g_background_route_suppressed, g_background_thermal_suppressed;
static BOOL g_audio_services_lost, g_background_retry_pending;
static int g_audio_session_category=-1, g_background_reason;
static int g_background_last_error_stage, g_background_last_error_code;
static unsigned g_background_retry_attempts;
static uint64_t g_background_retry_generation, g_background_retry_total;
static uint64_t g_background_suspended_deactivations, g_background_resume_without_should_resume;
static uint64_t g_background_starts, g_background_stops, g_background_interruptions;
static uint64_t g_background_routes, g_background_resets, g_background_failures;
static uint64_t g_background_volume_changes;
static int g_background_volume_percent=35;
static BOOL g_background_volume_loaded;
/* Shared process-wide cadence; GC workers only submit, never access AVFoundation. */
static uint64_t g_audio_probe_next_ns;
static unsigned g_audio_probe_pending;
static NSString * const kBackgroundVolumeKey=@"jarbox.background.audio.volume.percent.v1";

@class JarBoxBackgroundAudioDelegate;
static BOOL background_play_locked(void);
static void background_schedule_retry_locked(void);
static BOOL background_retry_now_locked(void);
static void background_player_failure_locked(AVAudioPlayer *player, NSError *error, int stage);

@interface JarBoxBackgroundAudioDelegate : NSObject <AVAudioPlayerDelegate>
+ (instancetype)sharedDelegate;
@end

@implementation JarBoxBackgroundAudioDelegate
+ (instancetype)sharedDelegate {
    static JarBoxBackgroundAudioDelegate *delegate;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{ delegate=[[JarBoxBackgroundAudioDelegate alloc] init]; });
    return delegate;
}
- (void)audioPlayerDecodeErrorDidOccur:(AVAudioPlayer *)player error:(NSError *)error {
    dispatch_async(dispatch_get_main_queue(), ^{
        @synchronized ([AVAudioSession class]) {
            background_player_failure_locked(player,error,BG_AUDIO_ERROR_DECODE);
        }
    });
}
- (void)audioPlayerDidFinishPlaying:(AVAudioPlayer *)player successfully:(BOOL)flag {
    (void)flag;
    dispatch_async(dispatch_get_main_queue(), ^{
        @synchronized ([AVAudioSession class]) {
            background_player_failure_locked(player,nil,BG_AUDIO_ERROR_FINISHED);
        }
    });
}
@end

static int background_clamp_volume(int percent) {
    return percent<0?0:percent>100?100:percent;
}
// Caller holds the audio monitor. A stored zero is distinct from no setting.
static void background_load_volume_locked(void) {
    if (g_background_volume_loaded) return;
    NSUserDefaults *defaults=[NSUserDefaults standardUserDefaults];
    if ([defaults objectForKey:kBackgroundVolumeKey])
        g_background_volume_percent=background_clamp_volume((int)[defaults integerForKey:kBackgroundVolumeKey]);
    g_background_volume_loaded=YES;
}
static void background_cancel_retry_locked(void) {
    ++g_background_retry_generation;
    g_background_retry_pending=NO;
    g_background_retry_attempts=0;
}
static void background_discard_player_locked(void) {
    AVAudioPlayer *player=g_background_player;
    g_background_player=nil;
    player.delegate=nil;
    [player stop];
}
static void background_release_player_locked(int reason) {
    if (g_background_requested || g_background_player) ++g_background_stops;
    background_discard_player_locked();
    g_background_reason=reason;
}
static void background_stop_locked(int reason) {
    background_cancel_retry_locked();
    if (g_background_requested || g_background_player) ++g_background_stops;
    g_background_requested=NO;
    g_background_route_suppressed=NO;
    g_background_thermal_suppressed=NO;
    background_discard_player_locked();
    g_background_reason=reason;
    // Do not deactivate the process audio session out from under Java audio.
    // An active session without playing media is not a background execution grant.
}
static void background_set_error_locked(int stage, NSError *error) {
    g_background_last_error_stage=stage;
    g_background_last_error_code=error?(int)error.code:-1;
    if (error)
        NSLog(@"[JarBoxAudio] stage=%d domain=%@ code=%ld description=%@",
              stage,error.domain,(long)error.code,error.localizedDescription);
    else
        NSLog(@"[JarBoxAudio] stage=%d failed without NSError",stage);
}
static void background_schedule_retry_locked(void) {
    // Bounded one-shot retries handle transient activation/player failures.
    // This is event-triggered recovery, never a repeating timer or polling loop.
    static const double delays[]={0.25,1.0,3.0};
    if (!g_background_requested || g_audio_interrupted || g_audio_services_lost ||
        g_background_route_suppressed || g_background_thermal_suppressed ||
        [NSProcessInfo processInfo].thermalState==NSProcessInfoThermalStateCritical ||
        jvm_bridge_scene_is_active()!=0 || g_background_retry_pending ||
        g_background_retry_attempts>=sizeof(delays)/sizeof(delays[0])) return;
    unsigned attempt=g_background_retry_attempts++;
    ++g_background_retry_total;
    g_background_retry_pending=YES;
    uint64_t generation=++g_background_retry_generation;
    int64_t delay=(int64_t)(delays[attempt]*(double)NSEC_PER_SEC);
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,delay),dispatch_get_main_queue(), ^{
        @synchronized ([AVAudioSession class]) {
            if (generation!=g_background_retry_generation) return;
            g_background_retry_pending=NO;
            if (!g_background_requested || g_audio_interrupted || g_audio_services_lost ||
                g_background_route_suppressed || jvm_bridge_scene_is_active()!=0) return;
            (void)background_play_locked();
        }
    });
}
static void background_fail_locked(void) {
    ++g_background_failures;
    // A failed player is not evidence that the process session is still active.
    g_audio_session_ready=NO;
    background_release_player_locked(BG_AUDIO_FAILED);
    background_schedule_retry_locked();
    if (g_background_retry_pending) g_background_reason=BG_AUDIO_RETRY_PENDING;
    else if (g_background_retry_attempts>=3) g_background_reason=BG_AUDIO_RETRY_EXHAUSTED;
}
static void background_player_failure_locked(AVAudioPlayer *player, NSError *error, int stage) {
    if (!player || player!=g_background_player || !g_background_requested) return;
    background_set_error_locked(stage,error);
    background_fail_locked();
}
static BOOL background_has_private_output_locked(void) {
    AVAudioSession *session=[AVAudioSession sharedInstance];
    for (AVAudioSessionPortDescription *output in session.currentRoute.outputs) {
        NSString *type=output.portType;
        if ([type isEqualToString:AVAudioSessionPortHeadphones] ||
            [type isEqualToString:AVAudioSessionPortBluetoothA2DP] ||
            [type isEqualToString:AVAudioSessionPortBluetoothHFP] ||
            [type isEqualToString:AVAudioSessionPortBluetoothLE]) return YES;
    }
    return NO;
}
void j2me_audio_background_set_volume(int percent) {
    if (![NSThread isMainThread]) return;
    @synchronized ([AVAudioSession class]) {
        background_load_volume_locked();
        percent=background_clamp_volume(percent);
        if (percent!=g_background_volume_percent) {
            g_background_volume_percent=percent;
            ++g_background_volume_changes;
            [[NSUserDefaults standardUserDefaults] setInteger:percent forKey:kBackgroundVolumeKey];
        }
        // This changes only JarBox's ambient source, never the system mixer
        // or Java media players. Muting explicitly permits safe speaker routing
        // after a headphone disconnect without producing audible output.
        g_background_player.volume=(float)percent/100.0f;
        if (percent==0 && g_background_route_suppressed && g_background_requested &&
            jvm_bridge_scene_is_active()==0) {
            g_background_route_suppressed=NO;
            (void)background_retry_now_locked();
        }
    }
}
static BOOL ensure_audio_locked(void) {
    if (g_audio_interrupted || g_audio_services_lost) return NO;
    // Exclusive/unknown 3D must not gain a background audio grant just
    // because the bundle declares audio. Known 2D may mix with other apps.
    int category=jvm_bridge_background_audio_policy()!=0;
    AVAudioSession *session=[AVAudioSession sharedInstance];
    NSError *error=nil;
    if (g_audio_session_category!=category) {
        g_audio_session_ready=NO;
        NSString *name=category?AVAudioSessionCategoryPlayback:AVAudioSessionCategorySoloAmbient;
        AVAudioSessionCategoryOptions options=category?AVAudioSessionCategoryOptionMixWithOthers:0;
        if (![session setCategory:name mode:AVAudioSessionModeDefault options:options error:&error]) {
            background_set_error_locked(BG_AUDIO_ERROR_CATEGORY,error);
            g_audio_session_category=-1;
            return NO;
        }
        g_audio_session_category=category;
    }
    if (!g_audio_session_ready) {
        if (![session setActive:YES error:&error]) {
            background_set_error_locked(BG_AUDIO_ERROR_ACTIVATION,error);
            return NO;
        }
        g_audio_session_ready=YES;
    }
    return YES;
}
static BOOL background_play_locked(void) {
    if (!g_background_requested) return NO;
    if ([NSProcessInfo processInfo].thermalState==NSProcessInfoThermalStateCritical) {
        if (!g_background_thermal_suppressed || g_background_player)
            background_release_player_locked(BG_AUDIO_THERMAL_CRITICAL);
        g_background_thermal_suppressed=YES;
        g_background_reason=BG_AUDIO_THERMAL_CRITICAL;
        return NO;
    }
    g_background_thermal_suppressed=NO;
    if (jvm_bridge_background_audio_policy()!=2) {
        background_stop_locked(BG_AUDIO_INELIGIBLE);
        return NO;
    }
    if (g_audio_interrupted) {
        g_background_reason=BG_AUDIO_INTERRUPTED;
        return NO;
    }
    if (g_audio_services_lost) {
        g_background_reason=BG_AUDIO_RESET;
        return NO;
    }
    if (g_background_route_suppressed) {
        g_background_reason=BG_AUDIO_ROUTE_LOST;
        return NO;
    }
    if (!ensure_audio_locked()) {
        background_fail_locked();
        return NO;
    }
    if (!g_background_player) {
        NSMutableData *data=[NSMutableData dataWithLength:JARBOX_AMBIENT_BYTES];
        NSError *error=nil;
        if (!jarbox_ambient_wav(data.mutableBytes,data.length)) {
            background_set_error_locked(BG_AUDIO_ERROR_CREATE,nil);
            background_fail_locked();
            return NO;
        }
        g_background_player=[[AVAudioPlayer alloc] initWithData:data error:&error];
        if (!g_background_player) {
            background_set_error_locked(BG_AUDIO_ERROR_CREATE,error);
            background_fail_locked();
            return NO;
        }
        g_background_player.delegate=[JarBoxBackgroundAudioDelegate sharedDelegate];
        g_background_player.numberOfLoops=-1;
        background_load_volume_locked();
        g_background_player.volume=(float)g_background_volume_percent/100.0f;
        if (![g_background_player prepareToPlay]) {
            background_set_error_locked(BG_AUDIO_ERROR_PREPARE,nil);
            background_fail_locked();
            return NO;
        }
    }
    if (!g_background_player.isPlaying) {
        if (![g_background_player play]) {
            background_set_error_locked(BG_AUDIO_ERROR_PLAY,nil);
            background_fail_locked();
            return NO;
        }
        ++g_background_starts;
    }
    g_background_reason=BG_AUDIO_PLAYING;
    background_cancel_retry_locked();
    return YES;
}
static BOOL background_retry_now_locked(void) {
    background_cancel_retry_locked();
    return background_play_locked();
}
static void install_audio_observers(void) {
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        NSNotificationCenter *center=[NSNotificationCenter defaultCenter];
        [center addObserverForName:AVAudioSessionInterruptionNotification object:nil
                           queue:nil usingBlock:^(NSNotification *note) {
            dispatch_async(dispatch_get_main_queue(), ^{
                @synchronized ([AVAudioSession class]) {
                    NSNumber *type=note.userInfo[AVAudioSessionInterruptionTypeKey];
                    if (type.unsignedIntegerValue==AVAudioSessionInterruptionTypeBegan) {
                        BOOL wasSuspended=[note.userInfo[AVAudioSessionInterruptionWasSuspendedKey] boolValue];
                        g_audio_session_ready=NO;
                        g_audio_session_category=-1;
                        if (wasSuspended) {
                            // This notification can arrive only after the process
                            // resumes. Treat it as stale deactivation evidence,
                            // not as an interruption that is still in progress.
                            ++g_background_suspended_deactivations;
                            g_audio_interrupted=NO;
                            if (g_background_requested && jvm_bridge_scene_is_active()==0) {
                                background_release_player_locked(BG_AUDIO_SUSPENDED_RECOVERY);
                                (void)background_retry_now_locked();
                            }
                        } else {
                            g_audio_interrupted=YES;
                            background_cancel_retry_locked();
                            ++g_background_interruptions;
                            if (g_background_requested) {
                                [g_background_player pause];
                                g_background_reason=BG_AUDIO_INTERRUPTED;
                            }
                        }
                    } else if (type.unsignedIntegerValue==AVAudioSessionInterruptionTypeEnded) {
                        g_audio_interrupted=NO;
                        g_audio_session_ready=NO;
                        g_audio_session_category=-1;
                        NSNumber *options=note.userInfo[AVAudioSessionInterruptionOptionKey];
                        BOOL shouldResume=(options.unsignedIntegerValue &
                            AVAudioSessionInterruptionOptionShouldResume)!=0;
                        if (g_background_requested && jvm_bridge_scene_is_active()==0) {
                            // Apple permits games that don't require user input
                            // to resume when interruption ends without ShouldResume.
                            if (!shouldResume) ++g_background_resume_without_should_resume;
                            (void)background_retry_now_locked();
                        }
                    }
                }
            });
        }];
        [center addObserverForName:AVAudioSessionRouteChangeNotification object:nil
                           queue:nil usingBlock:^(NSNotification *note) {
            dispatch_async(dispatch_get_main_queue(), ^{
                @synchronized ([AVAudioSession class]) {
                    ++g_background_routes;
                    NSNumber *reason=note.userInfo[AVAudioSessionRouteChangeReasonKey];
                    if (g_background_requested && reason.unsignedIntegerValue==AVAudioSessionRouteChangeReasonOldDeviceUnavailable) {
                        background_load_volume_locked();
                        // Preserve headphone privacy unless the user explicitly
                        // muted the ambient source. A muted source may safely
                        // continue on the built-in speaker without audible output.
                        if (g_background_volume_percent>0 && !background_has_private_output_locked()) {
                            g_background_route_suppressed=YES;
                            background_release_player_locked(BG_AUDIO_ROUTE_LOST);
                            background_cancel_retry_locked();
                            return;
                        }
                    }
                    BOOL routeRestored=g_background_route_suppressed && background_has_private_output_locked();
                    if (routeRestored) g_background_route_suppressed=NO;
                    // Category changes can be emitted by our own activation;
                    // never let those notifications renew the retry budget.
                    BOOL externalRoute=routeRestored ||
                        reason.unsignedIntegerValue==AVAudioSessionRouteChangeReasonNewDeviceAvailable ||
                        reason.unsignedIntegerValue==AVAudioSessionRouteChangeReasonOldDeviceUnavailable;
                    if (externalRoute && g_background_requested && !g_background_route_suppressed &&
                        !g_audio_interrupted && jvm_bridge_scene_is_active()==0 &&
                        (!g_background_player || !g_background_player.isPlaying))
                        (void)background_retry_now_locked();
                }
            });
        }];
        [center addObserverForName:AVAudioSessionMediaServicesWereLostNotification object:nil
                           queue:nil usingBlock:^(NSNotification *note) {
            dispatch_async(dispatch_get_main_queue(), ^{
                (void)note;
                @synchronized ([AVAudioSession class]) {
                    g_audio_services_lost=YES;
                    g_audio_session_ready=NO;
                    g_audio_session_category=-1;
                    if (g_background_requested || g_background_player)
                        background_release_player_locked(BG_AUDIO_RESET);
                    background_cancel_retry_locked();
                }
            });
        }];
        [center addObserverForName:AVAudioSessionMediaServicesWereResetNotification object:nil
                           queue:nil usingBlock:^(NSNotification *note) {
            dispatch_async(dispatch_get_main_queue(), ^{
                (void)note;
                @synchronized ([AVAudioSession class]) {
                    ++g_background_resets;
                    g_audio_services_lost=NO;
                    g_audio_session_ready=NO;
                    g_audio_session_category=-1;
                    g_audio_interrupted=NO;
                    if (g_background_player)
                        background_release_player_locked(BG_AUDIO_RESET);
                    if (g_background_requested && jvm_bridge_scene_is_active()==0)
                        (void)background_retry_now_locked();
                }
            });
        }];
    });
}
int j2me_audio_background_start(void) {
    if (![NSThread isMainThread]) return 0;
    install_audio_observers();
    @synchronized ([AVAudioSession class]) {
        g_background_requested=YES;
        if (g_audio_interrupted) {
            g_background_reason=BG_AUDIO_INTERRUPTED;
            return 0;
        }
        return background_retry_now_locked()?1:0;
    }
}
void j2me_audio_background_stop(void) {
    if (![NSThread isMainThread]) return;
    @synchronized ([AVAudioSession class]) { background_stop_locked(BG_AUDIO_OFF); }
}
void j2me_audio_background_revalidate(void) {
    if (![NSThread isMainThread]) return;
    @synchronized ([AVAudioSession class]) {
        if (!g_background_requested && !g_background_player) return;
        // Never start ambient audio while the game UI is active.
        if (jvm_bridge_scene_is_active()!=0) return;
        if (jvm_bridge_background_audio_policy()!=2) {
            background_stop_locked(BG_AUDIO_INELIGIBLE);
            return;
        }
        if ([NSProcessInfo processInfo].thermalState==NSProcessInfoThermalStateCritical) {
            (void)background_play_locked();
            return;
        }
        if (g_background_thermal_suppressed) g_background_thermal_suppressed=NO;
        if (g_audio_interrupted || g_audio_services_lost || g_background_route_suppressed) return;
        if (g_background_player.isPlaying || g_background_retry_pending) return;
        // Lifecycle and power/thermal notifications are recovery triggers,
        // not periodic health polling.
        (void)background_retry_now_locked();
    }
}
/* Opportunistic check on an existing completed GC cycle. No extra thread,
 * timer, wake request or attempt to override OS suspension/interruption.
 * Only recover a silent player loss that follows previously successful play.
 * Failed/exhausted startup keeps the bounded retry policy. */
void j2me_audio_background_gc_checkpoint(void) {
    if(jvm_bridge_scene_is_active()!=0)return;
    uint64_t now=clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW);
    uint64_t next=__atomic_load_n(&g_audio_probe_next_ns,__ATOMIC_RELAXED);
    if(now<next || !__atomic_compare_exchange_n(&g_audio_probe_next_ns,&next,
        now+UINT64_C(30000000000),0,__ATOMIC_RELAXED,__ATOMIC_RELAXED))return;
    unsigned expected=0;
    if(!__atomic_compare_exchange_n(&g_audio_probe_pending,&expected,1,0,__ATOMIC_ACQ_REL,__ATOMIC_RELAXED))return;
    dispatch_async(dispatch_get_main_queue(), ^{
        @synchronized ([AVAudioSession class]) {
            if(jvm_bridge_scene_is_active()==0 && g_background_requested) {
                BOOL playingBefore=g_background_player.isPlaying;
                int reasonBefore=g_background_reason;
                BOOL attempted=NO;
                if(!playingBefore && reasonBefore==BG_AUDIO_PLAYING &&
                   !g_background_retry_pending && !g_audio_interrupted && !g_audio_services_lost &&
                   !g_background_route_suppressed && !g_background_thermal_suppressed &&
                   jvm_bridge_background_audio_policy()==2 &&
                   [NSProcessInfo processInfo].thermalState!=NSProcessInfoThermalStateCritical) {
                    attempted=YES;
                    g_audio_session_ready=NO;
                    background_release_player_locked(BG_AUDIO_FAILED);
                    (void)background_retry_now_locked();
                }
                extern void jarbox_flight_audio_sample(const char *line);
                char line[512];
                snprintf(line,sizeof(line),
                    "event=audio_probe monotonic_ms=%llu requested=%d before_playing=%d before_reason=%d attempted=%d playing=%d reason=%d interrupted=%d retry_pending=%d retry_attempts=%u failures=%llu starts=%llu stops=%llu",
                    (unsigned long long)(clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW)/UINT64_C(1000000)),
                    (int)g_background_requested,(int)playingBefore,reasonBefore,(int)attempted,
                    (int)g_background_player.isPlaying,g_background_reason,(int)g_audio_interrupted,
                    (int)g_background_retry_pending,g_background_retry_attempts,
                    (unsigned long long)g_background_failures,(unsigned long long)g_background_starts,(unsigned long long)g_background_stops);
                jarbox_flight_audio_sample(line);
            }
        }
        __atomic_store_n(&g_audio_probe_pending,0,__ATOMIC_RELEASE);
    });
}
JarBoxBackgroundAudioSnapshot j2me_audio_background_snapshot(void) {
    JarBoxBackgroundAudioSnapshot out={0};
    @synchronized ([AVAudioSession class]) {
        out.requested=g_background_requested;
        out.playing=g_background_player.isPlaying;
        out.interrupted=g_audio_interrupted;
        out.policy=jvm_bridge_background_audio_policy();
        background_load_volume_locked();
        out.volume_percent=g_background_volume_percent;
        out.player_volume_percent=g_background_player?(int)lroundf(g_background_player.volume*100.0f):-1;
        out.volume_changes=g_background_volume_changes;
        out.reason=g_background_reason;
        out.starts=g_background_starts;
        out.stops=g_background_stops;
        out.interruptions=g_background_interruptions;
        out.route_changes=g_background_routes;
        out.media_resets=g_background_resets;
        out.failures=g_background_failures;
        out.retry_pending=g_background_retry_pending;
        out.retry_attempts=(int)g_background_retry_attempts;
        out.route_suppressed=g_background_route_suppressed;
        out.thermal_suppressed=g_background_thermal_suppressed;
        out.session_ready=g_audio_session_ready;
        out.session_category=g_audio_session_category;
        out.last_error_stage=g_background_last_error_stage;
        out.last_error_code=g_background_last_error_code;
        out.retry_total=g_background_retry_total;
        out.suspended_deactivations=g_background_suspended_deactivations;
        out.resume_without_should_resume=g_background_resume_without_should_resume;
    }
    return out;
}

// ============================================================
// Game media ABI: inert native entry points. Public J2ME Players are
// Java-side objects, never native handles. Only ambient audio above can play.
// ============================================================
void j2me_audio_stop_for_vm(MiniJVM *vm) {
    if (vm) {
        // No game media handles or callbacks exist. Preserve the current
        // ambient lifecycle and independently running JVMs.
        dispatch_async(dispatch_get_main_queue(), ^{ j2me_audio_background_revalidate(); });
    }
}

void j2me_audio_stop_all(void) {
    dispatch_async(dispatch_get_main_queue(), ^{ j2me_audio_background_stop(); });
}

static s32 n_audioDiscard(Runtime *runtime, JClass *clazz) {
    (void)runtime; (void)clazz;
    return RUNTIME_STATUS_NORMAL;
}

static s32 n_audioZero(Runtime *runtime, JClass *clazz) {
    (void)clazz;
    runtime->jnienv->push_long(runtime->stack, 0);
    return RUNTIME_STATUS_NORMAL;
}

static s32 n_audioUnknownDuration(Runtime *runtime, JClass *clazz) {
    (void)clazz;
    runtime->jnienv->push_long(runtime->stack, -1);
    return RUNTIME_STATUS_NORMAL;
}

#define CLS "javax/microedition/lcdui/NativeBridge"
static java_native_method j2me_audio_methods[] = {
    {CLS, "audioCreatePlayer",     "([B)J",   n_audioZero},
    {CLS, "audioStart",            "(J)V",    n_audioDiscard},
    {CLS, "audioStop",             "(J)V",    n_audioDiscard},
    {CLS, "audioClose",            "(J)V",    n_audioDiscard},
    {CLS, "audioSetLoop",          "(JI)V",   n_audioDiscard},
    {CLS, "audioSetVolume",        "(JF)V",   n_audioDiscard},
    {CLS, "audioGetDuration",      "(J)J",    n_audioUnknownDuration},
    {CLS, "audioGetTime",          "(J)J",    n_audioZero},
    {CLS, "audioCreateMidiPlayer", "([B)J",   n_audioZero},
    {CLS, "audioMidiStart",        "(J)V",    n_audioDiscard},
    {CLS, "audioMidiStop",         "(J)V",    n_audioDiscard},
    {CLS, "audioMidiClose",        "(J)V",    n_audioDiscard},
    {CLS, "audioPlayTone",         "(III)V",  n_audioDiscard},
};
#undef CLS

void j2me_audio_reg_natives(MiniJVM *jvm) {
    native_reg_lib(jvm, j2me_audio_methods,
                   sizeof(j2me_audio_methods) / sizeof(java_native_method));
    printf("[J2ME Audio] Game media silent; native ABI registered\n");
}
