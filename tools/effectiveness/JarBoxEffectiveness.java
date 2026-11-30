import javax.microedition.midlet.MIDlet;
import javax.microedition.lcdui.*;

/** Explicit, standalone diagnostic workload. Never runs in production games. */
public final class JarBoxEffectiveness extends MIDlet implements CommandListener {
    private static final long DURATION=180000, LEAD=10000;
    private final Form form=new Form("JarBox controlled A/B");
    private final Command a=new Command("A foreground",Command.OK,1);
    private final Command b=new Command("B background",Command.SCREEN,2);
    private final Command refresh=new Command("Result",Command.SCREEN,3);
    private final StringItem report=new StringItem(null,"A: stay visible. B: hide app within 10 seconds. Each phase 180s. Return after 190s. Result shows both.");
    private volatile Trial active,first,second;
    private volatile boolean destroyed;
    protected void startApp(){if(form.size()==0){form.append(report);form.addCommand(a);form.addCommand(b);form.addCommand(refresh);form.setCommandListener(this);}Display.getDisplay(this).setCurrent(form);}
    protected void pauseApp(){}
    protected void destroyApp(boolean unconditional){destroyed=true;}
    public void commandAction(Command c,Displayable d){
        if(c==refresh){show();return;}
        if(active!=null&&!active.done()){show();return;}
        if(c==a){first=new Trial("A");second=null;active=first;}
        else if(c==b && first!=null && first.done()){second=new Trial("B");active=second;}
        else {show();return;}
        report.setText(active.name+" starts in 10s. "+(c==b?"Hide now, return after 190s.":"Stay visible for 190s.")+" Use Result to read.");
        active.start();
    }
    private void show(){
        String r="JarBox controlled workload v1\n";
        if(first!=null)r+=first.summary()+"\n";
        if(second!=null)r+=second.summary()+"\n";
        report.setText(r);
    }
    private final class Trial {
        final String name;final long start=System.currentTimeMillis()+LEAD;
        final Lane world=new Lane(40),auto=new Lane(100);
        Trial(String n){name=n;}
        void start(){new Thread(world).start();new Thread(auto).start();}
        boolean done(){return world.finished&&auto.finished;}
        String summary(){return name+" duration=180s done="+done()+"\n"+world.summary("world")+"\n"+auto.summary("auto");}
        final class Lane implements Runnable {
            final int period,expected;
            volatile int completed,missed,late,bad,clockError;
            volatile long maxLate;
            volatile boolean finished;
            Lane(int p){period=p;expected=(int)(DURATION/p);}
            public void run(){
                long last=System.currentTimeMillis();
                int next=0;
                try{
                    while(next<expected&&!destroyed){
                        long now=System.currentTimeMillis();
                        if(now<last){clockError=1;break;}last=now;
                        long due=start+(long)next*period;
                        if(now<due){Thread.sleep(Math.min(due-now,period));continue;}
                        if(now>=start+DURATION){missed+=expected-next;next=expected;break;}
                        int slot=(int)((now-start)/period);
                        if(slot>next){missed+=slot-next;next=slot;due=start+(long)next*period;}
                        int seed=next&15;
                        int value=JarBoxWorkload.compute(seed);
                        // Allocation and data check are intentionally fixed for each job.
                        byte[] scratch=new byte[256];
                        scratch[0]=(byte)value;scratch[255]=(byte)(value>>>8);
                        if(!JarBoxWorkload.correct(seed,value)||scratch[0]!=(byte)value||scratch[255]!=(byte)(value>>>8))bad++;
                        long end=System.currentTimeMillis();
                        if(end<now){clockError=1;break;}
                        long lateness=end-due;
                        if(lateness>maxLate)maxLate=lateness;
                        if(end>due+period)late++;
                        completed++;next++;
                    }
                }catch(InterruptedException e){clockError=2;}
                finally{finished=true;}
            }
            String summary(String label){return label+" expected="+expected+" completed="+completed+" missed="+missed+" late="+late+" bad="+bad+" max_completion_ms="+maxLate+" clock_error="+clockError;}
        }
    }
}