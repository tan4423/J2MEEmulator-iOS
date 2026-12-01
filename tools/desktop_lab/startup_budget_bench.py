"""Bounded exclusive startup-thread attribution, synthetic fixture A/B/A."""
import argparse,json,os,pathlib,re,statistics,tempfile
from startup_class_bench import fixture,command,parse
NAMES=set("other class_io class_parse class_prepare zip alloc image suspend sleep wait gc_request".split())
def parse_budget(log):
    roots={};groups={};samples={};gc={}
    for line in log.splitlines():
        a=re.fullmatch(r"LAB_STARTUP_BUDGET phase=([34]) valid=([01]) wall_ns=(\d+) cpu_ns=(\d+)",line)
        if a:
            p,v,w,c=map(int,a.groups())
            if p in roots or not v:raise ValueError("invalid budget root")
            roots[p]={"wall_ns":w,"cpu_ns":c}
        b=re.fullmatch(r"LAB_STARTUP_BUCKET phase=([34]) name=([a-z_]+) wall_ns=(\d+) cpu_ns=(\d+) calls=(\d+)",line)
        if b:
            p,k,w,c,n=b.groups();g=groups.setdefault(int(p),{})
            if k in g:raise ValueError("duplicate bucket")
            g[k]={"wall_ns":int(w),"cpu_ns":int(c),"calls":int(n)}
        gcm=re.fullmatch(r"LAB_STARTUP_GC_WORKER phase=([34]) cpu_ns=(\d+) cycles=(\d+)",line)
        if gcm:
            p,c,n=map(int,gcm.groups())
            if p in gc:raise ValueError("duplicate GC worker snapshot")
            gc[p]={"cpu_ns":c,"cycles":n}
        q=re.fullmatch(r"LAB_STARTUP_ALLOC_SAMPLE phase=([34]) period=(\d+) calls=(\d+) sampled_calls=(\d+) sample_wall_ns=(\d+) sample_cpu_ns=(\d+) estimated_wall_ns=(\d+) estimated_cpu_ns=(\d+)",line)
        if q:
            p,period,calls,sampled,sw,sc,ew,ec=map(int,q.groups())
            if p in samples or period!=128 or sampled>calls or (calls and not sampled):raise ValueError("invalid allocation sample")
            if ew!=(sw*calls//sampled if sampled else 0) or ec!=(sc*calls//sampled if sampled else 0):raise ValueError("invalid allocation estimate")
            samples[p]={"period":period,"calls":calls,"sampled_calls":sampled,"sample_wall_ns":sw,"sample_cpu_ns":sc,"estimated_wall_ns":ew,"estimated_cpu_ns":ec}
    if set(roots)!={3,4} or set(groups)!=set(roots) or set(samples)!=set(roots) or set(gc)!=set(roots):raise ValueError("missing budget")
    for p,r in roots.items():
        g=groups[p]
        if set(g)!=NAMES or any(sum(x[k] for x in g.values())!=r[k] for k in ("wall_ns","cpu_ns")):raise ValueError("nonexclusive accounting")
        if g["alloc"]["calls"]!=samples[p]["calls"] or g["alloc"]["wall_ns"] or g["alloc"]["cpu_ns"]:raise ValueError("allocation sample must remain nonexclusive")
    return {str(p):dict(roots[p],buckets=groups[p],allocation_sample=samples[p],gc_worker=gc[p]) for p in roots}

def run(build,repeats=3):
    build=pathlib.Path(build).resolve()
    env={k:v for k,v in os.environ.items() if k not in ("ONEFLOW_GITHUB_TOKEN","GH_TOKEN","GITHUB_TOKEN") and not k.startswith(("JARBOX_","TREO_"))}
    env.update(SDL_VIDEODRIVER="dummy",JARBOX_LAB_UI_FIXTURE="1")
    rows=[]
    with tempfile.TemporaryDirectory(prefix="jarbox-budget-") as td:
        root=pathlib.Path(td);jar=fixture(root,build,env)
        for i in range(repeats):
            for mode in ("off","on","off"):
                work=root/str(len(rows));work.mkdir();save=work/"save";save.mkdir()
                log=command([build/"jarbox-lab",build/"jars/minijvm_rt.jar",build/"jars/j2me_api.jar",jar,save,work/"trace.csv","240","320","plain"],work,dict(env,JARBOX_LAB_STARTUP_BUDGET="1" if mode=="on" else "0"),45)
                row={"mode":mode,**parse(log,"prepared")}
                if mode=="on":
                    row["budget"]=parse_budget(log)
                    b=row["budget"]["3"]["buckets"]
                    if not all(b[k]["calls"] for k in ("alloc","class_parse","class_io")):raise ValueError("empty expected constructor work")
                elif "LAB_STARTUP_BUCKET " in log:raise ValueError("unexpected enabled profiler")
                rows.append(row)
    median={mode:statistics.median(r["phase_ns"][3] for r in rows if r["mode"]==mode) for mode in ("off","on")}
    overhead_pct=100*(median["on"]-median["off"])/median["off"] if median["off"] else 1e9
    if overhead_pct>15:raise ValueError("profiler overhead exceeds 15%: "+str(round(overhead_pct,2))+"%")
    return {"state":"PASS","source_sha":(build/"source-commit.txt").read_text().strip(),"constructor_median_ns":median,"profiler_overhead_pct":round(overhead_pct,2),"samples":rows,"scope":"Exclusive attribution on MIDlet phase callback thread only; allocation timing is sampled 1/128 and separately estimated, non-exclusive. Other includes uninstrumented work and descheduling. Overhead guard <=15%; not a game or iPhone result."}
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("build");a=p.parse_args()
    print(json.dumps(run(a.build),sort_keys=True))
