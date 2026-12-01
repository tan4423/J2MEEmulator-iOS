"""Native loader causal A/B; direct mode is not production-compatible."""
import argparse,json,os,pathlib,re,statistics,tempfile,zipfile
from startup_class_bench import command
from startup_causal_bench import parse_causal
MODES=("eager","lazy","direct","direct_lazy","direct_lazy","direct","lazy","eager")*2
SOURCE="""
import javax.microedition.midlet.MIDlet;
import java.io.InputStream;
public final class StartupLoaderFixture extends MIDlet {
    static class Parent { static int v=17; int value(){return v;} }
    static class Child extends Parent { int value(){return super.value()+3;} }
    interface Fn {int get();}
    static class Impl implements Fn {public int get(){return 23;}}
    public StartupLoaderFixture(){
        try {
            if(new Child().value()!=20||((Fn)new Impl()).get()!=23)throw new RuntimeException("link");
            if(Class.forName("StartupLoaderFixture$Child")!=Child.class)throw new RuntimeException("identity");
            for(int i=0;i<4;i++){try{Class.forName("MissingJarBoxLoaderClass");throw new RuntimeException("missing");}catch(ClassNotFoundException expected){}}
            InputStream s=getClass().getResourceAsStream("/oracle.txt");
            if(s==null||s.read()!=81||s.read()!=-1)throw new RuntimeException("resource");
            s.close();
        }catch(Exception e){throw new RuntimeException("loader oracle");}
        System.out.println("STARTUP_LOADER_ORACLE");
    }
    protected void startApp(){notifyDestroyed();}
    protected void pauseApp(){}
    protected void destroyApp(boolean b){}
}
"""
def parse_loader(data,mode):
    rows=re.findall(r"(?m)^LAB_LOADER lazy=([01]) direct=([01]) native_hits=(\d+) fallbacks=(\d+)$",data)
    if len(rows)!=1:raise ValueError("missing loader metrics")
    lazy,direct,hits,misses=map(int,rows[0])
    if lazy!=(mode in ("lazy","direct_lazy")) or direct!=(mode in ("direct","direct_lazy")):raise ValueError("loader mode mismatch")
    if direct and not hits:raise ValueError("direct route not exercised")
    return {"native_hits":hits,"fallbacks":misses,**parse_causal(data,"full")}
def run(build):
    build=pathlib.Path(build).resolve()
    env={k:v for k,v in os.environ.items() if k not in ("ONEFLOW_GITHUB_TOKEN","GH_TOKEN","GITHUB_TOKEN") and not k.startswith(("JARBOX_","TREO_"))}
    env.update(SDL_VIDEODRIVER="dummy",JARBOX_LAB_UI_FIXTURE="1")
    rows=[]
    with tempfile.TemporaryDirectory(prefix="jarbox-loader-") as td:
        root=pathlib.Path(td);src=root/"StartupLoaderFixture.java";src.write_text(SOURCE)
        classes=root/"classes";classes.mkdir()
        command(["javac","--release","8","-cp",build/"jars/j2me_api.jar","-d",classes,src],root,env,45)
        jar=root/"fixture.jar"
        with zipfile.ZipFile(jar,"w",zipfile.ZIP_DEFLATED) as z:
            z.writestr("META-INF/MANIFEST.MF","Manifest-Version: 1.0\nMIDlet-Name: StartupLoaderFixture\nMIDlet-Version: 1.0\nMIDlet-Vendor: JarBox\nMIDlet-1: StartupLoaderFixture,,StartupLoaderFixture\n\n")
            z.writestr("oracle.txt",b"Q")
            for p in sorted(classes.glob("*.class")):z.write(p,p.name)
        failures={}
        for index,mode in enumerate(MODES):
            if mode in failures:continue
            work=root/str(index);work.mkdir();save=work/"save";save.mkdir()
            print("LOADER_LANE "+mode,flush=True,file=__import__("sys").stderr)
            try:
                log=command([build/"jarbox-lab",build/"jars/minijvm_rt.jar",build/"jars/j2me_api.jar",jar,save,work/"trace.csv","240","320","plain"],work,dict(env,JARBOX_LAB_STARTUP_CAUSAL="full",JARBOX_LAB_LOADER=mode),45)
            except RuntimeError as e:
                failures[mode]=str(e)
                print("LOADER_LANE_FAILURE "+mode+" "+str(e),flush=True,file=__import__("sys").stderr)
                continue
            phases=re.findall(r"(?m)^LAB_STARTUP phase=([1-4]) ns=(\d+)$",log)
            if len(phases)!=4 or {int(p) for p,v in phases}!={1,2,3,4} or log.count("STARTUP_LOADER_ORACLE")!=1 or "LAB_EXIT rc=0 failed=0" not in log:raise ValueError("fixture oracle "+mode)
            rows.append(dict(mode=mode,phases_ns={int(p):int(v) for p,v in phases},**parse_loader(log,mode)))
    if failures:raise ValueError("loader lanes failed: "+json.dumps(failures,sort_keys=True))
    med={k:{f:statistics.median(r[f] for r in rows if r["mode"]==k) for f in ("native_hits","fallbacks","trace_requests","trace_frames","objects","arrays")} for k in dict.fromkeys(MODES)}
    for k in med:med[k]["constructor_ns"]=statistics.median(r["phases_ns"][3] for r in rows if r["mode"]==k)
    return {"state":"PASS","source_sha":(build/"source-commit.txt").read_text().strip(),"median":med,"samples":rows,"scope":"Synthetic inheritance/interface/class identity/missing class/resource oracle. Direct native app classpath may change delegation order; desktop only. Lazy reproduces existing iOS external-linking policy, not all iOS runtime behavior."}
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("build");a=p.parse_args()
    print(json.dumps(run(a.build),sort_keys=True))
