"""Bounded exclusive startup-thread attribution, synthetic fixture A/B/A."""
import argparse,json,os,pathlib,re,statistics,tempfile
from startup_class_bench import fixture,command,parse
NAMES=set("other class_io class_parse class_prepare zip alloc image suspend sleep wait gc_request".split())
def parse_budget(log):
    roots={};groups={}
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
    if set(roots)!={3,4} or set(groups)!=set(roots):raise ValueError("missing budget")
    for p,r in roots.items():
        g=groups[p]
        if set(g)!=NAMES or any(sum(x[k] for x in g.values())!=r[k] for k in ("wall_ns","cpu_ns")):raise ValueError("nonexclusive accounting")
    return {str(p):dict(roots[p],buckets=groups[p]) for p in roots}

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
    return {"state":"PASS","source_sha":(build/"source-commit.txt").read_text().strip(),"constructor_median_ns":median,"samples":rows,"scope":"Exclusive attribution on MIDlet phase callback thread only; other includes uninstrumented work and descheduling. Clock overhead measured by off/on/off; not a game or iPhone result."}
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("build");a=p.parse_args()
    print(json.dumps(run(a.build),sort_keys=True))
