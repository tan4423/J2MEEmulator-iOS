"""Compile actual RMS Java sources and test independent stores and safe logs.

This host JDK test exercises the same sources patched into j2me_api.jar.
It does not prove simultaneous miniJVM isolation or iPhone execution.
"""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
RMS = ROOT / "j2me_api/src/javax/microedition/rms"

HARNESS = r"""
import java.io.File;
import java.nio.file.Files;
import javax.microedition.rms.RecordStore;
import javax.microedition.rms.RecordStoreException;

public class RmsSmoke {
    public static void main(String[] args) throws Exception {
        System.setProperty("app.save.root", args[0]);
        String mode = args[1];
        if ("write".equals(mode)) {
            RecordStore r = RecordStore.openRecordStore("settings", true);
            byte[] secret = args[2].getBytes("UTF-8");
            r.addRecord(secret, 0, secret.length);
            r.closeRecordStore();
            return;
        }
        if ("read".equals(mode)) {
            RecordStore r = RecordStore.openRecordStore("settings", false);
            byte[] actual = r.getRecord(1);
            if (!args[2].equals(new String(actual, "UTF-8")))
                throw new AssertionError("RMS data leaked or changed");
            r.closeRecordStore();
            return;
        }
        if ("reopen".equals(mode)) {
            for (int i = 0; i < 64; i++) {
                RecordStore r = RecordStore.openRecordStore("settings", false);
                byte[] actual = r.getRecord(1);
                if (!args[2].equals(new String(actual, "UTF-8")))
                    throw new AssertionError("RMS data changed during repeated reopen");
                r.closeRecordStore();
            }
            return;
        }
        if ("cache".equals(mode)) {
            RecordStore r = RecordStore.openRecordStore("settings", false);
            byte[] actual = r.getRecord(1);
            if (!args[2].equals(new String(actual, "UTF-8")))
                throw new AssertionError("cached RMS data changed");
            r.closeRecordStore();
            java.lang.reflect.Field managerField = RecordStore.class.getDeclaredField("recordStoreManager");
            managerField.setAccessible(true);
            Object manager = managerField.get(null);
            java.lang.reflect.Field cacheField = manager.getClass().getDeclaredField("closedStoreCache");
            cacheField.setAccessible(true);
            java.util.Map cache = (java.util.Map) cacheField.get(manager);
            if (cache.size() != 1) throw new AssertionError("closed store not cached");
            RecordStore again = RecordStore.openRecordStore("settings", false);
            if (again == r) throw new AssertionError("cache reused a closed RecordStore handle");
            boolean staleHandleStayedClosed = false;
            try {
                r.getRecord(1);
            } catch (RecordStoreException expected) {
                staleHandleStayedClosed = true;
            }
            if (!staleHandleStayedClosed) throw new AssertionError("stale closed handle became usable again");
            if (!args[2].equals(new String(again.getRecord(1), "UTF-8")))
                throw new AssertionError("cached reopen data mismatch");
            if (cache.size() != 0) throw new AssertionError("cache entry not claimed");
            again.closeRecordStore();
            if (cache.size() != 1) throw new AssertionError("closed store not returned to cache");
            RecordStore.deleteRecordStore("settings");
            if (cache.size() != 0) throw new AssertionError("deleted store remained cached");
            if (new File(args[0] + "/rms/settings.rsh").exists())
                throw new AssertionError("deleted store header remained on disk");
            RecordStore fresh = RecordStore.openRecordStore("settings", true);
            if (fresh.getNumRecords() != 0) throw new AssertionError("deleted store data leaked into recreated store");
            fresh.closeRecordStore();
            return;
        }
        if ("fastpath".equals(mode)) {
            RecordStore r = RecordStore.openRecordStore("settings", true);
            byte[] value = new byte[] {1,2,3};
            int id = r.addRecord(value, 0, value.length);
            java.lang.reflect.Field records = r.getClass().getDeclaredField("records");
            records.setAccessible(true);
            Object backing = records.get(r);
            RecordStore duplicate = RecordStore.openRecordStore("settings", false);
            if (duplicate != r) throw new AssertionError("open reference count changed");
            duplicate.closeRecordStore();
            if (r.getRecord(id)[0] != 1) throw new AssertionError("premature close");
            int version = r.getVersion(), next = r.getNextRecordID();
            long modified = r.getLastModified();
            r.closeRecordStore();
            if (records.get(r) == backing) throw new AssertionError("closed handle retained map");
            for (int i = 0; i < 100; i++) {
                RecordStore current = RecordStore.openRecordStore("settings", false);
                if (current == r || records.get(current) != backing)
                    throw new AssertionError("map not transferred or stale handle reused");
                if (current.getVersion() != version || current.getNextRecordID() != next
                        || current.getLastModified() != modified)
                    throw new AssertionError("snapshot metadata changed");
                byte[] clone = current.getRecord(id);
                clone[0] = 99;
                if (current.getRecord(id)[0] != 1) throw new AssertionError("public array alias");
                current.closeRecordStore();
                if (records.get(current) == backing) throw new AssertionError("closed handle retained map");
            }
            RecordStore current = RecordStore.openRecordStore("settings", false);
            current.setRecord(id, new byte[] {4,5}, 0, 2);
            current.closeRecordStore();
            current = RecordStore.openRecordStore("settings", false);
            if (current.getRecord(id)[0] != 4 || current.getVersion() != version+1)
                throw new AssertionError("write lost on cached reopen");
            current.closeRecordStore();
            try { r.getRecord(id); throw new AssertionError("stale handle reopened"); }
            catch (javax.microedition.rms.RecordStoreNotOpenException expected) {}
            java.lang.reflect.Method sanitize = Class.forName(
                    "javax.microedition.rms.impl.AndroidRecordStoreManager").getDeclaredMethod("sanitizeName", String.class);
            sanitize.setAccessible(true);
            String plain = new String("settings");
            if (sanitize.invoke(null, plain) != plain) throw new AssertionError("common name allocated");
            for (int i = 0; i <= 65535; i++) {
                String name = "a" + (char)i + "z";
                String expected = name.replaceAll("[\\\\/:*?\\\"<>|]", "");
                if (!expected.equals(sanitize.invoke(null, name)))
                    throw new AssertionError("sanitize mismatch at " + i);
            }
            return;
        }
        if ("enumeration-race".equals(mode)) {
            final RecordStore r=RecordStore.openRecordStore("enum",true);
            r.addRecord(new byte[]{1},0,1);
            final java.util.concurrent.CountDownLatch oldEntered=new java.util.concurrent.CountDownLatch(1);
            final java.util.concurrent.CountDownLatch releaseOld=new java.util.concurrent.CountDownLatch(1);
            final java.util.concurrent.atomic.AtomicBoolean slow=new java.util.concurrent.atomic.AtomicBoolean(false);
            final java.util.concurrent.atomic.AtomicReference<Throwable> failure=new java.util.concurrent.atomic.AtomicReference<Throwable>();
            final javax.microedition.rms.RecordEnumeration en=r.enumerateRecords(
                new javax.microedition.rms.RecordFilter() {
                    public boolean matches(byte[] data) {
                        if (slow.compareAndSet(true,false)) {
                            oldEntered.countDown();
                            try { releaseOld.await(); } catch (InterruptedException ex) { throw new RuntimeException(ex); }
                        }
                        data[0]=99; // filter must not mutate saved bytes
                        return true;
                    }
                },null,true);
            slow.set(true);
            Thread older=new Thread(new Runnable() {
                public void run() {
                    try { en.rebuild(); } catch (Throwable ex) { failure.set(ex); }
                }
            });
            older.start();
            if (!oldEntered.await(5,java.util.concurrent.TimeUnit.SECONDS)) throw new AssertionError("old rebuild not entered");
            r.addRecord(new byte[]{2},0,1);
            releaseOld.countDown();
            older.join(5000);
            if (older.isAlive() || failure.get()!=null || en.numRecords()!=2) throw new AssertionError("stale rebuild");
            if (r.getRecord(1)[0]!=1) throw new AssertionError("filter corrupted RMS");
            en.reset();
            try { en.previousRecordId(); throw new AssertionError("previous underflow"); }
            catch (javax.microedition.rms.InvalidRecordIDException expected) {}
            en.destroy();
            r.setRecord(1,null,0,0);
            if (r.getRecordSize(1)!=0) throw new AssertionError("zero length update");
            r.addRecord(new byte[]{3},0,1);
            if (en.numRecords()!=0 || en.isKeptUpdated()) throw new AssertionError("destroyed listener");
            r.closeRecordStore();
            return;
        }
        if ("root-pin".equals(mode)) {
            RecordStore r=RecordStore.openRecordStore("settings",false);
            System.setProperty("app.save.root",args[2]);
            r.setRecord(1,new byte[]{42},0,1);
            r.closeRecordStore();
            RecordStore next=RecordStore.openRecordStore("settings",false);
            if(next.getRecord(1)[0]!=42) throw new AssertionError("root changed");
            next.closeRecordStore();
            return;
        }
        if ("directory-retry".equals(mode)) {
            File dir=new File(args[0],"rms");
            if(!dir.createNewFile())throw new AssertionError("fixture");
            try {
                RecordStore.openRecordStore("settings",true);
                throw new AssertionError("unavailable directory accepted");
            } catch (RecordStoreException expected) {}
            if(!dir.delete())throw new AssertionError("fixture cleanup");
            RecordStore r=RecordStore.openRecordStore("settings",true);
            r.addRecord(new byte[]{1},0,1);
            r.closeRecordStore();
            return;
        }
        if ("txn-update".equals(mode)) {
            RecordStore r=RecordStore.openRecordStore("settings",false);
            r.setRecord(1,new byte[]{42},0,1);
            r.closeRecordStore();
            return;
        }
        if ("txn-delete".equals(mode)) {
            RecordStore r=RecordStore.openRecordStore("settings",false);
            r.deleteRecord(1);
            r.closeRecordStore();
            return;
        }
        if ("txn-check".equals(mode)) {
            RecordStore r=RecordStore.openRecordStore("settings",false);
            int expected=Integer.parseInt(args[2]);
            if (r.getVersion()!=2 || r.getNextRecordID()!=2 || r.getNumRecords()!=expected)
                throw new AssertionError("transaction metadata mismatch");
            if(expected==1 && r.getRecord(1)[0]!=42)
                throw new AssertionError("transaction record mismatch");
            r.closeRecordStore();
            return;
        }
        if ("io-failure".equals(mode)) {
            RecordStore r=RecordStore.openRecordStore("settings",false);
            java.io.File staged=new java.io.File(args[0],"rms/settings.1.rsr.tmp");
            if (!staged.mkdir()) throw new AssertionError("fault injection");
            try {
                r.setRecord(1,new byte[]{99},0,1);
                throw new AssertionError("expected save failure");
            } catch (RecordStoreException expected) {}
            try { r.getRecord(1); throw new AssertionError("dirty read accepted"); }
            catch (RecordStoreException expected) {}
            r.closeRecordStore();
            RecordStore reopened=RecordStore.openRecordStore("settings",false);
            if (!args[2].equals(new String(reopened.getRecord(1),"UTF-8")))
                throw new AssertionError("failed write poisoned cache");
            reopened.closeRecordStore();
            return;
        }
        if ("write-race".equals(mode)) {
            final RecordStore r = RecordStore.openRecordStore("auto", true);
            final java.util.Set<Integer> ids = java.util.Collections.synchronizedSet(new java.util.HashSet<Integer>());
            final java.util.concurrent.atomic.AtomicReference<Throwable> failure =
                    new java.util.concurrent.atomic.AtomicReference<Throwable>();
            Thread[] workers = new Thread[4];
            for (int j = 0; j < workers.length; j++) {
                final int owner = j;
                workers[j] = new Thread(new Runnable() {
                    public void run() {
                        try {
                            for (int i = 0; i < 40; i++) {
                                byte[] data = {(byte)owner, (byte)i};
                                int id = r.addRecord(data, 0, data.length);
                                if (!ids.add(id)) throw new AssertionError("duplicate record ID");
                                r.setRecord(id, data, 0, data.length);
                            }
                        } catch (Throwable e) { failure.compareAndSet(null, e); }
                    }
                });
                workers[j].start();
            }
            for (Thread worker : workers) worker.join();
            if (failure.get() != null) throw new AssertionError("write race", failure.get());
            if (ids.size()!=160 || r.getNumRecords()!=160) throw new AssertionError("lost record");
            r.closeRecordStore();
            RecordStore other = RecordStore.openRecordStore("auto.extra", true);
            other.addRecord(new byte[]{99},0,1);
            other.closeRecordStore();
            return;
        }
        if ("write-race-read".equals(mode)) {
            RecordStore r=RecordStore.openRecordStore("auto", false);
            if (r.getNumRecords()!=160) throw new AssertionError("lost or cross-store record");
            boolean[][] seen=new boolean[4][40];
            for (int i=1;i<=160;i++) {
                byte[] value=r.getRecord(i);
                if (value.length!=2 || seen[value[0]][value[1]]) throw new AssertionError("corrupt record");
                seen[value[0]][value[1]]=true;
            }
            r.closeRecordStore();
            RecordStore.deleteRecordStore("auto");
            RecordStore other=RecordStore.openRecordStore("auto.extra",false);
            if (other.getNumRecords()!=1 || other.getRecord(1)[0]!=99) throw new AssertionError("neighbor store damaged");
            other.closeRecordStore();
            return;
        }
        if ("cache-race".equals(mode)) {
            final java.util.concurrent.CountDownLatch ready = new java.util.concurrent.CountDownLatch(4);
            final java.util.concurrent.CountDownLatch start = new java.util.concurrent.CountDownLatch(1);
            final java.util.concurrent.atomic.AtomicReference<Throwable> failure =
                    new java.util.concurrent.atomic.AtomicReference<Throwable>();
            Thread[] threads = new Thread[4];
            for (int t = 0; t < threads.length; t++) {
                threads[t] = new Thread(new Runnable() {
                    public void run() {
                        ready.countDown();
                        try {
                            start.await();
                            for (int i = 0; i < 80; i++) {
                                RecordStore r = RecordStore.openRecordStore("settings", false);
                                if (!args[2].equals(new String(r.getRecord(1), "UTF-8")))
                                    throw new AssertionError("concurrent RMS reopen data mismatch");
                                r.closeRecordStore();
                            }
                        } catch (Throwable e) {
                            failure.compareAndSet(null, e);
                        }
                    }
                });
                threads[t].start();
            }
            ready.await();
            start.countDown();
            for (Thread thread : threads) thread.join();
            if (failure.get() != null) throw new AssertionError("concurrent RMS open/close failed", failure.get());
            RecordStore finalStore = RecordStore.openRecordStore("settings", false);
            if (!args[2].equals(new String(finalStore.getRecord(1), "UTF-8")))
                throw new AssertionError("final concurrent RMS data mismatch");
            finalStore.closeRecordStore();
            return;
        }
        if ("cache-bytes".equals(mode)) {
            RecordStore r = RecordStore.openRecordStore("large", true);
            byte[] data = new byte[300 * 1024];
            java.util.Arrays.fill(data, (byte) 7);
            r.addRecord(data, 0, data.length);
            r.closeRecordStore();
            java.lang.reflect.Field managerField = RecordStore.class.getDeclaredField("recordStoreManager");
            managerField.setAccessible(true);
            Object manager = managerField.get(null);
            java.lang.reflect.Field cacheField = manager.getClass().getDeclaredField("closedStoreCache");
            cacheField.setAccessible(true);
            java.util.Map cache = (java.util.Map) cacheField.get(manager);
            if (cache.size() != 0) throw new AssertionError("oversized store retained in cache");
            RecordStore again = RecordStore.openRecordStore("large", false);
            if (again.getRecord(1).length != 300 * 1024)
                throw new AssertionError("oversized store failed to reload from disk");
            again.closeRecordStore();
            if (cache.size() != 0) throw new AssertionError("oversized store re-entered cache");
            return;
        }
        if ("cache-lru".equals(mode)) {
            for (int i = 0; i < 17; i++) {
                RecordStore r = RecordStore.openRecordStore("store" + i, true);
                byte[] data = ("VALUE_" + i).getBytes("UTF-8");
                r.addRecord(data, 0, data.length);
                r.closeRecordStore();
            }
            java.lang.reflect.Field managerField = RecordStore.class.getDeclaredField("recordStoreManager");
            managerField.setAccessible(true);
            Object manager = managerField.get(null);
            java.lang.reflect.Field cacheField = manager.getClass().getDeclaredField("closedStoreCache");
            cacheField.setAccessible(true);
            java.util.Map cache = (java.util.Map) cacheField.get(manager);
            if (cache.size() != 16) throw new AssertionError("closed cache bound violated");
            RecordStore first = RecordStore.openRecordStore("store0", false);
            if (!"VALUE_0".equals(new String(first.getRecord(1), "UTF-8")))
                throw new AssertionError("evicted store did not reload from disk");
            first.closeRecordStore();
            if (cache.size() != 16) throw new AssertionError("LRU cache size changed");
            return;
        }
        if ("corrupt".equals(mode)) {
            try {
                RecordStore.openRecordStore("settings", true);
                throw new AssertionError("Corrupt RMS file silently replaced");
            } catch (RecordStoreException expected) {
                return;
            }
        }
        throw new AssertionError("unknown command");
    }
}
"""


class RmsPersistenceAuditTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="jarbox-rms-")
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)

    def compile(self):
        if not shutil.which("javac") or not shutil.which("java"):
            self.skipTest("JDK required")
        target = self.root / "classes"
        target.mkdir(exist_ok=True)
        sources = sorted(str(p) for p in RMS.rglob("*.java"))
        harness = self.root / "RmsSmoke.java"
        harness.write_text(HARNESS, encoding="utf-8")
        subprocess.run(
            ["javac", "--release", "8", "-d", str(target), *sources, str(harness)],
            check=True, text=True, capture_output=True, timeout=65)
        return target

    def run_case(self, classes, root, mode, value=""):
        result = subprocess.run(
            ["java", "-cp", str(classes), "RmsSmoke", str(root), mode, value],
            check=False, text=True, capture_output=True, timeout=15)
        if result.returncode:
            raise AssertionError(
                "RmsSmoke failed: " + result.stdout[-2000:] + result.stderr[-2000:])
        return result

    def test_two_install_roots_do_not_share_save_data_or_logs(self):
        classes = self.compile()
        a, b = self.root / "install-A", self.root / "install-B"
        a.mkdir()
        b.mkdir()
        self.run_case(classes, a, "write", "ACCOUNT_A_PRIVATE")
        self.run_case(classes, b, "write", "ACCOUNT_B_PRIVATE")
        self.run_case(classes, a, "read", "ACCOUNT_A_PRIVATE")
        self.run_case(classes, b, "read", "ACCOUNT_B_PRIVATE")
        self.run_case(classes, a, "reopen", "ACCOUNT_A_PRIVATE")
        self.run_case(classes, b, "reopen", "ACCOUNT_B_PRIVATE")
        log_a = (a / "rms-events.log").read_text()
        log_b = (b / "rms-events.log").read_text()
        self.assertIn("RMS_SAVE", log_a)
        self.assertIn("RMS_SAVE", log_b)
        self.assertIn("RMS_CREATE", log_a)
        for contents in (log_a, log_b):
            self.assertNotIn("ACCOUNT_", contents)
            self.assertNotIn("settings", contents)
            self.assertNotIn(str(self.root), contents)
            self.assertLessEqual(len(contents.encode()), 128 * 1024)
        # Both roots contain their own record bytes, never the other game's.
        file_a = (a / "rms/settings.1.rsr").read_bytes()
        file_b = (b / "rms/settings.1.rsr").read_bytes()
        self.assertIn(b"ACCOUNT_A_PRIVATE", file_a)
        self.assertNotIn(b"ACCOUNT_B_PRIVATE", file_a)
        self.assertIn(b"ACCOUNT_B_PRIVATE", file_b)
        self.assertNotIn(b"ACCOUNT_A_PRIVATE", file_b)

    def test_closed_store_cache_and_lru_eviction(self):
        classes = self.compile()
        root = self.root / "cache"
        root.mkdir()
        self.run_case(classes, root, "write", "CACHE_PRIVATE")
        self.run_case(classes, root, "cache", "CACHE_PRIVATE")
        self.run_case(classes, root, "cache-lru")

    def test_concurrent_open_close_keeps_single_consistent_store(self):
        classes = self.compile()
        root = self.root / "cache-race"
        root.mkdir()
        self.run_case(classes, root, "write", "RACE_PRIVATE")
        self.run_case(classes, root, "cache-race", "RACE_PRIVATE")

    def test_enumeration_rebuild_order_and_destroy(self):
        classes = self.compile()
        root = self.root / "enumeration-race"
        root.mkdir()
        self.run_case(classes, root, "enumeration-race")

    def test_failed_write_preserves_old_record_and_discards_dirty_cache(self):
        classes = self.compile()
        root = self.root / "io-failure"
        root.mkdir()
        self.run_case(classes, root, "write", "OLD_AUTO_CONFIG")
        original = (root / "rms/settings.1.rsr").read_bytes()
        self.run_case(classes, root, "io-failure", "OLD_AUTO_CONFIG")
        self.assertEqual((root / "rms/settings.1.rsr").read_bytes(), original)
        self.run_case(classes, root, "read", "OLD_AUTO_CONFIG")

    def test_concurrent_writes_and_exact_store_names(self):
        classes = self.compile()
        root = self.root / "write-race"
        root.mkdir()
        self.run_case(classes, root, "write-race")
        self.run_case(classes, root, "write-race-read")
        self.assertTrue((root / "rms/auto.extra.1.rsr").is_file())
        self.assertFalse((root / "rms/auto.rsh").exists())

    def test_cache_byte_limit_and_eviction(self):
        classes = self.compile()
        root = self.root / "cache-bytes"
        root.mkdir()
        self.run_case(classes, root, "cache-bytes")

    def test_fastpath_map_transfer_name_equivalence_and_persistence(self):
        classes = self.compile()
        root = self.root / "fastpath"
        root.mkdir()
        self.run_case(classes, root, "fastpath")
        self.assertEqual((root / "rms/settings.1.rsr").read_bytes()[-2:], bytes([4,5]))

    def test_close_path_has_no_console_logging(self):
        source = (RMS / "impl/RecordStoreImpl.java").read_text(encoding="utf-8")
        self.assertNotIn('System.out.println("RecordStore " + recordStoreName + " closed")', source)

    def test_interrupted_record_transaction_recovery(self):
        classes=self.compile()
        for operation in ("update","delete"):
            for committed_record in (False,True):
                with self.subTest(operation=operation,committed_record=committed_record):
                    root=self.root / (operation+str(committed_record))
                    root.mkdir()
                    self.run_case(classes,root,"write","ORIGINAL")
                    d=root/"rms"
                    header=d/"settings.rsh"
                    record=d/"settings.1.rsr"
                    old_header=header.read_bytes()
                    old_record=record.read_bytes()
                    self.run_case(classes,root,"txn-"+operation)
                    new_header=header.read_bytes()
                    new_record=record.read_bytes() if record.exists() else None
                    header.write_bytes(old_header)
                    marker=d/("settings.rsh."+("pending" if operation=="update" else "deleting")+".1")
                    marker.write_bytes(new_header)
                    if not committed_record:
                        record.write_bytes(old_record)
                        if new_record is not None:
                            (d/"settings.1.rsr.tmp").write_bytes(new_record)
                    self.run_case(classes,root,"txn-check","1" if operation=="update" else "0")
                    self.assertEqual(header.read_bytes(),new_header)
                    self.assertFalse(marker.exists())
                    self.assertFalse((d/"settings.1.rsr.tmp").exists())
                    self.assertEqual(record.read_bytes() if record.exists() else None,new_record)
                    self.run_case(classes,root,"txn-check","1" if operation=="update" else "0")

    def test_pinned_root_and_directory_retry(self):
        classes = self.compile()
        a,b = self.root / "a", self.root / "b"
        a.mkdir(); b.mkdir()
        self.run_case(classes,a,"write","FIRST")
        self.run_case(classes,b,"write","SECOND")
        self.run_case(classes,a,"root-pin",str(b))
        self.run_case(classes,b,"read","SECOND")
        self.run_case(classes,a,"read","*")
        retry=self.root / "retry"
        retry.mkdir()
        self.run_case(classes,retry,"directory-retry")

    def test_missing_or_wrong_header_preserves_records(self):
        classes = self.compile()
        root = self.root / "missing-header"
        root.mkdir()
        self.run_case(classes,root,"write","IMPORTANT")
        header = root / "rms/settings.rsh"
        record = root / "rms/settings.1.rsr"
        original = record.read_bytes()
        good = header.read_bytes()
        header.unlink()
        self.run_case(classes,root,"corrupt")
        self.assertFalse(header.exists())
        self.assertEqual(record.read_bytes(),original)
        wrong = good.replace(b"settings",b"anotherx",1)
        self.assertNotEqual(wrong,good)
        header.write_bytes(wrong)
        self.run_case(classes,root,"corrupt")
        self.assertEqual(header.read_bytes(),wrong)
        self.assertEqual(record.read_bytes(),original)

    def test_corrupted_header_and_record_are_preserved_not_reinitialized(self):
        classes = self.compile()
        for corrupt_file in ("settings.rsh", "settings.1.rsr"):
            with self.subTest(file=corrupt_file):
                dest = self.root / corrupt_file.replace(".", "_")
                dest.mkdir()
                self.run_case(classes, dest, "write", "IMPORTANT_SAVE")
                record = dest / "rms" / corrupt_file
                record.write_bytes(b"BROKEN_ORIGINAL_DO_NOT_DELETE")
                self.run_case(classes, dest, "corrupt")
                self.assertEqual(record.read_bytes(), b"BROKEN_ORIGINAL_DO_NOT_DELETE")
                self.assertIn("RMS_READ_ERROR",
                              (dest / "rms-events.log").read_text())


if __name__ == "__main__":
    unittest.main()
