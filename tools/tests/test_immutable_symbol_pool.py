"""Native C39 symbol dictionary oracle; synthetic class pools only."""
from pathlib import Path
import shutil, subprocess as S, struct, tempfile, unittest
ROOT=Path(__file__).resolve().parents[2]
V=ROOT/"J2MEEmulator/minijvm"
class ImmutableSymbols(unittest.TestCase):
    def test_dictionary_and_copy_on_write(self):
        cc=shutil.which("cc")
        if not cc:self.skipTest("compiler unavailable")
        with tempfile.TemporaryDirectory() as td:
            t=Path(td);j=V/"jvm";u=V/"utils"
            s=(j/"class_load.c").read_text()
            a=s.index("static void *jarbox_cp_item(");b=s.index("s32 _parseAttr(",a)
            c=s.index("s32 _parse_constant_pool(");d=s.index("\n}",c)+2
            parser=s[a:b]+"\n"+s[c:d]
            a="_this->constant_item_ptr=jb38_arena_create"
            self.assertEqual(parser.count(a),1)
            parser=parser.replace(a,"if(!force_legacy) "+a)
            src=t/"oracle.c"
            src.write_text(Path(__file__).with_name("immutable_symbol_oracle.c").read_text().replace("PARSER_IMPL",parser))
            s=(u/"utf8_string.c").read_text()
            for a,b in [("utf8_char *copy=jvm_malloc((u32)n);","utf8_char *copy=deny_detach?NULL:jvm_malloc((u32)n);"),("utf8_char *data=jvm_malloc((u32)newsize);","utf8_char *data=deny_grow?NULL:jvm_malloc((u32)newsize);")]:
                self.assertEqual(s.count(a),1);s=s.replace(a,b)
            (t/"utf8_string.c").write_text("extern int deny_detach,deny_grow;\n"+s)
            # Shared Code, unknown bytes, repeated symbol, literal target, wide slot.
            def text(s):return b"\x01"+struct.pack(">H",len(s))+s
            pools=[(5,text(b"Code")+text(b"~unique~!")+text(b"Code")+b"\x08\x00\x03"),
                   (5,text(b"java/lang/Object")+b"\x05"+bytes(8)+text(b"x\0y"))]
            corpus=t/"cp.bin"
            with corpus.open("wb") as f:
                for count,cp in pools:
                    b=bytes.fromhex("cafebabe00000034")+struct.pack(">H",count)+cp
                    f.write(struct.pack(">I",len(b))+b)
            exe=t/"oracle"
            S.run([cc,"-DJARBOX_CP_LITERAL_SIDECAR=1","-DJARBOX_IMMUTABLE_SYMBOL_POOL=1","-std=gnu11","-O2","-pthread","-I",str(j),"-I",str(u),str(src),str(t/"utf8_string.c"),str(u/"arraylist.c"),str(u/"bytebuf.c"),str(u/"tinycthread.c"),"-o",str(exe)],check=True,timeout=90)
            q=S.run([str(exe),str(corpus)],capture_output=True,text=True,check=True,timeout=45)
            self.assertIn("classes=2",q.stdout);self.assertIn("unique=16377 random_miss_checks=10000 PASS",q.stdout)
if __name__=="__main__":unittest.main()
