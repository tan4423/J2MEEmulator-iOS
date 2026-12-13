#!/usr/bin/env python3
"""Exact tested interpreter overlay for clean V16 builds; standard library only."""
import argparse, copy, hashlib, io, json, os, pathlib, tempfile, zipfile
HERE=pathlib.Path(__file__).resolve().parent
PAYLOAD=HERE/"interpreter-v104"
def sha(b):return hashlib.sha256(b).hexdigest()
def require(ok,msg):
    if not ok:raise ValueError(msg)
def unique(z):
    require(len(z.namelist())==len(set(z.namelist())),"duplicate ZIP entries")
    require(z.testzip() is None,"ZIP CRC failed")
def load_payload():
    m=json.loads((PAYLOAD/"manifest.json").read_text())
    require(len(m)==5,"unexpected overlay entry count")
    data={}
    for name,row in m.items():
        p=PAYLOAD/"classes"/name
        b=p.read_bytes()
        require(sha(b)==row["candidate_sha"],"candidate hash mismatch: "+name)
        require(b[:4]==bytes.fromhex("cafebabe") and int.from_bytes(b[6:8],"big")==52,"classfile version: "+name)
        data[name]=b
    return m,data
def verify(boot):
    m,data=load_payload()
    with zipfile.ZipFile(io.BytesIO(boot)) as z:
        unique(z)
        for n,b in data.items():require(n in z.namelist() and z.read(n)==b,"candidate missing or changed: "+n)
def apply(boot):
    m,data=load_payload()
    original=boot.read_bytes()
    with zipfile.ZipFile(io.BytesIO(original)) as src:
        unique(src)
        for n,row in m.items():
            b=src.read(n) if n in src.namelist() else None
            require((sha(b) if b is not None else None)==row["expected_sha"],"baseline mismatch: "+n)
        with tempfile.NamedTemporaryFile(dir=boot.parent,prefix=".interpreter-",delete=False) as t: tmp=pathlib.Path(t.name)
        try:
            with zipfile.ZipFile(tmp,"w") as z:
                z.comment=src.comment
                for info in src.infolist():z.writestr(copy.copy(info),data.get(info.filename,src.read(info.filename)))
                for n,b in data.items():
                    if n not in src.namelist():
                        info=zipfile.ZipInfo(n,(2026,12,9,0,0,0));info.compress_type=zipfile.ZIP_DEFLATED;z.writestr(info,b)
            candidate=tmp.read_bytes();verify(candidate)
            with zipfile.ZipFile(tmp) as z:
                require(set(z.namelist())==set(src.namelist())|set(data),"entry set changed")
                require(all(z.read(n)==src.read(n) for n in src.namelist() if n not in data),"unrelated content changed")
            require(boot.read_bytes()==original,"concurrent change")
            os.chmod(tmp,boot.stat().st_mode & 0o777)
            os.replace(tmp,boot)
        finally:
            if tmp.exists():tmp.unlink()
    print("INTERPRETER_V104_APPLY",sha(original),sha(boot.read_bytes()),flush=True)
def verify_ipa(ipa,boot):
    expected=boot.read_bytes();verify(expected)
    with zipfile.ZipFile(ipa) as z:
        unique(z)
        paths=[n for n in z.namelist() if n.startswith("Payload/") and n.endswith("/minijvm_rt.jar")]
        require(len(paths)==1,"ambiguous packaged boot")
        require(z.read(paths[0])==expected,"packaged boot differs from verified build boot")
    print("INTERPRETER_V104_ARCHIVE",sha(expected),flush=True)
if __name__=="__main__":
    parser=argparse.ArgumentParser()
    sub=parser.add_subparsers(dest="action",required=True)
    p=sub.add_parser("apply");p.add_argument("boot",type=pathlib.Path)
    p=sub.add_parser("verify-ipa");p.add_argument("ipa",type=pathlib.Path);p.add_argument("boot",type=pathlib.Path)
    args=parser.parse_args()
    if args.action=="apply":apply(args.boot)
    else:verify_ipa(args.ipa,args.boot)
