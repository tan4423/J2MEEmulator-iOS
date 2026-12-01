"""Desktop-only persistent raw archive prototype, separate process per lane."""
import argparse, json, os, pathlib, re, statistics, tempfile
from startup_class_bench import fixture,command,parse

def run(build,repeats=3):
    build=pathlib.Path(build).resolve()
    env={k:v for k,v in os.environ.items() if k not in ("ONEFLOW_GITHUB_TOKEN","GH_TOKEN","GITHUB_TOKEN") and not k.startswith(("JARBOX_","TREO_"))}
    env.update(SDL_VIDEODRIVER="dummy",JARBOX_LAB_UI_FIXTURE="1")
    rows=[]
    with tempfile.TemporaryDirectory(prefix="jarbox-pack-bench-") as td:
        root=pathlib.Path(td);jar=fixture(root,build,env)
        for i in range(repeats):
            pack=root/("pack-"+str(i));bad=root/("bad-"+str(i));truncated=root/("truncated-"+str(i))
            missing=root/("missing-"+str(i));wrong=root/("wrong-"+str(i))
            group=[]
            for lane,path,mode in (("publish",pack,"write"),("restore",pack,"read"),("missing",missing,"read"),("corrupt",bad,"read"),("truncated",truncated,"read"),("identity",wrong,"read"),("restore_again",pack,"read")):
                work=root/("run-"+str(len(rows)+len(group)));work.mkdir();save=work/"save";save.mkdir()
                child=dict(env,JARBOX_LAB_STARTUP_PACK=str(path),JARBOX_LAB_STARTUP_PACK_MODE=mode)
                log=command([build/"jarbox-lab",build/"jars/minijvm_rt.jar",build/"jars/j2me_api.jar",jar,save,work/"trace.csv","240","320","plain"],work,child,45)
                parsed=parse(log,"prepared")
                found=re.findall(r"LAB_PACK (save|load) count=(-?\d+) ns=(\d+)",log)
                metrics=re.findall(r"LAB_REUSE_RESULT ns=(\d+) rc=(\d+) zip_hits=(\d+) zip_probes=(\d+) prepared_hits=(\d+) prepared_candidates=(\d+)",log)
                if len(found)!=1 or len(metrics)!=1:raise ValueError("missing pack evidence")
                action,count,elapsed=found[0];count,elapsed=int(count),int(elapsed)
                wall,rc,hits,probes,ph,pc=map(int,metrics[0])
                if rc or hits>probes or ph>pc or action!=("save" if mode=="write" else "load"):raise ValueError("invalid pack evidence")
                if lane=="publish":
                    if count<=0:raise ValueError("pack not published")
                    data=pack.read_bytes()
                    bad.write_bytes(data[:-1]+bytes([data[-1]^1]))
                    truncated.write_bytes(data[:-1])
                    wrong.write_bytes(data[:8]+bytes([data[8]^1])+data[9:])
                elif lane.startswith("restore"):
                    if count!=group[0]["entries"] or hits<=group[0]["zip_hits"]:raise ValueError("pack reuse not proven")
                elif count!=-1 or hits!=group[0]["zip_hits"]:
                    raise ValueError("invalid pack did not fall back to cold path")
                group.append(dict(lane=lane,entries=count,pack_ns=elapsed,wall_ns=wall,zip_hits=hits,zip_probes=probes,constructor_ns=parsed["phase_ns"][3],pack_bytes=pack.stat().st_size))
            rows.extend(group)
    med={}
    for lane in dict.fromkeys(r["lane"] for r in rows):
        group=[r for r in rows if r["lane"]==lane]
        med[lane]={k:statistics.median(r[k] for r in group) for k in group[0] if k!="lane"}
    return {"state":"PASS","source_sha":(build/"source-commit.txt").read_text().strip(),"median":med,"samples":rows,"scope":"Actual native cache export/import, fresh desktop process per lane. Raw archive entry bytes only, local stat identity + source CRC. Missing, corrupt, truncated and wrong identity fall back to original startup. Not production or iPhone."}

if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("build");p.add_argument("--repeats",type=int,default=3)
    args=p.parse_args()
    if not 1<=args.repeats<=5:raise ValueError("repeat budget")
    print(json.dumps(run(args.build,args.repeats),sort_keys=True))
