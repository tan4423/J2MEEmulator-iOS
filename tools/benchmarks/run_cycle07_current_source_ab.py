#!/usr/bin/env python3
"""Cycle 07 repaired harness v2.
Real concurrent host MiniJVM; same vs byte-identical distinct game-JAR paths.
Uses exact integrated Trim Handoff sources; only temporary extracted copies receive
atomic lock-busy counters. No product source or build artifact is modified.
"""
from pathlib import Path
import hashlib, json, os, platform, random, re, shutil, statistics, subprocess, tempfile, time, zipfile

P = Path(__file__).resolve().parent
ROOT = P.parents[1]
BUNDLE_JARS = Path(os.environ.get("JARBOX_BUNDLE_JARS", ROOT / "bundle/jars"))
ZIP_OVERLAY = ROOT / "J2MEEmulator/minijvm/utils/miniz_wrapper.c"
PREP_OVERLAY = ROOT / "J2MEEmulator/minijvm/jvm/jarbox_prepared_code_cache.h"
OUT = Path(os.environ.get("JARBOX_BENCH_OUT", P / "cycle07-current-head-no-evict-classdata-ab.json"))
BRANCH = "jarbox-cycle07-shared-classdata"
COMMIT = "dbf19a3d38a3fbebe35832fe1f2936439c0ef73c"
ARCH_SHA = "d363c006cc91295a830a9eb8ee4a2dab0e1d88450960d7f6b32007559e31eb25"
ZIP_SHA = "57330f579d9eaf2055ae81cb956b7cac2a5c35857326cfaf06ef8b7b102723c8"
PREP_SHA = "5d7b5e4bbe9e0c535b6b577fdc8f979eacd404c38b6c162939b78a6ccc2916c3"
N_CLASSES = 384
N_ADDS = 80
REPEATS = 6
STAGGER_MS = 0

def sha(p):
    h = hashlib.sha256()
    with open(p, "rb") as f:
        for block in iter(lambda: f.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()

def run(cmd, **kw):
    return subprocess.run([str(x) for x in cmd], capture_output=True, text=True, **kw)

def replace_once(source, old, new, label):
    count = source.count(old)
    if count != 1:
        raise RuntimeError(f"{label}: expected exactly one anchor, found {count}")
    return source.replace(old, new, 1)

def instrument_zip(path):
    s = path.read_text(encoding="utf-8")
    anchor = """#if defined(__APPLE__) || defined(__linux__)
#include <pthread.h>
#include <sys/stat.h>
#include <stdatomic.h>
#endif"""
    counters = anchor + """
#if defined(__APPLE__) || defined(__linux__)
/* Cycle 07 diagnostic: process-wide counters increment only on lock-busy paths. */
_Atomic uint64_t jarbox_lab_zip_lookup_busy;
_Atomic uint64_t jarbox_lab_zip_trim_busy;
_Atomic uint64_t jarbox_lab_zip_reader_eviction_count;
#endif"""
    s = replace_once(s, anchor, counters, "ZIP atomic counter insertion")
    old = "static _Atomic int jarbox_classpath_trim_pending;"
    new = old + """
uint64_t jarbox_lab_zip_cache_bytes(void) { return (uint64_t)jarbox_classpath_data_bytes; }
uint64_t jarbox_lab_zip_cache_entries(void) { return (uint64_t)jarbox_classpath_data_count; }
uint64_t jarbox_lab_zip_reader_count(void) {
    uint64_t count = 0;
    for (unsigned i = 0; i < JARBOX_CLASSPATH_CACHE_SLOTS; ++i)
        if (jarbox_classpath_cache[i].path) ++count;
    return count;
}
uint64_t jarbox_lab_zip_reader_evictions(void) {
    return atomic_load_explicit(&jarbox_lab_zip_reader_eviction_count, memory_order_relaxed);
}"""
    s = replace_once(s, old, new, "ZIP cache snapshot getters")
    old = """        reader = jarbox_classpath_victim();
        jarbox_classpath_close(reader);"""
    new = """        reader = jarbox_classpath_victim();
        if (reader->path)
            atomic_fetch_add_explicit(&jarbox_lab_zip_reader_eviction_count, 1, memory_order_relaxed);
        jarbox_classpath_close(reader);"""
    s = replace_once(s, old, new, "actual ZIP reader eviction counter")
    old = """    while (atomic_load(&jarbox_classpath_trim_pending)) {
        if (pthread_mutex_trylock(&jarbox_classpath_lock) != 0) return;
        jarbox_classpath_trim_locked();
        pthread_mutex_unlock(&jarbox_classpath_lock);
    }"""
    new = """    while (atomic_load(&jarbox_classpath_trim_pending)) {
        if (pthread_mutex_trylock(&jarbox_classpath_lock) != 0) {
            atomic_fetch_add_explicit(&jarbox_lab_zip_trim_busy, 1, memory_order_relaxed);
            return;
        }
        jarbox_classpath_trim_locked();
        pthread_mutex_unlock(&jarbox_classpath_lock);
    }"""
    s = replace_once(s, old, new, "ZIP trim busy counter")
    old = """    if (hit_kind) *hit_kind = 0;
    if (!jarpath || !filename || !buf) return -1;
    if (pthread_mutex_trylock(&jarbox_classpath_lock) != 0)
        return zip_loadfile(jarpath, filename, buf);"""
    new = """    if (hit_kind) *hit_kind = 0;
    if (!jarpath || !filename || !buf) return -1;
    if (pthread_mutex_trylock(&jarbox_classpath_lock) != 0) {
        atomic_fetch_add_explicit(&jarbox_lab_zip_lookup_busy, 1, memory_order_relaxed);
        return zip_loadfile(jarpath, filename, buf);
    }"""
    s = replace_once(s, old, new, "ZIP lookup busy counter")
    old_checked = """    if (pthread_mutex_trylock(&jarbox_classpath_lock) != 0)
        return zip_loadfile_alloc_checked(jarpath, filename,
                                          jarbox_classpath_bytebuf_allocate,
                                          buf, expected);"""
    new_checked = """    if (pthread_mutex_trylock(&jarbox_classpath_lock) != 0) {
        atomic_fetch_add_explicit(&jarbox_lab_zip_lookup_busy, 1, memory_order_relaxed);
        return zip_loadfile_alloc_checked(jarpath, filename,
                                          jarbox_classpath_bytebuf_allocate,
                                          buf, expected);
    }"""
    s = replace_once(s, old_checked, new_checked, "checked class-data lock-busy counter")
    path.write_text(s, encoding="utf-8")

def instrument_prepared(path):
    s = path.read_text(encoding="utf-8")
    anchor = "static unsigned jarbox_prepared_count;"
    counters = anchor + """
/* Cycle 07 diagnostic: count only failed try-lock admissions. */
_Atomic uint64_t jarbox_lab_prepared_lookup_busy;
_Atomic uint64_t jarbox_lab_prepared_publish_busy;
_Atomic uint64_t jarbox_lab_prepared_trim_busy;
uint64_t jarbox_lab_prepared_cache_bytes(void) { return (uint64_t)jarbox_prepared_bytes; }
uint64_t jarbox_lab_prepared_cache_entries(void) { return (uint64_t)jarbox_prepared_count; }
"""
    s = replace_once(s, anchor, counters, "Prepared atomic counter insertion")
    old = """    while (atomic_load(&jarbox_prepared_trim_pending)) {
        if (pthread_mutex_trylock(&jarbox_prepared_lock) != 0) return;
        jarbox_prepared_trim_locked();
        pthread_mutex_unlock(&jarbox_prepared_lock);
    }"""
    new = """    while (atomic_load(&jarbox_prepared_trim_pending)) {
        if (pthread_mutex_trylock(&jarbox_prepared_lock) != 0) {
            atomic_fetch_add_explicit(&jarbox_lab_prepared_trim_busy, 1, memory_order_relaxed);
            return;
        }
        jarbox_prepared_trim_locked();
        pthread_mutex_unlock(&jarbox_prepared_lock);
    }"""
    s = replace_once(s, old, new, "Prepared trim busy counter")
    old = """    if (!hash || !method->pos_2_label || pthread_mutex_trylock(&jarbox_prepared_lock) != 0) return 0;
    jarbox_prepared_trim_locked();"""
    new = """    if (!hash || !method->pos_2_label) return 0;
    if (pthread_mutex_trylock(&jarbox_prepared_lock) != 0) {
        atomic_fetch_add_explicit(&jarbox_lab_prepared_lookup_busy, 1, memory_order_relaxed);
        return 0;
    }
    jarbox_prepared_trim_locked();"""
    s = replace_once(s, old, new, "Prepared lookup busy counter")
    old = """    if (pthread_mutex_trylock(&jarbox_prepared_lock) != 0) return;
    jarbox_prepared_trim_locked();"""
    new = """    if (pthread_mutex_trylock(&jarbox_prepared_lock) != 0) {
        atomic_fetch_add_explicit(&jarbox_lab_prepared_publish_busy, 1, memory_order_relaxed);
        return;
    }
    jarbox_prepared_trim_locked();"""
    s = replace_once(s, old, new, "Prepared publish busy counter")
    path.write_text(s, encoding="utf-8")


def instrument_classpath_path(path):
    s = path.read_text(encoding="utf-8")
    old = """            iret = zip_classpath_loadfile_stat(utf8_cstr(pClassPath), utf8_cstr(path), bytebuf,
                                                &hit_kind, have_stat ? &initial : NULL);"""
    new = old + """
            if (strstr(utf8_cstr(path), "U0.class") || strstr(utf8_cstr(path), "ShareMain.class"))
                fprintf(stderr, "JBPATH %s %s hit=%d ret=%d\\n",
                        utf8_cstr(pClassPath), utf8_cstr(path), hit_kind, iret);"""
    s = replace_once(s, old, new, "classpath path audit")
    path.write_text(s, encoding="utf-8")

C_SOURCE = r"""
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "jvm.h"
#include "jarbox_resource_owner.h"
#include "jvm_util.h"
#include "arraylist.h"
#include "garbage.h"

extern _Atomic uint64_t jarbox_lab_zip_lookup_busy;
extern _Atomic uint64_t jarbox_lab_zip_trim_busy;
extern _Atomic uint64_t jarbox_lab_prepared_lookup_busy;
extern _Atomic uint64_t jarbox_lab_prepared_publish_busy;
extern _Atomic uint64_t jarbox_lab_prepared_trim_busy;
extern uint64_t jarbox_lab_zip_cache_bytes(void);
extern uint64_t jarbox_lab_zip_cache_entries(void);
extern uint64_t jarbox_lab_zip_reader_count(void);
extern uint64_t jarbox_lab_zip_reader_evictions(void);
extern uint64_t jarbox_lab_prepared_cache_bytes(void);
extern uint64_t jarbox_lab_prepared_cache_entries(void);

typedef struct {
    const char *rt;
    char app[2048], id[16], save[512];
    int rc, stagger_ms;
    uint64_t probes, hits, negative, prepared_candidates, prepared_hits, prepared_hit_bytes;
    uint64_t resource_data_calls, resource_data_hits, resource_data_fallback;
    uint64_t resource_data_cache_hits, resource_data_cache_negative_hits, resource_data_cache_misses;
    unsigned resource_mask;
    uint64_t cpu, wall, load_start_ns, load_end_ns;
} Job;

static pthread_barrier_t barrier;
static pthread_barrier_t loaded_barrier;
static uint64_t now(clockid_t id) {
    struct timespec t;
    if (clock_gettime(id, &t)) abort();
    return (uint64_t)t.tv_sec * 1000000000ULL + (uint64_t)t.tv_nsec;
}

static void *work(void *p) {
    Job *j = (Job *)p;
    pthread_barrier_wait(&barrier);
    if (j->stagger_ms > 0) {
        struct timespec delay = {j->stagger_ms / 1000, (j->stagger_ms % 1000) * 1000000L};
        nanosleep(&delay, NULL);
    }
    uint64_t t = now(CLOCK_THREAD_CPUTIME_ID), w = now(CLOCK_MONOTONIC_RAW);
    MiniJVM *vm = jvm_create();
    if (!vm) {
        j->rc = 2;
        pthread_barrier_wait(&loaded_barrier);
        return NULL;
    }
    if (!jarbox_native_heap_register_vm(vm)) {
        j->rc = 3;
        pthread_barrier_wait(&loaded_barrier);
        jvm_destroy(vm);
        return NULL;
    }
    uint64_t key = jarbox_native_heap_key_for_vm(vm);
    vm->jdwp_enable = 0;
    vm->max_heap_size = 64 * 1024 * 1024;
    vm->garbage_collect_period_ms = 200;
    vm->heap_overload_percent = 70;
    char *separator = strchr(j->app, ':');
    if (!separator) {
        j->rc = 10;
    } else {
        *separator = 0;
        int configured = jb_resource_configure(&vm->session->resource_owner,
                                                (char *)j->rt, j->app, separator + 1);
        *separator = ':';
        j->resource_mask = vm->session->resource_owner.admitted_mask;
        if (!configured || j->resource_mask != 7) j->rc = 11;
    }
    j->load_start_ns = now(CLOCK_MONOTONIC_RAW);
    if (!j->rc) j->rc = jvm_init(vm, (char *)j->rt, j->app);
    if (!j->rc) {
        ArrayList *args = arraylist_create(0);
        arraylist_push_back(args, j->id);
        arraylist_push_back(args, j->save);
        jb_resource_phase(&vm->session->resource_owner, 2);
        j->rc = call_main(vm, "ShareMain", args);
        arraylist_destroy(args);
    }
    j->load_end_ns = now(CLOCK_MONOTONIC_RAW);
    if (vm->session) {
        j->probes = __atomic_load_n(&vm->session->shared_zip_probes, __ATOMIC_RELAXED);
        j->hits = __atomic_load_n(&vm->session->shared_zip_hits, __ATOMIC_RELAXED);
        j->negative = __atomic_load_n(&vm->session->shared_zip_negative_hits, __ATOMIC_RELAXED);
        j->prepared_candidates = __atomic_load_n(&vm->session->shared_prepared_candidates, __ATOMIC_RELAXED);
        j->prepared_hits = __atomic_load_n(&vm->session->shared_prepared_hits, __ATOMIC_RELAXED);
        j->prepared_hit_bytes = __atomic_load_n(&vm->session->shared_prepared_hit_bytes, __ATOMIC_RELAXED);
        j->resource_data_calls = __atomic_load_n(&vm->session->resource_owner.data_calls, __ATOMIC_RELAXED);
        j->resource_data_hits = __atomic_load_n(&vm->session->resource_owner.data_hits, __ATOMIC_RELAXED);
        j->resource_data_fallback = __atomic_load_n(&vm->session->resource_owner.data_fallback, __ATOMIC_RELAXED);
        j->resource_data_cache_hits = __atomic_load_n(&vm->session->resource_owner.data_cache_hits, __ATOMIC_RELAXED);
        j->resource_data_cache_negative_hits = __atomic_load_n(&vm->session->resource_owner.data_cache_negative_hits, __ATOMIC_RELAXED);
        j->resource_data_cache_misses = __atomic_load_n(&vm->session->resource_owner.data_cache_misses, __ATOMIC_RELAXED);
    }
    /* Keep every VM alive after class loading until all staggered peers finish. */
    pthread_barrier_wait(&loaded_barrier);
    if (vm->collector) {
        vm->collector->exit_flag = 1;
        jarbox_session_begin_stop(vm->session);
        gc_request_thread_status(vm->collector, GARBAGE_THREAD_STOP);
        thread_stop_all(vm);
    }
    jvm_destroy(vm);
    jarbox_native_heap_unregister_key(key);
    j->cpu = now(CLOCK_THREAD_CPUTIME_ID) - t;
    j->wall = now(CLOCK_MONOTONIC_RAW) - w;
    return NULL;
}

static int batch(char **argv, int n, int base, int measured) {
    Job j[4] = {0};
    pthread_t th[4];
    int distinct = !strcmp(argv[6], "distinct");
    int stagger_interval_ms = atoi(argv[8]);
    pthread_barrier_init(&barrier, NULL, n + 1);
    pthread_barrier_init(&loaded_barrier, NULL, n);
    for (int i = 0; i < n; ++i) {
        j[i].rt = argv[1];
        j[i].stagger_ms = i * stagger_interval_ms;
        char game_path[1024];
        if (distinct)
            snprintf(game_path, sizeof(game_path), "%s/vm%d/share.jar", argv[7], i);
        else
            snprintf(game_path, sizeof(game_path), "%s/share.jar", argv[7]);
        snprintf(j[i].app, sizeof(j[i].app), "%s:%s", argv[2], game_path);
        snprintf(j[i].id, sizeof(j[i].id), "%d", base + i);
        snprintf(j[i].save, sizeof(j[i].save), "%s/%s", argv[3], j[i].id);
        if (mkdir(j[i].save, 0700)) return 4;
        if (pthread_create(&th[i], NULL, work, &j[i])) abort();
    }
    uint64_t t = now(CLOCK_PROCESS_CPUTIME_ID), w = now(CLOCK_MONOTONIC_RAW);
    pthread_barrier_wait(&barrier);
    for (int i = 0; i < n; ++i) pthread_join(th[i], NULL);
    uint64_t cpu = now(CLOCK_PROCESS_CPUTIME_ID) - t;
    uint64_t wall = now(CLOCK_MONOTONIC_RAW) - w;
    pthread_barrier_destroy(&loaded_barrier);
    pthread_barrier_destroy(&barrier);

    for (int i = 0; i < n; ++i) {
        char path[600], buf[128] = {0}, expected[128];
        snprintf(path, sizeof(path), "%s/state.txt", j[i].save);
        snprintf(expected, sizeof(expected), "PASS %d %lld\n", base + i,
                 (long long)62208 * (base + i) + 2635776LL);
        FILE *f = fopen(path, "r");
        if (!f) { fprintf(stderr, "missing state %s rc=%d\n", path, j[i].rc); return 5; }
        size_t len = fread(buf, 1, sizeof(buf) - 1, f);
        fclose(f);
        if (j[i].rc || len != strlen(expected) || strcmp(expected, buf) ||
            !j[i].probes || !j[i].prepared_candidates) {
            fprintf(stderr, "bad state=%s expect=%s rc=%d probes=%llu prep=%llu\n",
                    buf, expected, j[i].rc, (unsigned long long)j[i].probes,
                    (unsigned long long)j[i].prepared_candidates);
            return 6;
        }
        if (measured) {
            printf("JBWORK %d %llu %llu %llu %llu %llu %llu %llu %llu\n",
                i,
                (unsigned long long)j[i].probes,
                (unsigned long long)j[i].hits,
                (unsigned long long)j[i].negative,
                (unsigned long long)j[i].prepared_candidates,
                (unsigned long long)j[i].prepared_hits,
                (unsigned long long)j[i].prepared_hit_bytes,
                (unsigned long long)j[i].cpu,
                (unsigned long long)j[i].wall);
            printf("JBINTERVAL %d %llu %llu\n", i,
                (unsigned long long)j[i].load_start_ns,
                (unsigned long long)j[i].load_end_ns);
            printf("JBDATA %d %llu %llu %llu %u %llu %llu %llu\n", i,
                (unsigned long long)j[i].resource_data_calls,
                (unsigned long long)j[i].resource_data_hits,
                (unsigned long long)j[i].resource_data_fallback,
                j[i].resource_mask,
                (unsigned long long)j[i].resource_data_cache_hits,
                (unsigned long long)j[i].resource_data_cache_negative_hits,
                (unsigned long long)j[i].resource_data_cache_misses);
        }
    }
    if (measured) printf("JBRESULT %llu %llu\n", (unsigned long long)cpu, (unsigned long long)wall);
    return 0;
}

int main(int argc, char **argv) {
    if (argc != 9) return 2;
    int n = atoi(argv[4]), warm = atoi(argv[5]);
    if (n < 1 || n > 4) return 2;
    if (warm) {
        int r = batch(argv, 1, 9, 0);
        if (r) return r;
    }
    atomic_store_explicit(&jarbox_lab_zip_lookup_busy, 0, memory_order_relaxed);
    atomic_store_explicit(&jarbox_lab_zip_trim_busy, 0, memory_order_relaxed);
    atomic_store_explicit(&jarbox_lab_prepared_lookup_busy, 0, memory_order_relaxed);
    atomic_store_explicit(&jarbox_lab_prepared_publish_busy, 0, memory_order_relaxed);
    atomic_store_explicit(&jarbox_lab_prepared_trim_busy, 0, memory_order_relaxed);
    int rc = batch(argv, n, 1, 1);
    if (rc) return rc;
    printf("JBBUSY %llu %llu %llu %llu %llu\n",
        (unsigned long long)atomic_load_explicit(&jarbox_lab_zip_lookup_busy, memory_order_relaxed),
        (unsigned long long)atomic_load_explicit(&jarbox_lab_zip_trim_busy, memory_order_relaxed),
        (unsigned long long)atomic_load_explicit(&jarbox_lab_prepared_lookup_busy, memory_order_relaxed),
        (unsigned long long)atomic_load_explicit(&jarbox_lab_prepared_publish_busy, memory_order_relaxed),
        (unsigned long long)atomic_load_explicit(&jarbox_lab_prepared_trim_busy, memory_order_relaxed));
    printf("JBCACHE %llu %llu %llu %llu %llu %llu\n",
        (unsigned long long)jarbox_lab_zip_cache_bytes(),
        (unsigned long long)jarbox_lab_zip_cache_entries(),
        (unsigned long long)jarbox_lab_zip_reader_count(),
        (unsigned long long)jarbox_lab_zip_reader_evictions(),
        (unsigned long long)jarbox_lab_prepared_cache_bytes(),
        (unsigned long long)jarbox_lab_prepared_cache_entries());
    return 0;
}
"""

WORK_FIELDS = [
    "index", "zip_probes", "zip_hits", "zip_negative",
    "prepared_candidates", "prepared_hits", "prepared_hit_bytes",
    "thread_cpu_ns", "thread_wall_ns"
]
BUSY_FIELDS = ["zip_lookup_busy", "zip_trim_busy", "prepared_lookup_busy",
               "prepared_publish_busy", "prepared_trim_busy"]

def parse_run(p, n):
    if p.returncode:
        raise RuntimeError(f"VM fixture exit={p.returncode}\nstdout={p.stdout[-4000:]}\nstderr={p.stderr[-4000:]}")
    result = re.findall(r"^JBRESULT (\d+) (\d+)$", p.stdout, re.M)
    work = re.findall(r"^JBWORK (\d+) (.+)$", p.stdout, re.M)
    busy = re.findall(r"^JBBUSY (\d+) (\d+) (\d+) (\d+) (\d+)$", p.stdout, re.M)
    cache = re.findall(r"^JBCACHE (\d+) (\d+) (\d+) (\d+) (\d+) (\d+)$", p.stdout, re.M)
    if len(result) != 1 or len(work) != n or len(busy) != 1 or len(cache) != 1:
        raise RuntimeError(f"bad output shape: result={len(result)} workers={len(work)} busy={len(busy)} cache={len(cache)}\n{p.stdout}\n{p.stderr}")
    workers = []
    for idx, tail in work:
        vals = [int(x) for x in tail.split()]
        if len(vals) != len(WORK_FIELDS) - 1:
            raise RuntimeError(f"worker field count {len(vals)} != {len(WORK_FIELDS)-1}: {tail}")
        row = dict(zip(WORK_FIELDS[1:], vals))
        row["index"] = int(idx)
        workers.append(row)
    intervals = re.findall(r"^JBINTERVAL (\d+) (\d+) (\d+)$", p.stdout, re.M)
    data_rows = re.findall(r"^JBDATA (\d+) (\d+) (\d+) (\d+) (\d+) (\d+) (\d+) (\d+)$", p.stdout, re.M)
    if len(data_rows) != n:
        raise RuntimeError(f"resource data rows {len(data_rows)} != {n}")
    resource_data = [{"index": int(i), "calls": int(c), "hits": int(h), "fallback": int(f), "mask": int(m), "cache_hits": int(ch), "cache_negative_hits": int(nh), "cache_misses": int(cm)} for i,c,h,f,m,ch,nh,cm in data_rows]
    if any(x["mask"] != 7 or x["calls"] == 0 for x in resource_data):
        raise RuntimeError(f"product class-data path not active: {resource_data}")
    if len(intervals) != n:
        raise RuntimeError(f"interval count {len(intervals)} != {n}")
    interval_map = {int(i): (int(a), int(z)) for i, a, z in intervals}
    for worker in workers:
        worker["load_start_ns"], worker["load_end_ns"] = interval_map[worker["index"]]
    overlap_ns = max(0, min(v[1] for v in interval_map.values()) - max(v[0] for v in interval_map.values()))
    busy_row = dict(zip(BUSY_FIELDS, [int(x) for x in busy[0]]))
    cache_fields = ["zip_data_bytes", "zip_data_entries", "zip_readers", "zip_reader_evictions",
                    "prepared_bytes", "prepared_entries"]
    cache_row = dict(zip(cache_fields, [int(x) for x in cache[0]]))
    return {"cpu_ns": int(result[0][0]), "wall_ns": int(result[0][1]),
            "workers": workers, "busy": busy_row, "cache": cache_row,
            "load_overlap_ns": overlap_ns, "resource_data": resource_data}

def median(values):
    return statistics.median(values) if values else None

def summarize(rows, n, warm, stagger_ms):
    same = {x["block"]: x for x in rows if x["mode"] == "same"}
    distinct = {x["block"]: x for x in rows if x["mode"] == "distinct"}
    paired_cpu = [100.0 * (distinct[b]["cpu_ns"] / same[b]["cpu_ns"] - 1.0) for b in same]
    paired_wall = [100.0 * (distinct[b]["wall_ns"] / same[b]["wall_ns"] - 1.0) for b in same]
    def total(row, field):
        return sum(w[field] for w in row["workers"])
    def ratio(row, num, den):
        d = total(row, den)
        return total(row, num) / d if d else 0.0
    def busy_ratio(row, field, den):
        d = total(row, den)
        return row["busy"][field] / d if d else 0.0
    same_rows = list(same.values())
    distinct_rows = list(distinct.values())
    def cache_median(rows, field):
        return median([x["cache"][field] for x in rows])
    same_zip_bytes = cache_median(same_rows, "zip_data_bytes")
    distinct_zip_bytes = cache_median(distinct_rows, "zip_data_bytes")
    return {
        "sessions": n, "warmup_one_vm": bool(warm), "stagger_ms": stagger_ms,
        "load_overlap_ms_median": median([x["load_overlap_ns"] / 1e6 for x in same_rows]),
        "same_resource_data_calls_median": median([sum(w["calls"] for w in x["resource_data"]) for x in same_rows]),
        "same_resource_data_hits_median": median([sum(w["hits"] for w in x["resource_data"]) for x in same_rows]),
        "same_resource_data_fallback_median": median([sum(w["fallback"] for w in x["resource_data"]) for x in same_rows]),
        "paired_blocks": len(paired_cpu),
        "same_cpu_ms_median": median([x["cpu_ns"] / 1e6 for x in same_rows]),
        "distinct_cpu_ms_median": median([x["cpu_ns"] / 1e6 for x in distinct_rows]),
        "distinct_vs_same_cpu_delta_pct_median": median(paired_cpu),
        "same_cpu_wins": sum(x > 0 for x in paired_cpu),
        "distinct_cpu_wins": sum(x < 0 for x in paired_cpu),
        "same_wall_ms_median": median([x["wall_ns"] / 1e6 for x in same_rows]),
        "distinct_wall_ms_median": median([x["wall_ns"] / 1e6 for x in distinct_rows]),
        "distinct_vs_same_wall_delta_pct_median": median(paired_wall),
        "same_wall_wins": sum(x > 0 for x in paired_wall),
        "distinct_wall_wins": sum(x < 0 for x in paired_wall),
        "same_zip_positive_hit_rate_median": median([ratio(x, "zip_hits", "zip_probes") for x in same_rows]),
        "distinct_zip_positive_hit_rate_median": median([ratio(x, "zip_hits", "zip_probes") for x in distinct_rows]),
        "same_zip_negative_hit_rate_median": median([ratio(x, "zip_negative", "zip_probes") for x in same_rows]),
        "distinct_zip_negative_hit_rate_median": median([ratio(x, "zip_negative", "zip_probes") for x in distinct_rows]),
        "same_prepared_hit_rate_median": median([ratio(x, "prepared_hits", "prepared_candidates") for x in same_rows]),
        "distinct_prepared_hit_rate_median": median([ratio(x, "prepared_hits", "prepared_candidates") for x in distinct_rows]),
        "same_zip_lookup_busy_rate_median": median([busy_ratio(x, "zip_lookup_busy", "zip_probes") for x in same_rows]),
        "distinct_zip_lookup_busy_rate_median": median([busy_ratio(x, "zip_lookup_busy", "zip_probes") for x in distinct_rows]),
        "same_prepared_lookup_busy_rate_median": median([busy_ratio(x, "prepared_lookup_busy", "prepared_candidates") for x in same_rows]),
        "distinct_prepared_lookup_busy_rate_median": median([busy_ratio(x, "prepared_lookup_busy", "prepared_candidates") for x in distinct_rows]),
        "same_prepared_publish_busy_rate_median": median([busy_ratio(x, "prepared_publish_busy", "prepared_candidates") for x in same_rows]),
        "distinct_prepared_publish_busy_rate_median": median([busy_ratio(x, "prepared_publish_busy", "prepared_candidates") for x in distinct_rows]),
        "same_zip_data_bytes_median": same_zip_bytes,
        "distinct_zip_data_bytes_median": distinct_zip_bytes,
        "same_zip_data_entries_median": cache_median(same_rows, "zip_data_entries"),
        "distinct_zip_data_entries_median": cache_median(distinct_rows, "zip_data_entries"),
        "same_zip_readers_median": cache_median(same_rows, "zip_readers"),
        "distinct_zip_readers_median": cache_median(distinct_rows, "zip_readers"),
        "same_zip_reader_evictions_median": cache_median(same_rows, "zip_reader_evictions"),
        "distinct_zip_reader_evictions_median": cache_median(distinct_rows, "zip_reader_evictions"),
        "same_prepared_bytes_median": cache_median(same_rows, "prepared_bytes"),
        "distinct_prepared_bytes_median": cache_median(distinct_rows, "prepared_bytes"),
        "same_prepared_entries_median": cache_median(same_rows, "prepared_entries"),
        "distinct_prepared_entries_median": cache_median(distinct_rows, "prepared_entries"),
        "same_zip_data_bytes_reduction_pct_vs_distinct": (100.0 * (1.0 - same_zip_bytes / distinct_zip_bytes)
                                                          if distinct_zip_bytes else None),
    }


def patch_shared_class_data(jvm_dir):
    source = jvm_dir / "jni_io.c"
    text = source.read_text(encoding="utf-8")
    start = text.index("    class_bytes=bytebuf_create(16);")
    end_line = "    ((s32*)status->arr_body)[0]=success?0:absent?1:-2;"
    end = text.index(end_line, start) + len(end_line)
    direct = """    int ret=zip_loadfile_alloc_checked(p,n,jarbox_zip_allocate_java_array,&read,&admitted->identity);
    int unchanged=jb_resource_recheck(admitted)&&jb_resource_active(o)&&
                  jarbox_session_phase(s)<JARBOX_SESSION_STOPPING;
    success=ret==0&&read.array&&unchanged;
    absent=ret==1&&unchanged;
    ((s32*)status->arr_body)[0]=success?0:absent?1:-2;"""
    base_text = text[:start] + direct + text[end:]
    base = jvm_dir / "jni_io_direct.c"
    base.write_text(base_text, encoding="utf-8")
    return base, source


def summarize_ab(rows, n, warm):
    blocks = sorted({x["block"] for x in rows})
    def get(variant, mode):
        return {x["block"]: x for x in rows if x["variant"] == variant and x["mode"] == mode}
    def paired(a, b, mode, field):
        aa, bb = get(a, mode), get(b, mode)
        vals = [100.0 * (bb[k][field] / aa[k][field] - 1.0)
                for k in blocks if k in aa and k in bb and aa[k][field] > 0]
        return {"median_pct": median(vals), "shared_faster_wins": sum(v < 0 for v in vals),
                "direct_faster_wins": sum(v > 0 for v in vals), "pairs": len(vals)}
    def med(variant, mode, field):
        return median([x[field] for x in rows if x["variant"] == variant and x["mode"] == mode])
    def data_sum(variant, mode, field):
        return median([sum(w[field] for w in x["resource_data"])
                       for x in rows if x["variant"] == variant and x["mode"] == mode])
    def cache_rate(variant, mode):
        rates=[]
        for x in rows:
            if x["variant"] == variant and x["mode"] == mode:
                h=sum(w["cache_hits"] for w in x["resource_data"])
                nh=sum(w["cache_negative_hits"] for w in x["resource_data"])
                m=sum(w["cache_misses"] for w in x["resource_data"])
                if h+nh+m: rates.append((h+nh)/(h+nh+m))
        return median(rates)
    def positive_cache_rate(variant, mode):
        rates=[]
        for x in rows:
            if x["variant"] == variant and x["mode"] == mode:
                h=sum(w["cache_hits"] for w in x["resource_data"])
                nh=sum(w["cache_negative_hits"] for w in x["resource_data"])
                m=sum(w["cache_misses"] for w in x["resource_data"])
                if h+nh+m: rates.append(h/(h+nh+m))
        return median(rates)
    modes = ["same"] if n == 1 else ["same", "distinct"]
    out={"sessions":n,"warmup_one_vm":bool(warm),"paired_blocks":len(blocks),
         "minimum_verified_load_overlap_ms":min(x["load_overlap_ns"] for x in rows)/1e6,
         "modes":modes}
    for mode in modes:
        out[mode]={
            "shared_vs_direct_cpu":paired("direct","shared",mode,"cpu_ns"),
            "shared_vs_direct_wall":paired("direct","shared",mode,"wall_ns"),
            "direct_cpu_ms_median":med("direct",mode,"cpu_ns")/1e6,
            "shared_cpu_ms_median":med("shared",mode,"cpu_ns")/1e6,
            "direct_wall_ms_median":med("direct",mode,"wall_ns")/1e6,
            "shared_wall_ms_median":med("shared",mode,"wall_ns")/1e6,
            "shared_classdata_cache_hit_rate_median":cache_rate("shared",mode),
            "shared_classdata_positive_cache_hit_rate_median":positive_cache_rate("shared",mode),
            "shared_classdata_cache_positive_hits_median":data_sum("shared",mode,"cache_hits"),
            "shared_classdata_cache_negative_hits_median":data_sum("shared",mode,"cache_negative_hits"),
            "shared_classdata_cache_miss_or_bypass_median":data_sum("shared",mode,"cache_misses"),
            "shared_resource_data_calls_median":data_sum("shared",mode,"calls"),
            "shared_resource_fallback_median":data_sum("shared",mode,"fallback"),
            "shared_zip_data_bytes_median":median([x["cache"]["zip_data_bytes"] for x in rows if x["variant"]=="shared" and x["mode"]==mode]),
            "shared_zip_readers_median":median([x["cache"]["zip_readers"] for x in rows if x["variant"]=="shared" and x["mode"]==mode]),
            "shared_zip_reader_evictions_median":median([x["cache"]["zip_reader_evictions"] for x in rows if x["variant"]=="shared" and x["mode"]==mode]),
        }
    if n > 1:
        for variant in ("direct","shared"):
            same, distinct = get(variant,"same"), get(variant,"distinct")
            vals=[100.0*(distinct[k]["cpu_ns"]/same[k]["cpu_ns"]-1.0) for k in blocks]
            out[variant+"_distinct_vs_same_cpu_delta_pct_median"]=median(vals)
            out[variant+"_distinct_vs_same_cpu_wins"]=sum(v<0 for v in vals)
    return out



def patch_first_miss_status(path):
    text = path.read_text(encoding="utf-8")
    old = "else if (cached_miss) *hit_kind = 2;"
    new = "else if (cached_miss || definitive_miss) *hit_kind = 2;"
    replace_once(text, old, new, "first definitive miss status")
    path.write_text(text.replace(old, new, 1), encoding="utf-8")



def patch_checked_fallback(path):
    text = path.read_text(encoding="utf-8")
    signature = "s32 zip_classpath_loadfile_stat(const char *jarpath, const char *filename, ByteBuf *buf, int *hit_kind, const struct stat *initial) {"
    callback = """static void *jarbox_classpath_bytebuf_allocate(s32 size, void *context) {
    ByteBuf *buf = context;
    if (!buf || size < 0) return NULL;
    if ((u32)size > buf->_alloc_size) bytebuf_expand(buf, (u32)size);
    if (!buf->buf || (u32)size > buf->_alloc_size) return NULL;
    buf->rp = 0;
    buf->wp = (u32)size;
    return buf->buf;
}

"""
    text = replace_once(text, signature, callback + signature, "checked ByteBuf fallback callback")
    old_lock = "return zip_loadfile(jarpath, filename, buf);"
    new_lock = "return zip_loadfile_alloc_checked(jarpath, filename, jarbox_classpath_bytebuf_allocate, buf, initial);"
    start = text.index(signature)
    pos = text.index(old_lock, start)
    text = text[:pos] + new_lock + text[pos + len(old_lock):]
    old_tail = "return fallback ? zip_loadfile(jarpath, filename, buf) : ret;"
    new_tail = "return fallback ? zip_loadfile_alloc_checked(jarpath, filename, jarbox_classpath_bytebuf_allocate, buf, initial) : ret;"
    text = replace_once(text, old_tail, new_tail, "cache-admission checked fallback")
    path.write_text(text, encoding="utf-8")


def main():
    os.environ["JARBOX_LAB_CLASS_DATA"] = "1"
    assert not OUT.exists(), f"refusing to overwrite {OUT}"
    assert (ROOT / "J2MEEmulator/minijvm/jvm/jni_io.c").is_file()
    assert (ROOT / "J2MEEmulator/minijvm/utils/miniz_wrapper.c").is_file()
    assert (BUNDLE_JARS / "minijvm_rt.jar").is_file()
    assert (BUNDLE_JARS / "j2me_api.jar").is_file()

    report = {
        "schema": 1, "cycle": "07-current-head-no-evict-classdata-ab", "status": "RUNNING",
        "scope": "Exact-current-checkout direct-vs-production-checked-shared-class-data host A/B; product boot/API JARs, JARBOX_RESOURCE_FAST, resource-owner admission, 1/2/4 VMs cold/warm, same/distinct app-JAR paths, exact digest, cache hit/miss, lock-busy, reader eviction and overlap evidence. Host only; no iOS claim.",
        "source_branch": BRANCH, "source_commit": COMMIT,
        "stagger_ms": STAGGER_MS,
        "cache_geometry": {"zip_reader_slots": 4, "boot_and_api_paths_shared": True},
        "source_tree_jni_io_sha256": sha(ROOT / "J2MEEmulator/minijvm/jvm/jni_io.c"),
        "source_tree_resource_owner_sha256": sha(ROOT / "J2MEEmulator/minijvm/jvm/jarbox_resource_owner.h"),
        "source_tree_zip_sha256": sha(ZIP_OVERLAY), "source_tree_prepared_header_sha256": sha(PREP_OVERLAY),
        "method_fixture": {"classes": N_CLASSES, "additions_per_method": N_ADDS, "calls_per_method": 2,
                           "expected_state_formula": "62208*id + 2635776"},
        "environment": {"platform": platform.platform(), "python": platform.python_version(),
                        "gcc": run(["gcc", "--version"]).stdout.splitlines()[0],
                        "javac": run(["javac", "-version"]).stderr.strip() or run(["javac", "-version"]).stdout.strip()},
        "builds": [], "samples": [], "summary": []
    }
    def save():
        tmp = OUT.with_suffix(".json.tmp")
        tmp.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        os.replace(tmp, OUT)

    rng = random.Random(7027)
    with tempfile.TemporaryDirectory(prefix="jarbox-cycle07-current-head-") as td:
        t = Path(td)
        core = t / "J2MEEmulator/minijvm"
        shutil.copytree(ROOT / "J2MEEmulator/minijvm", core)
        boot = t / "boot"
        boot.mkdir()
        for name in ("minijvm_rt.jar", "j2me_api.jar"):
            shutil.copy2(BUNDLE_JARS / name, boot / name)
        util, jvm = core / "utils", core / "jvm"
        stub = t / "tools/host_multivm_smoke/stubs.c"
        stub.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(ROOT / "tools/host_multivm_smoke/stubs.c", stub)
        shutil.copy2(ZIP_OVERLAY, util / "miniz_wrapper.c")
        shutil.copy2(PREP_OVERLAY, jvm / "jarbox_prepared_code_cache.h")
        instrument_zip(util / "miniz_wrapper.c")
        instrument_prepared(jvm / "jarbox_prepared_code_cache.h")
        instrument_classpath_path(jvm / "jvm_util.c")

        java_lines = [
            "import java.io.*;",
            "public class ShareMain {",
            "public static void main(String[] args) throws Exception {",
            "int id=Integer.parseInt(args[0]); long s=0;"
        ]
        for i in range(N_CLASSES):
            java_lines.append(f"s+=U{i}.run(id); s+=U{i}.run(id);")
        java_lines.extend([
            'FileOutputStream f=new FileOutputStream(new File(args[1],"state.txt"));',
            'f.write(("PASS "+id+" "+s+(char)10).getBytes());',
            "f.close();",
            "}" "}"
        ])
        for i in range(N_CLASSES):
            body = [f"class U{i} {{ static int count=0; static int run(int id) {{ int v=id+{i}+count++;"]
            for k in range(1, N_ADDS + 1):
                body.append(f"v += id + {k};")
            body.append("if (id == -999) v += 7; return v; } }")
            java_lines.append(" ".join(body))
        java_src = t / "ShareMain.java"
        java_src.write_text("\n".join(java_lines) + "\n", encoding="utf-8")
        classes = t / "classes"
        classes.mkdir()
        p = run(["javac", "-nowarn", "-source", "8", "-target", "8", "-bootclasspath",
                 boot / "minijvm_rt.jar", "-d", classes, java_src], timeout=90)
        report["builds"].append({"step": "java-fixture", "rc": p.returncode, "stdout": p.stdout, "stderr": p.stderr[-5000:]})
        save()
        if p.returncode:
            raise RuntimeError("javac fixture failed: " + p.stderr[-5000:])
        class_files = sorted(classes.glob("*.class"))
        assert len(class_files) == N_CLASSES + 1, f"unexpected class count {len(class_files)}"
        javap = run(["javap", "-c", "-classpath", classes, "U0"], timeout=30)
        offsets = [int(x) for x in re.findall(r"^\s*(\d+):", javap.stdout, re.M)]
        assert offsets and max(offsets) > 128, f"fixture method too short for Prepared cache: {javap.stdout[-2000:]}"
        app = t / "share.jar"
        with zipfile.ZipFile(app, "w", zipfile.ZIP_DEFLATED) as z:
            for f in class_files:
                z.write(f, f.name)
        report["fixture_sha256"] = sha(app)
        report["fixture_class_count"] = len(class_files)
        report["fixture_method_last_offset"] = max(offsets)
        report["boot_sha256"] = sha(boot / "minijvm_rt.jar")
        report["api_sha256"] = sha(boot / "j2me_api.jar")
        save()

        share_c = t / "share.c"
        share_c.write_text(C_SOURCE, encoding="utf-8")
        flags = ["-g", "-O2", "-fno-pie", "-Dsignal=smoke_signal", "-DJARBOX_RESOURCE_FAST=1", "-w", "-std=gnu11", "-pthread",
                 "-I" + str(jvm), "-I" + str(util), "-I" + str(util / "https"),
                 "-I" + str(util / "https/mbedtls/include")]
        jni_base, jni_shared = patch_shared_class_data(jvm)
        src = [f for f in sorted(jvm.glob("*.c")) if f.name not in ("jit.c","jni_io.c","jni_io_direct.c","jni_io_base.c","jni_io_shared.c")]
        src += [f for f in sorted(util.glob("*.c")) if f.name != "miniz_wrapper.c"]
        src += [util / "https/mbedtls/library/net_sockets.c",
                util / "https/mbedtls/library/platform.c",
                t / "tools/host_multivm_smoke/stubs.c", share_c]
        obj = t / "obj"
        obj.mkdir()
        p = run(["gcc", *flags, "-c", *src], cwd=obj, timeout=180)
        report["builds"].append({"step": "common-objects-with-integrated-prepared-header", "rc": p.returncode,
                                 "stdout": p.stdout, "stderr": p.stderr[-10000:]})
        save()
        if p.returncode:
            raise RuntimeError("common object compile failed: " + p.stderr[-10000:])
        p = run(["gcc", *flags, "-c", util / "miniz_wrapper.c", "-o", obj / "miniz_wrapper.o"],
                cwd=obj, timeout=90)
        report["builds"].append({"step": "integrated-miniz-wrapper", "rc": p.returncode,
                                 "stdout": p.stdout, "stderr": p.stderr[-10000:]})
        save()
        if p.returncode:
            raise RuntimeError("integrated miniz_wrapper compile failed: " + p.stderr[-10000:])
        variants_dir = obj / "variants"
        variants_dir.mkdir()
        for label, source in (("direct",jni_base),("shared",jni_shared)):
            objfile = variants_dir / f"jni_io_{label}.o"
            p = run(["gcc", *flags, "-c", source, "-o", objfile], cwd=obj, timeout=90)
            report["builds"].append({"step": f"jni-io-{label}", "rc": p.returncode,
                                     "stdout": p.stdout, "stderr": p.stderr[-10000:]})
            save()
            if p.returncode:
                raise RuntimeError(f"jni_io {label} compile failed: " + p.stderr[-10000:])
        executables = {}
        for label in ("direct","shared"):
            exe = t / f"cycle07-{label}"
            p = run(["gcc", *flags, "-rdynamic", "-no-pie", *sorted(obj.glob("*.o")),
                     variants_dir / f"jni_io_{label}.o", "-lm", "-o", exe], timeout=90)
            report["builds"].append({"step": f"integrated-host-minijvm-link-{label}", "rc": p.returncode,
                                     "stdout": p.stdout, "stderr": p.stderr[-10000:]})
            save()
            if p.returncode:
                raise RuntimeError(f"integrated host {label} link failed: " + p.stderr[-10000:])
            executables[label] = exe
        report["executable_sha256"] = {k:sha(v) for k,v in executables.items()}
        save()

        preflight = []
        for variant in ("direct","shared"):
          for warm in (0, 1):
            run_root = t / f"preflight-save-{variant}-{warm}"
            run_root.mkdir()
            path_root = t / f"preflight-paths-{variant}-{warm}"
            path_root.mkdir()
            shutil.copy2(app, path_root / "share.jar")
            cmd = [executables[variant], boot / "minijvm_rt.jar", boot / "j2me_api.jar", run_root, "1", str(warm), "same", path_root, "0"]
            p = run(cmd, timeout=45)
            parsed = parse_run(p, 1)
            worker = parsed["workers"][0]
            preflight.append({"variant":variant,"warmup":bool(warm),"cpu_ns":parsed["cpu_ns"],"wall_ns":parsed["wall_ns"],
                              "worker":worker,"busy":parsed["busy"],"resource_data":parsed["resource_data"]})
            assert worker["zip_probes"] > 0, "ZIP path not exercised"
            assert worker["prepared_candidates"] > 0, "Prepared Code candidates not exercised"
            assert parsed["resource_data"][0]["calls"] > 0 and parsed["resource_data"][0]["mask"] == 7, "class-data path not active"
            if warm:
                assert worker["prepared_hits"] > 0, "warm Prepared Code cache did not produce hits"
        report["preflight"] = preflight
        save()

        for n in (1, 2, 4):
            for warm in (0, 1):
                rows = []
                for block in range(REPEATS):
                    combos = [(v,"same") for v in ("direct","shared")]
                    if n > 1:
                        combos += [(v,"distinct") for v in ("direct","shared")]
                    rng.shuffle(combos)
                    for variant, mode in combos:
                        run_root = t / f"save-{n}-{warm}-{block}-{variant}-{mode}"
                        run_root.mkdir()
                        path_root = t / f"paths-{n}-{warm}-{block}-{variant}-{mode}"
                        path_root.mkdir()
                        if mode == "same":
                            shutil.copy2(app, path_root / "share.jar")
                        else:
                            for i in range(n):
                                d = path_root / f"vm{i}"
                                d.mkdir()
                                shutil.copy2(app, d / "share.jar")
                        copied = [path_root / "share.jar"] if mode == "same" else [path_root / f"vm{i}" / "share.jar" for i in range(n)]
                        assert all(sha(x) == report["fixture_sha256"] for x in copied)
                        cmd = [executables[variant], boot / "minijvm_rt.jar", boot / "j2me_api.jar",
                               run_root, str(n), str(warm), mode, path_root, str(STAGGER_MS)]
                        started = time.monotonic()
                        p = run(cmd, timeout=45)
                        elapsed = time.monotonic() - started
                        parsed = parse_run(p, n)
                        row = {"sessions":n,"warmup":bool(warm),"block":block,"variant":variant,"mode":mode,
                               "stagger_ms":STAGGER_MS,"elapsed_s":elapsed,
                               "cpu_ns":parsed["cpu_ns"],"wall_ns":parsed["wall_ns"],
                               "workers":parsed["workers"],"busy":parsed["busy"],"cache":parsed["cache"],
                               "load_overlap_ns":parsed["load_overlap_ns"],"resource_data":parsed["resource_data"],
                               "path_observations":[line for line in p.stderr.splitlines() if line.startswith("JBPATH ")],
                               "stdout":p.stdout,"stderr":p.stderr}
                        rows.append(row)
                        report["samples"].append(row)
                        save()
                summary = summarize_ab(rows,n,warm)
                report["summary"].append(summary)
                save()
                print("SUMMARY",json.dumps(summary,sort_keys=True),flush=True)
    report["status"] = "PASS_OBSERVATION"
    report["decision"] = "Cycle 07 direct-vs-shared class-data A/B with first-miss and checked-fallback status preservation. Promotion requires zero class-data fallbacks, repeatable paired gains, bounded cache behavior and ARM64/device validation; host only."
    report["finished_utc"] = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())
    save()
    print("RESULT", str(OUT), sha(OUT), "samples", len(report["samples"]), flush=True)
    print("SUMMARY_ALL", json.dumps(report["summary"], indent=2), flush=True)

if __name__ == "__main__":
    main()
