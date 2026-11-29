"""Host JDK stress of the production EventQueue and pooled events.
No game JAR, native heap or iPhone execution is implied.
"""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "j2me_api/src"
HARNESS = r"""
import javax.microedition.lcdui.event.*;
import java.util.concurrent.*;
import java.util.concurrent.atomic.*;
public class QueueStress {
    static final AtomicInteger entered=new AtomicInteger(), left=new AtomicInteger(), recycled=new AtomicInteger();
    static class Probe extends Event {
        final Runnable task;
        Probe(Runnable r){task=r;}
        public void process(){task.run();}
        public void enterQueue(){entered.incrementAndGet();}
        public void leaveQueue(){left.incrementAndGet();}
        public void recycle(){recycled.incrementAndGet();}
        public boolean placeableAfter(Event e){return true;}
    }
    static void check(boolean ok,String msg){if(!ok)throw new AssertionError(msg);}
    static void await(CountDownLatch l) throws Exception {check(l.await(5,TimeUnit.SECONDS),"timeout");}
    static void join(Thread t)throws Exception{t.join(5000);check(!t.isAlive(),"stuck stop");}
    public static void main(String[] args)throws Exception{
        EventQueue q=new EventQueue();
        AtomicInteger count=new AtomicInteger();
        for(int i=0;i<300;i++){
            q.startProcessing(); q.stopProcessing();
            q.postEvent(new Probe(()->{throw new AssertionError("late event");}));
            q.startProcessing();
            CountDownLatch done=new CountDownLatch(1);
            q.postEvent(new Probe(()->{count.incrementAndGet();done.countDown();}));
            await(done); q.stopProcessing();
        }
        check(count.get()==300,"lost event");
        q.startProcessing();
        CountDownLatch busy=new CountDownLatch(1), release=new CountDownLatch(1);
        q.postEvent(new Probe(()->{busy.countDown();try{release.await();}catch(InterruptedException e){throw new AssertionError(e);}}));
        await(busy);
        for(int i=0;i<100;i++)q.postEvent(new Probe(()->{}));
        Thread stopper=new Thread(q::stopProcessing); stopper.start();
        release.countDown();join(stopper);
        check(q.isEmpty(),"queue retained events");
        q.startProcessing();
        CountDownLatch self=new CountDownLatch(1);
        q.postEvent(new Probe(()->{q.stopProcessing();self.countDown();}));
        await(self);q.stopProcessing();
        check(entered.get()==left.get(),"unbalanced event lifecycle");
        check(recycled.get()==entered.get()+300,"recycle count");
        EventQueue.setImmediate(true);
        q.startProcessing();
        q.postEvent(new Probe(q::stopProcessing));
        q.stopProcessing();
        EventQueue.setImmediate(false);
        q.startProcessing();
        CountDownLatch resumed=new CountDownLatch(1);
        q.postEvent(new Probe(resumed::countDown));await(resumed);
        q.stopProcessing();
        check(entered.get()==left.get(),"immediate event lifecycle");
        // A scheduler-only notification must return the existing idle
        // worker from wait without posting any game event.
        q.startProcessing();
        java.lang.reflect.Field workerField=EventQueue.class.getDeclaredField("thread");
        workerField.setAccessible(true);
        Thread worker=(Thread)workerField.get(q);
        java.lang.management.ThreadMXBean mx=java.lang.management.ManagementFactory.getThreadMXBean();
        long deadline=System.nanoTime()+TimeUnit.SECONDS.toNanos(5);
        while(worker.getState()!=Thread.State.WAITING && System.nanoTime()<deadline) Thread.sleep(1);
        check(worker.getState()==Thread.State.WAITING,"worker not idle");
        long waits=mx.getThreadInfo(worker.getId()).getWaitedCount();
        int previousCount=count.get();
        q.schedulingPolicyChanged();
        deadline=System.nanoTime()+TimeUnit.SECONDS.toNanos(5);
        while((worker.getState()!=Thread.State.WAITING || mx.getThreadInfo(worker.getId()).getWaitedCount()<=waits)
                && System.nanoTime()<deadline) Thread.sleep(1);
        check(worker.getState()==Thread.State.WAITING && mx.getThreadInfo(worker.getId()).getWaitedCount()>waits,
                "policy notification did not wake and repark");
        check(q.isEmpty() && count.get()==previousCount,"scheduler generated game event");
        q.stopProcessing();
        EventQueue a=new EventQueue(),b=new EventQueue();
        a.startProcessing(); b.startProcessing();
        a.stopProcessing();
        CountDownLatch peer=new CountDownLatch(1);
        b.postEvent(RunnableEvent.getInstance(peer::countDown));await(peer);
        b.stopProcessing();
        System.out.println("300 rapid stop/reopen cycles and peer queue isolation OK");
    }
}
"""
class EventQueueLifecycleTest(unittest.TestCase):
    def test_production_queue_stress(self):
        if not shutil.which("javac") or not shutil.which("java"):
            self.skipTest("JDK missing")
        with tempfile.TemporaryDirectory() as td:
            root=Path(td)
            harness=root/"QueueStress.java"
            harness.write_text(HARNESS)
            files=[SRC/"javax/microedition/lcdui/event"/name for name in
                   ("Event.java","EventQueue.java","RunnableEvent.java")]
            files += [SRC/"javax/microedition/util"/name for name in
                      ("ArrayStack.java","LinkedEntry.java","LinkedList.java")]
            subprocess.run(["javac","--release","8","-d",td,*map(str,files),str(harness)],
                           check=True,capture_output=True,text=True,timeout=30)
            run=subprocess.run(["java","-cp",td,"QueueStress"],capture_output=True,text=True,timeout=30)
            self.assertEqual(run.returncode,0,run.stdout+run.stderr)
            self.assertIn("300 rapid stop/reopen cycles",run.stdout)

if __name__=="__main__": unittest.main()
