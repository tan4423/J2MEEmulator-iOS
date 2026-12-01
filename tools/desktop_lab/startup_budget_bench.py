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
        q=re.fullmatch(r"LAB_STARTUP_ALLOC_SAMPLE phase=([34]) kind=(instance|array) period=(\d+) calls=(\d+) bytes=(\d+) sampled_calls=(\d+) malloc_sample_wall_ns=(\d+) malloc_sample_cpu_ns=(\d+) post_sample_wall_ns=(\d+) post_sample_cpu_ns=(\d+) estimated_malloc_wall_ns=(\d+) estimated_malloc_cpu_ns=(\d+) estimated_post_wall_ns=(\d+) estimated_post_cpu_ns=(\d+)",line)
        if q:
            p,kind,period,calls,bytes_,sampled,mw,mc,pw,pc,emw,emc,epw,epc=q.groups()
            p,period,calls,bytes_,sampled,mw,mc,pw,pc,emw,emc,epw,epc=map(int,(p,period,calls,bytes_,sampled,mw,mc,pw,pc,emw,emc,epw,epc))
            g=samples.setdefault(p,{})
            if kind in g or period!=128 or sampled>calls or (calls and not sampled):raise ValueError("invalid allocation sample")
            if emw!=(mw*calls//sampled if sampled else 0) or emc!=(mc*calls//sampled if sampled else 0) or epw!=(pw*calls//sampled if sampled else 0) or epc!=(pc*calls//sampled if sampled else 0):raise ValueError("invalid allocation estimate")
            g[kind]={"period":period,"calls":calls,"bytes":bytes_,"sampled_calls":sampled,"malloc_sample_wall_ns":mw,"malloc_sample_cpu_ns":mc,"post_sample_wall_ns":pw,"post_sample_cpu_ns":pc,"estimated_malloc_wall_ns":emw,"estimated_malloc_cpu_ns":emc,"estimated_post_wall_ns":epw,"estimated_post_cpu_ns":epc}
    if set(roots)!={3,4} or set(groups)!=set(roots) or set(samples)!=set(roots) or set(gc)!=set(roots):raise ValueError("missing budget")
    for p,r in roots.items():
        g=groups[p];s=samples[p]
        if set(g)!=NAMES or any(sum(x[k] for x in g.values())!=r[k] for k in ("wall_ns","cpu_ns")):raise ValueError("nonexclusive accounting")
        if set(s)!={"instance","array"} or g["alloc"]["calls"]!=s["instance"]["calls"]+s["array"]["calls"] or g["alloc"]["wall_ns"] or g["alloc"]["cpu_ns"]:raise ValueError("allocation sample must remain nonexclusive")
    return {str(p):dict(roots[p],buckets=groups[p],allocation_samples=samples[p],gc_worker=gc[p]) for p in roots}


def parse_alloc_diagnostics(log,budget):
    types={3:[],4:[]};totals={};cal=None
    for line in log.splitlines():
        q=re.fullmatch(r"LAB_STARTUP_ALLOC_TYPE phase=([34]) kind=(instance|array) samples=(\d+) bytes=(\d+) name_hex=([0-9a-f]{2,192})",line)
        if q:
            p,kind,n,bytes_,name=q.groups();p=int(p);n=int(n)
            if len(name)%2 or not n or len(types[p])>=12:raise ValueError("invalid allocation type")
            name=bytes.fromhex(name).decode("utf-8","backslashreplace")
            if any(r["kind"]==kind and r["name"]==name for r in types[p]):raise ValueError("duplicate allocation type")
            types[p].append({"kind":kind,"name":name,"samples":n,"sample_bytes":int(bytes_)})
        q=re.fullmatch(r"LAB_STARTUP_ALLOC_TYPES phase=([34]) total=(\d+) omitted=(\d+) unrecorded=(\d+)",line)
        if q:
            p,n,o,u=map(int,q.groups())
            if p in totals or not 0<=u<=o<=n:raise ValueError("invalid allocation type totals")
            totals[p]={"total":n,"omitted":o,"unrecorded":u}
        q=re.fullmatch(r"LAB_STARTUP_CLOCK_CAL valid=([01]) n=(\d+) first_wall_ns=(\d+) first_cpu_ns=(\d+) second_wall_ns=(\d+) second_cpu_ns=(\d+)",line)
        if q:
            v,n,fw,fc,sw,sc=map(int,q.groups())
            if cal is not None or not v or n!=4096:raise ValueError("invalid clock calibration")
            cal={"n":n,"first_wall_ns":fw,"first_cpu_ns":fc,"second_wall_ns":sw,"second_cpu_ns":sc}
    if set(totals)!={3,4} or cal is None:raise ValueError("missing allocation diagnostics")
    wall_pair=(cal["first_wall_ns"]+cal["second_wall_ns"])/(2*cal["n"])
    cpu_pair=(cal["first_cpu_ns"]+cal["second_cpu_ns"])/(2*cal["n"])
    corrected={}
    for p in (3,4):
        n=sum(x["sampled_calls"] for x in budget[str(p)]["allocation_samples"].values())
        if n!=totals[p]["total"] or sum(r["samples"] for r in types[p])+totals[p]["omitted"]!=n:raise ValueError("allocation type conservation")
        corrected_kinds={}
        for kind,x in budget[str(p)]["allocation_samples"].items():
            sm=x["sampled_calls"];calls=x["calls"]
            mw=max(0,x["malloc_sample_wall_ns"]-round(sm*wall_pair))
            pw=max(0,x["post_sample_wall_ns"]-round(sm*wall_pair))
            mc=max(0,x["malloc_sample_cpu_ns"]-round(sm*cpu_pair))
            pc=max(0,x["post_sample_cpu_ns"]-round(sm*cpu_pair))
            corrected_kinds[kind]={
                "raw_estimated_wall_ns":x["estimated_malloc_wall_ns"]+x["estimated_post_wall_ns"],
                "clock_overhead_estimated_wall_ns":round(2*calls*wall_pair),
                "corrected_estimated_malloc_wall_ns":mw*calls//sm if sm else 0,
                "corrected_estimated_post_wall_ns":pw*calls//sm if sm else 0,
                "corrected_estimated_cpu_ns":((mc+pc)*calls//sm) if sm else 0}
        corrected[str(p)]={"allocation_kinds":corrected_kinds,
            "corrected_total_wall_ns":sum(x["corrected_estimated_malloc_wall_ns"]+x["corrected_estimated_post_wall_ns"] for x in corrected_kinds.values()),
            "clock_overhead_estimated_wall_ns":sum(x["clock_overhead_estimated_wall_ns"] for x in corrected_kinds.values())}
    return {"clock_calibration":cal,"clock_pair_wall_ns":wall_pair,"clock_pair_cpu_ns":cpu_pair,
            "corrected_allocation_estimates":corrected,
            "types":{str(p):dict(totals[p],top=types[p]) for p in (3,4)}}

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
                    row["allocation_diagnostics"]=parse_alloc_diagnostics(log,row["budget"])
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
