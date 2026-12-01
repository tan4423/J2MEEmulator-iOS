"""Offline startup A/B/C/B/A with a repeated long branch-heavy method."""
import argparse, json, os, pathlib, re, statistics, subprocess, tempfile, zipfile
COUNT=120
PHASE=re.compile(r"LAB_STARTUP phase=([1-4]) ns=(\d+)")
CLASS=re.compile(r"LAB_CLASS_STARTUP phase=([1-4]) (.+)")
KEYS=("parse_calls","parse_wall_ns","parse_cpu_ns","prepare_calls","prepare_wall_ns","prepare_cpu_ns","pool_cpu_ns","optimize_cpu_ns","prepared_candidates","prepared_hits","prepared_hit_bytes")

def command(args,cwd,env,timeout):
    p=subprocess.run([str(a) for a in args],cwd=cwd,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=timeout)
    out=p.stdout.decode("utf-8","replace")
    if p.returncode:raise RuntimeError("rc="+str(p.returncode)+" "+out[-700:])
    return out

def fixture(root,build,env):
    lines=["import javax.microedition.midlet.MIDlet;",
           "public final class StartupClassFixture extends MIDlet {",
           "public static class Base { int base=17; public int value(){return base;} public int table(int x){return -1;} }",
           "public StartupClassFixture() throws Exception {",
           "for(int i=0;i<"+str(COUNT)+";i++){",
           'Class c=Class.forName("StartupClassFixture$C"+i);',
           "Base a=(Base)c.newInstance(); Base b=(Base)c.newInstance();",
           'if(a.value()!=17+i+1 || b.value()!=17+i+2 || a.table(i%64)!=(i%64)+1) throw new RuntimeException("class state");',
           "}",'System.out.println("STARTUP_CLASS_ORACLE '+str(COUNT)+'");','}',
           'protected void startApp(){ notifyDestroyed(); }',
           "protected void pauseApp(){} protected void destroyApp(boolean b){}"]
    for i in range(COUNT):
        lines.append("public static final class C"+str(i)+" extends Base {")
        lines.append("static int seq; int local;")
        lines.append('public C'+str(i)+'(){local=++seq; if(label().length()!=4 || label().charAt(1)!=0 || label().charAt(2)!=233)throw new RuntimeException("utf8");}')
        lines.append(r'public String label(){return "a\000\u00e9z";}')
        lines.append("public int value(){return base+"+str(i)+"+local;}")
        lines.append("public int table(int x){switch(x){")
        for j in range(64): lines.append("case "+str(j)+":return "+str(j+1)+";")
        lines.append("default:return -1;}}")
        for j in range(12):
            lines.append('public String text'+str(j)+'(){return "metadata_class_'+str(i)+'_method_'+str(j)+'_abcdefghijklmnopqrstuvwxyz_0123456789";}')
        lines.append("}")
    lines.append("}")
    src=root/"StartupClassFixture.java";src.write_text("\n".join(lines),encoding="utf-8")
    classes=root/"classes";classes.mkdir()
    command(["javac","--release","8","-encoding","UTF-8","-cp",build/"jars/j2me_api.jar","-d",classes,src],root,env,45)
    jar=root/"fixture.jar"
    with zipfile.ZipFile(jar,"w",zipfile.ZIP_DEFLATED) as z:
        z.writestr("META-INF/MANIFEST.MF","Manifest-Version: 1.0\nMIDlet-Name: StartupClassFixture\nMIDlet-Version: 1.0\nMIDlet-Vendor: JarBox\nMIDlet-1: StartupClassFixture,,StartupClassFixture\n\n")
        for f in sorted(classes.rglob("*.class")):z.write(f,f.relative_to(classes).as_posix())
    return jar

def parse(log,mode,require_exit=True):
    phases={}; details={}
    for line in log.splitlines():
        p=PHASE.fullmatch(line)
        if p:
            k,v=map(int,p.groups())
            if k in phases:raise ValueError("duplicate phase")
            phases[k]=v
        q=CLASS.fullmatch(line)
        if q:
            k=int(q[1]);row={a:int(b) for a,b in (x.split("=") for x in q[2].split())}
            if k in details or set(row)!=set(KEYS) or min(row.values())<0:raise ValueError("class profile")
            details[k]=row
    if set(phases)!={1,2,3,4} or set(details)!=set(phases):raise ValueError("incomplete startup profile")
    if log.count("STARTUP_CLASS_ORACLE "+str(COUNT))!=1 or (require_exit and not re.search(r"LAB_EXIT rc=0 failed=0",log)):raise ValueError("fixture oracle failed, oracle_count="+str(log.count("STARTUP_CLASS_ORACLE "+str(COUNT))))
    if details[3]["parse_calls"]<COUNT or details[3]["pool_cpu_ns"]<=0:raise ValueError("profile empty")
    if mode=="prepared" and details[3]["prepared_hits"]<COUNT-1:raise ValueError("prepared cache did not hit repeated method bodies")
    if mode!="prepared" and details[3]["prepared_hits"]!=0:raise ValueError("prepared cache unexpectedly enabled")
    return {"phase_ns":phases,"class_at_constructor":details[3],"class_at_start_app":details[4]}

def run(build,repeats=3):
    build=pathlib.Path(build).resolve()
    env={k:v for k,v in os.environ.items() if k not in ("ONEFLOW_GITHUB_TOKEN","GH_TOKEN","GITHUB_TOKEN") and not k.startswith(("JARBOX_","TREO_"))}
    env.update(SDL_VIDEODRIVER="dummy",JARBOX_LAB_UI_FIXTURE="1")
    with tempfile.TemporaryDirectory(prefix="jarbox-class-bench-") as td:
        root=pathlib.Path(td);jar=fixture(root,build,env);rows=[]
        for i in range(repeats):
            for mode in ("legacy","batch","prepared","prepared","batch","legacy"):
                work=root/("run-"+str(len(rows)));work.mkdir();save=work/"save";save.mkdir()
                child=dict(env,
                    JARBOX_LAB_CP_UTF8_LEGACY="1" if mode=="legacy" else "0",
                    JARBOX_LAB_PREPARED_CACHE_DISABLED="0" if mode=="prepared" else "1")
                log=command([build/"jarbox-lab",build/"jars/minijvm_rt.jar",build/"jars/j2me_api.jar",jar,save,work/"trace.csv","240","320","plain"],work,child,45)
                rows.append(dict(mode=mode,**parse(log,mode)))
        med={}
        for mode in ("legacy","batch","prepared"):
            group=[r for r in rows if r["mode"]==mode]
            med[mode]={"constructor_ms":statistics.median(r["phase_ns"][3] for r in group)/1e6,
                       "phase_sum_ms":statistics.median(sum(r["phase_ns"].values()) for r in group)/1e6}
            med[mode].update({k:statistics.median(r["class_at_constructor"][k] for r in group)/(1e6 if k.endswith("_ns") else 1) for k in KEYS})
        return {"state":"PASS","source_sha":(build/"source-commit.txt").read_text().strip(),"fixture_classes":COUNT,"median":med,"samples":rows,"scope":"Offline synthetic class load/initialization, one desktop process per lane, 120 identical branch-heavy methods; verifies table-switch execution and cache hit count. Not actual game or iPhone."}

def run_reuse(build,repeats=3):
    build=pathlib.Path(build).resolve()
    env={k:v for k,v in os.environ.items() if k not in ("ONEFLOW_GITHUB_TOKEN","GH_TOKEN","GITHUB_TOKEN") and not k.startswith(("JARBOX_","TREO_"))}
    env.update(SDL_VIDEODRIVER="dummy",JARBOX_LAB_UI_FIXTURE="1",JARBOX_LAB_STARTUP_REUSE="1")
    result_re=re.compile(r"LAB_REUSE_RESULT ns=(\d+) rc=(\d+) zip_hits=(\d+) zip_probes=(\d+) prepared_hits=(\d+) prepared_candidates=(\d+)")
    rows=[]
    with tempfile.TemporaryDirectory(prefix="jarbox-reuse-bench-") as td:
        root=pathlib.Path(td);jar=fixture(root,build,env)
        for i in range(repeats):
            work=root/("reuse-"+str(i));work.mkdir();save=work/"save";save.mkdir()
            log=command([build/"jarbox-lab",build/"jars/minijvm_rt.jar",build/"jars/j2me_api.jar",jar,save,work/"trace.csv","240","320","plain"],work,env,90)
            parts=re.split(r"(?m)^LAB_REUSE_BEGIN (cold|hot|reset)\n",log)
            if len(parts)!=7 or parts[1::2]!=["cold","hot","reset"] or not re.search(r"LAB_EXIT rc=0 failed=0",log):
                raise ValueError("reuse lifecycle oracle failed "+log[-500:])
            group=[]
            for lane,segment in zip(parts[1::2],parts[2::2]):
                try:
                    parsed=parse(segment,"prepared",require_exit=False)
                except ValueError as exc:
                    raise ValueError(lane+": "+str(exc)+"; fixed synthetic fixture tail="+segment[-1100:]) from exc
                matches=result_re.findall(segment)
                if len(matches)!=1:raise ValueError("missing reuse metrics")
                wall,rc,zh,zp,ph,pc=map(int,matches[0])
                if rc or not wall or zh>zp or ph>pc:raise ValueError("invalid reuse metrics")
                group.append(dict(lane=lane,wall_ns=wall,zip_hits=zh,zip_probes=zp,prepared_hits=ph,prepared_candidates=pc,**parsed))
            cold,hot,reset=group
            if len({x["class_at_constructor"]["parse_calls"] for x in group})!=1:raise ValueError("class workload changed")
            if hot["zip_hits"]<=max(cold["zip_hits"],reset["zip_hits"]) or hot["prepared_hits"]<=max(cold["prepared_hits"],reset["prepared_hits"]):
                raise ValueError("cross-VM cache reuse or reset not proven")
            rows.extend(group)
    median={}
    for lane in ("cold","hot","reset"):
        group=[r for r in rows if r["lane"]==lane]
        median[lane]={k:statistics.median(r[k] for r in group) for k in ("wall_ns","zip_hits","zip_probes","prepared_hits","prepared_candidates")}
        median[lane]["constructor_ns"]=statistics.median(r["phase_ns"][3] for r in group)
    return {"state":"PASS","source_sha":(build/"source-commit.txt").read_text().strip(),"median":median,"samples":rows,"scope":"Three fresh sequential MiniJVMs in one desktop process, cache cold/hot/explicit global trim; timing create to MIDletRunner return, includes lifecycle of short synthetic fixture, excludes destruction and real game first frame. Private static-state oracle per VM."}

if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("build");p.add_argument("--repeats",type=int,default=3);p.add_argument("--reuse",action="store_true")
    args=p.parse_args()
    if not 1<=args.repeats<=5:raise ValueError("repeat budget")
    print(json.dumps((run_reuse if args.reuse else run)(args.build,args.repeats),sort_keys=True))
