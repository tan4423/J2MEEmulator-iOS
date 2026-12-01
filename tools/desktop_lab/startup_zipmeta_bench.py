"""Same-binary metadata lookup A/B. Real Java resource URL/stream oracle."""
import argparse,json,os,pathlib,re,statistics,tempfile,zipfile
from startup_class_bench import command
MODES=("eager","lazy","cached_lazy","cached_eager","cached_eager","cached_lazy","lazy","eager")*2
SOURCE="""
import javax.microedition.midlet.MIDlet;
import java.io.InputStream;
public final class StartupZipMetaFixture extends MIDlet {
    public StartupZipMetaFixture(){
        try {
            for(int i=0;i<300;i++){
                InputStream s=getClass().getResourceAsStream("/oracle.txt");
                if(s==null||s.read()!=81||s.read()!=-1)throw new RuntimeException("resource");
                s.close();
                if(getClass().getResourceAsStream("/absent.txt")!=null)throw new RuntimeException("absence");
            }
        }catch(Exception e){throw new RuntimeException("resource oracle");}
        System.out.println("STARTUP_ZIPMETA_ORACLE 300");
    }
    protected void startApp(){notifyDestroyed();}
    protected void pauseApp(){}
    protected void destroyApp(boolean b){}
}
"""
def parse_meta(data,mode):
    rows=re.findall(r"(?m)^LAB_ZIP_META enabled=([01]) lazy=([01]) index_calls=(\d+) size_calls=(\d+)$",data)
    if len(rows)!=1:raise ValueError("missing metadata metrics")
    enabled,lazy,index,size=map(int,rows[0])
    if enabled!=mode.startswith("cached") or lazy!=(mode in ("lazy","cached_lazy")):raise ValueError("wrong metadata mode")
    return {"index_calls":index,"size_calls":size}
def run(build):
    build=pathlib.Path(build).resolve()
    env={k:v for k,v in os.environ.items() if k not in ("ONEFLOW_GITHUB_TOKEN","GH_TOKEN","GITHUB_TOKEN") and not k.startswith(("JARBOX_","TREO_"))}
    env.update(SDL_VIDEODRIVER="dummy",JARBOX_LAB_UI_FIXTURE="1")
    rows=[]
    with tempfile.TemporaryDirectory(prefix="jarbox-zipmeta-") as td:
        root=pathlib.Path(td);src=root/"StartupZipMetaFixture.java";src.write_text(SOURCE)
        classes=root/"classes";classes.mkdir()
        command(["javac","--release","8","-cp",build/"jars/j2me_api.jar","-d",classes,src],root,env,45)
        jar=root/"fixture.jar"
        with zipfile.ZipFile(jar,"w",zipfile.ZIP_DEFLATED) as z:
            z.writestr("META-INF/MANIFEST.MF","Manifest-Version: 1.0\nMIDlet-Name: StartupZipMetaFixture\nMIDlet-Version: 1.0\nMIDlet-Vendor: JarBox\nMIDlet-1: StartupZipMetaFixture,,StartupZipMetaFixture\n\n")
            z.writestr("oracle.txt",b"Q")
            z.write(classes/"StartupZipMetaFixture.class","StartupZipMetaFixture.class")
        for mode in MODES:
            work=root/str(len(rows));work.mkdir();save=work/"save";save.mkdir()
            log=command([build/"jarbox-lab",build/"jars/minijvm_rt.jar",build/"jars/j2me_api.jar",jar,save,work/"trace.csv","240","320","plain"],work,dict(env,JARBOX_LAB_ZIP_META="1" if mode.startswith("cached") else "0",JARBOX_LAB_LAZY_LINKING="1" if mode in ("lazy","cached_lazy") else "0"),45)
            phases=re.findall(r"(?m)^LAB_STARTUP phase=([1-4]) ns=(\d+)$",log)
            if len(phases)!=4 or {int(p) for p,v in phases}!={1,2,3,4} or log.count("STARTUP_ZIPMETA_ORACLE 300")!=1 or "LAB_EXIT rc=0 failed=0" not in log:raise ValueError("fixture oracle "+mode)
            row=dict(mode=mode,phases_ns={int(p):int(v) for p,v in phases},**parse_meta(log,mode))
            if row["index_calls"]<600:raise ValueError("metadata lookup not exercised")
            rows.append(row)
    for pair in (("eager","cached_eager"),("lazy","cached_lazy")):
        if len({(r["index_calls"],r["size_calls"]) for r in rows if r["mode"] in pair})!=1:raise ValueError("different metadata workload")
    med={k:{"constructor_ns":statistics.median(r["phases_ns"][3] for r in rows if r["mode"]==k)} for k in dict.fromkeys(MODES)}
    return {"state":"PASS","source_sha":(build/"source-commit.txt").read_text().strip(),"median":med,"samples":rows,"scope":"Synthetic 300 resource hits and misses, same binary; metadata lookup only. No changed class delegation, no production enablement."}
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("build");a=p.parse_args()
    print(json.dumps(run(a.build),sort_keys=True))
