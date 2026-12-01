"""Causal ablation: shallow exception stack traces are diagnostic only."""
import argparse,json,os,pathlib,re,statistics,tempfile,zipfile
from startup_class_bench import command
MODES=("full","shallow","shallow","full","full","shallow","shallow","full","full","shallow")
SOURCE="""
import javax.microedition.midlet.MIDlet;
public final class StartupCausalFixture extends MIDlet {
    static int leaf(int i){throw new IllegalArgumentException("fixture");}
    static int middle(int i){return leaf(i);}
    static int root(int i){return middle(i);}
    public StartupCausalFixture(){
        int count=0;
        for(int i=0;i<1000;i++){try{root(i);}catch(IllegalArgumentException e){count++;}}
        if(count!=1000)throw new RuntimeException("catch");
        System.out.println("STARTUP_CAUSAL_ORACLE 1000");
    }
    protected void startApp(){notifyDestroyed();}
    protected void pauseApp(){}
    protected void destroyApp(boolean b){}
}
"""
def parse_causal(data,mode):
    matches=re.findall(r"(?m)^LAB_CAUSAL mode=(full|shallow) objects=(\d+) arrays=(\d+) requests=(\d+) frames=(\d+)$",data)
    if len(matches)!=1 or matches[0][0]!=mode:raise ValueError("missing causal marker")
    obj,arr,req,frames=map(int,matches[0][1:])
    if mode=="shallow" and frames>req:raise ValueError("unexpected shallow frame count")
    types={"alloc":[],"trace":[]};totals={}
    for line in data.splitlines():
        q=re.fullmatch(r"LAB_CAUSAL_SITE kind=(alloc|trace) samples=(\d+) key_hex=([0-9a-f]{2,384})",line)
        if q:
            k,n,key=q.groups();n=int(n)
            if not n or len(key)%2 or len(types[k])>=12:raise ValueError("invalid site")
            key=bytes.fromhex(key).decode("utf-8","backslashreplace")
            if any(x["site"]==key for x in types[k]):raise ValueError("duplicate site")
            types[k].append({"site":key,"samples":n})
        q=re.fullmatch(r"LAB_CAUSAL_SITES kind=(alloc|trace) total=(\d+) omitted=(\d+) unrecorded=(\d+)",line)
        if q:
            k,n,o,u=q.groups();n,o,u=map(int,(n,o,u))
            if k in totals or not 0<=u<=o<=n:raise ValueError("invalid totals")
            totals[k]={"total":n,"omitted":o,"unrecorded":u}
    if set(totals)!=set(types):raise ValueError("missing totals")
    expected={"alloc":(obj+127)//128+(arr+127)//128,"trace":(req+7)//8}
    for k,t in totals.items():
        if t["total"]!=expected[k] or sum(x["samples"] for x in types[k])+t["omitted"]!=t["total"]:raise ValueError("site counts")
    return {"objects":obj,"arrays":arr,"trace_requests":req,"trace_frames":frames,"sites":{k:dict(totals[k],top=types[k]) for k in types}}
def run(build):
    build=pathlib.Path(build).resolve()
    env={k:v for k,v in os.environ.items() if k not in ("ONEFLOW_GITHUB_TOKEN","GH_TOKEN","GITHUB_TOKEN") and not k.startswith(("JARBOX_","TREO_"))}
    env.update(SDL_VIDEODRIVER="dummy",JARBOX_LAB_UI_FIXTURE="1")
    rows=[]
    with tempfile.TemporaryDirectory(prefix="jarbox-causal-") as td:
        root=pathlib.Path(td);src=root/"StartupCausalFixture.java";src.write_text(SOURCE)
        classes=root/"classes";classes.mkdir()
        command(["javac","--release","8","-cp",build/"jars/j2me_api.jar","-d",classes,src],root,env,45)
        jar=root/"fixture.jar"
        with zipfile.ZipFile(jar,"w",zipfile.ZIP_DEFLATED) as z:
            z.writestr("META-INF/MANIFEST.MF","Manifest-Version: 1.0\nMIDlet-Name: StartupCausalFixture\nMIDlet-Version: 1.0\nMIDlet-Vendor: JarBox\nMIDlet-1: StartupCausalFixture,,StartupCausalFixture\n\n")
            z.write(classes/"StartupCausalFixture.class","StartupCausalFixture.class")
        for mode in MODES:
            work=root/str(len(rows));work.mkdir();save=work/"save";save.mkdir()
            log=command([build/"jarbox-lab",build/"jars/minijvm_rt.jar",build/"jars/j2me_api.jar",jar,save,work/"trace.csv","240","320","plain"],work,dict(env,JARBOX_LAB_STARTUP_CAUSAL=mode),45)
            phases=re.findall(r"(?m)^LAB_STARTUP phase=([1-4]) ns=(\d+)$",log)
            if len(phases)!=4 or {int(p) for p,v in phases}!={1,2,3,4} or log.count("STARTUP_CAUSAL_ORACLE 1000")!=1 or "LAB_EXIT rc=0 failed=0" not in log:raise ValueError("fixture oracle")
            row=dict(mode=mode,phases_ns={int(p):int(v) for p,v in phases},**parse_causal(log,mode))
            if row["trace_requests"]<1000 or (mode=="full" and row["trace_frames"]<=row["trace_requests"]):raise ValueError("fixture not exercising stack trace")
            rows.append(row)
    med={k:{f:statistics.median(r[f] for r in rows if r["mode"]==k) for f in ("trace_requests","trace_frames","objects","arrays")} for k in ("full","shallow")}
    for k in med:med[k]["constructor_ns"]=statistics.median(r["phases_ns"][3] for r in rows if r["mode"]==k)
    return {"state":"PASS","source_sha":(build/"source-commit.txt").read_text().strip(),"median":med,"samples":rows,"scope":"Diagnostic-only shallow trace ablation; changes stack trace semantics, never ship. Catch count oracle on synthetic fixture."}
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("build");a=p.parse_args()
    print(json.dumps(run(a.build),sort_keys=True))
