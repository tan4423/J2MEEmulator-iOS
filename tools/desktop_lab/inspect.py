#!/usr/bin/env python3
"""Live/offline dashboard for the desktop lab's cumulative trace. No game data."""
import argparse
import csv
import json
import pathlib
import time

ROLES = {
    "Class_hpa.run": "Auto",
    "Class_hxb.run": "Game/update loop",
    "Class_hii.k1": "Map paint",
    "Class_hii.i3": "Map overlay",
    "Class_hii.r2": "Minimap",
    "Class_hac.a0": "HUD/UI paint",
    "Class_hda.a0": "Actor paint / skill progression",
    "Class_hda.n1": "Skill completion",
    "Class_hui.a": "Glyph paint",
    "Class_hxb.j1": "Background paint",
}
def role(method):
    return ROLES.get(method.split("(", 1)[0], "unclassified")
def report(path, window):
    with path.open() as f:
        rows = [r for r in csv.DictReader(f) if r.get("mode") in ("plain","graph")]
    if len(rows) < 2:
        return {"status": "waiting for complete samples"}
    b=rows[-1]
    a=next((r for r in reversed(rows[:-1]) if int(b["monotonic_ns"])-int(r["monotonic_ns"])>=window*1e9),rows[0])
    dt=int(b["monotonic_ns"])-int(a["monotonic_ns"])
    if dt<=0: raise ValueError("invalid monotonic interval")
    def delta(key):
        n=int(b[key])-int(a[key])
        if n<0: raise ValueError("counter reset: "+key)
        return n
    out={"seconds":round(dt/1e9,3),"mode":b["mode"],"cpu_one_core_pct":round(delta("process_cpu_ns")/dt*100,3),
         "paint_cpu_pct":round(delta("paint_cpu_ns")/dt*100,3),"gc_cpu_pct":round(delta("gc_cpu_ns")/dt*100,3),
         "paint_hz":round(delta("paints")*1e9/dt,2),"frames_hz":round(delta("frames")*1e9/dt,2),
         "draws_per_second":round(delta("draw_calls")*1e9/dt,2),"image_allocs_per_second":round(delta("image_allocs")*1e9/dt,2),
         "gc_cycles":delta("gc_cycles"),"gc_aborts":delta("gc_aborts") if "gc_aborts" in b else None,
         "gc_heap_sample_bytes":int(b["gc_heap_sample_bytes"]) if b.get("gc_heap_sample_bytes") else None,
         "input_events":delta("input_events"),"native_surface_bytes":int(b["native_surface_bytes"]),
         "benchmark_eligible":b["mode"]=="plain","note":"Paint is inclusive; graph mode perturbs execution. Role names are static hypotheses, not proof."}
    if b.get("tcp_rtt_min_us") is not None:
        lo=int(b["tcp_rtt_min_us"]);hi=int(b["tcp_rtt_max_us"])
        out["tcp_rtt_ms"]=None if lo<0 else round(lo/1000,2)
        out["tcp_rtt_max_ms"]=None if lo<0 else round(hi/1000,2)
        out["tcp_rtt_sockets"]=int(b["tcp_rtt_sockets"])
    if b.get("graph_enabled") is not None:
        out["graph_enabled"]=bool(int(b["graph_enabled"]))
        out["mixed_profile_window"]=any(r.get("graph_enabled")!=b["graph_enabled"] for r in rows if int(r["monotonic_ns"])>=int(a["monotonic_ns"]))
        out["note"]="Counter-only disables call graph, not effect trace. Paint is inclusive; graph and profile transitions perturb timing."
    if b.get("sink_requested") is not None:
        out["sink_level"]=int(b["sink_requested"])
        out["sink_invalid"]=bool(int(b["sink_invalid"]))
        out["benchmark_eligible"]=out["benchmark_eligible"] and not out["sink_invalid"]
        for k in ("sink_paints","sink_draws","deep_leaves","glyph_loops","glyph_chars","map_q3","map_m3","map_refusals","ir_spans","ir_ops"):
            if b.get(k) is not None and a.get(k) is not None:out[k+"_per_s"]=round(delta(k)*1e9/dt,2)
    edge_path=pathlib.Path(str(path)+".edges.tsv")
    if edge_path.exists() and out.get("graph_enabled",True):
        with edge_path.open() as f: edges=list(csv.DictReader(f,delimiter="\t"))
        out["graph_overflow"]=sum(int(e["calls"]) for e in edges if e["caller"]=="<overflow>")
        edges=[e for e in edges if e["caller"]!="<overflow>"]
        out["top_edges"]=[dict(e, calls=int(e["calls"]), role=role(e["callee"])) for e in sorted(edges,key=lambda e:int(e["calls"]),reverse=True)[:20]]
    return out
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("trace",type=pathlib.Path);p.add_argument("--window",type=float,default=10);p.add_argument("--watch",action="store_true")
    a=p.parse_args()
    while True:
        try: print(json.dumps(report(a.trace,a.window),ensure_ascii=False,indent=2),flush=True)
        except FileNotFoundError:
            if not a.watch:raise
            print("Waiting for lab trace...",flush=True)
        if not a.watch:break
        time.sleep(2)
if __name__=="__main__":main()
