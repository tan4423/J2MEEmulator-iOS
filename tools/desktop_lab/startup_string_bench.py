"""Same-binary A/B for native string construction; verify real Java strings."""
import argparse,json,os,pathlib,re,statistics,tempfile,zipfile
from startup_class_bench import command

SOURCE=r"""
import javax.microedition.midlet.MIDlet;
public final class StartupStringFixture extends MIDlet {
    public StartupStringFixture() {
        String key="microedition.platform";
        String val=System.getProperty(key);
        if(val==null) throw new RuntimeException("missing platform");
        String expected=getClass().getName();
        if(!expected.equals("StartupStringFixture"))throw new RuntimeException("class name");
        for(int i=0;i<12000;i++){
            String s=getClass().getName();
            if(!s.equals(expected)||!System.getProperty(key).equals(val))
                throw new RuntimeException("native string mismatch");
        }
        System.out.println("STARTUP_STRING_ORACLE 12000");
    }
    protected void startApp(){notifyDestroyed();}
    protected void pauseApp(){}
    protected void destroyApp(boolean b){}
}
"""
def run(build,repeats=5):
    build=pathlib.Path(build).resolve()
    env={k:v for k,v in os.environ.items() if k not in ("ONEFLOW_GITHUB_TOKEN","GH_TOKEN","GITHUB_TOKEN") and not k.startswith(("JARBOX_","TREO_"))}
    env.update(SDL_VIDEODRIVER="dummy",JARBOX_LAB_UI_FIXTURE="1")
    rows=[]
    with tempfile.TemporaryDirectory(prefix="jarbox-string-ab-") as td:
        root=pathlib.Path(td);src=root/"StartupStringFixture.java";src.write_text(SOURCE)
        classes=root/"classes";classes.mkdir()
        command(["javac","--release","8","-cp",build/"jars/j2me_api.jar","-d",classes,src],root,env,45)
        jar=root/"fixture.jar"
        with zipfile.ZipFile(jar,"w",zipfile.ZIP_DEFLATED) as z:
            z.writestr("META-INF/MANIFEST.MF","Manifest-Version: 1.0\nMIDlet-Name: StartupStringFixture\nMIDlet-Version: 1.0\nMIDlet-Vendor: JarBox\nMIDlet-1: StartupStringFixture,,StartupStringFixture\n\n")
            z.write(classes/"StartupStringFixture.class","StartupStringFixture.class")
        for i in range(repeats):
            for mode in (("legacy","fast") if i%2==0 else ("fast","legacy")):
                work=root/str(len(rows));work.mkdir();save=work/"save";save.mkdir()
                log=command([build/"jarbox-lab",build/"jars/minijvm_rt.jar",build/"jars/j2me_api.jar",jar,save,work/"trace.csv","240","320","plain"],work,dict(env,JARBOX_LAB_STRING_FAST="1" if mode=="fast" else "0"),45)
                phases=re.findall(r"(?m)^LAB_STARTUP phase=([1-4]) ns=(\d+)$",log)
                if len(phases)!=4 or {int(p) for p,v in phases}!={1,2,3,4} or log.count("STARTUP_STRING_ORACLE 12000")!=1 or "LAB_EXIT rc=0 failed=0" not in log:
                    raise ValueError("string fixture failed")
                rows.append({"mode":mode,"phases_ns":{int(p):int(v) for p,v in phases}})
    med={mode:statistics.median(r["phases_ns"][3] for r in rows if r["mode"]==mode) for mode in ("legacy","fast")}
    return {"state":"PASS","source_sha":(build/"source-commit.txt").read_text().strip(),"constructor_median_ns":med,"samples":rows,"scope":"Native getName and getProperty fixture, same binary, no startup budget profiler. Not full game or iPhone."}
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("build");p.add_argument("--repeats",type=int,default=5);a=p.parse_args()
    print(json.dumps(run(a.build,a.repeats),sort_keys=True))
