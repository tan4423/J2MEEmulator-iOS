"""Actual CP parser regression for opt-in compact literal root sidecars.
No external archive, game, network, or installed runtime required."""
from pathlib import Path
import shutil, subprocess as S, struct, tempfile, unittest
ROOT=Path(__file__).resolve().parents[2]
V=ROOT/"J2MEEmulator/minijvm"
class LiteralSidecar(unittest.TestCase):
    def test_actual_parser_and_fallback(self):
        cc=shutil.which("cc")
        if not cc:self.skipTest("compiler unavailable")
        with tempfile.TemporaryDirectory() as td:
            t=Path(td);j=V/"jvm";u=V/"utils"
            s=(j/"class_load.c").read_text()
            a=s.index("static void *jarbox_cp_item(");b=s.index("s32 _parseAttr(",a)
            c=s.index("s32 _parse_constant_pool(");d=s.index("\n}",c)+2
            parser=s[a:b]+"\n"+s[c:d]
            h=(j/"jarbox_cp_arena.h").read_text()
            anchor="u8*block=jvm_calloc((u32)total);"
            self.assertEqual(h.count(anchor),1)
            h=h.replace(anchor,"u8*block=force_legacy?NULL:jvm_calloc((u32)total);")
            anchor="unsigned char *block=jvm_calloc((u32)bytes);"
            self.assertEqual(h.count(anchor),1)
            h=h.replace(anchor,"unsigned char *block=(force_legacy>=2&&embedded==3)||(force_legacy>=3&&embedded==1)||(force_legacy>=4&&embedded==0)?NULL:jvm_calloc((u32)bytes);")
            (t/"jarbox_cp_arena.h").write_text("extern int force_legacy;\n"+h)
            src=t/"oracle.c"
            src.write_text(Path(__file__).with_name("literal_sidecar_oracle.c").read_text().replace("PARSER_IMPL",parser))
            # No literals; repeated refs; two-slot long and empty UTF8.
            pools=[(3,b"\x01\x00\x01a\x03\x00\x00\x00\x01"),
                   (7,b"\x08\x00\x03\x01\x00\x01a\x01\x00\x00\x08\x00\x03\x05"+bytes(8))]
            corpus=t/"cp.bin"
            with corpus.open("wb") as f:
                for count,cp in pools:
                    b=bytes.fromhex("cafebabe00000034")+struct.pack(">H",count)+cp
                    f.write(struct.pack(">I",len(b))+b)
            exe=t/"oracle"
            S.run([cc,"-DJARBOX_CP_LITERAL_SIDECAR=1","-std=gnu11","-O2","-pthread","-I",str(t),"-I",str(j),"-I",str(u),str(src),str(u/"utf8_string.c"),str(u/"arraylist.c"),str(u/"bytebuf.c"),str(u/"tinycthread.c"),"-o",str(exe)],check=True,timeout=60)
            q=S.run([str(exe),str(corpus)],capture_output=True,text=True,check=True,timeout=30)
            self.assertIn("classes=2",q.stdout);self.assertIn("duplicates/fallback/refusals PASS",q.stdout)
if __name__=="__main__":unittest.main()
