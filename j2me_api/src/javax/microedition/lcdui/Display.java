package javax.microedition.lcdui;

import javax.microedition.lcdui.event.EventQueue;
import javax.microedition.lcdui.event.Event;
import javax.microedition.lcdui.event.CanvasEvent;
import javax.microedition.lcdui.event.RunnableEvent;
import javax.microedition.midlet.MIDlet;

/**
 * J2ME Display — manages the current Displayable and render loop.
 * Analogous to J2ME-Loader's Display.
 */
public class Display {
    private static volatile Display instance;

    // Visibility query without creating a Display during startup or shutdown.
    static boolean isCurrentCanvas(Canvas canvas) {
        return isPhysicallyCurrent(canvas);
    }
    static boolean isPhysicallyCurrent(Displayable screen) {
        Display display = instance;
        return display != null && screen != null && display.current == screen;
    }
    private volatile Displayable current;
    // Emulator-owned hidden screen. Desktop H or iOS owner park intent.
    private Displayable sleepSaved; // accessed only under screenChange
    private long sleepAlertDeadline;
    private boolean sleepAlertExpired;
    private volatile Canvas sleepScreen;
    private static final int SLEEP_TOGGLE_EVENT = 20;

    static boolean isSleepHidden(Canvas canvas) {
        Display display = instance;
        return display != null && display.sleepScreen != null && display.current == display.sleepScreen && canvas != display.sleepScreen;
    }

    private static final class SleepScreen extends Canvas {
        protected void paint(Graphics g) {
            g.setColor(0);
            g.fillRect(0, 0, getWidth(), getHeight());
            g.setColor(0xffffff);
            g.drawString("JarBox Sleep", getWidth()/2, getHeight()/2, Graphics.HCENTER | Graphics.TOP);
            g.drawString("H: wake", getWidth()/2, getHeight()/2 + 22, Graphics.HCENTER | Graphics.TOP);
        }
    }

    private void toggleSleep() {
        Displayable before = current;
        if (before == sleepScreen && before != null) {
            setCurrentInternal(null, before, false, true);
        } else if (before instanceof Canvas && ((Canvas)before).sleepEligible()) {
            // Allocate only on explicit request; keep ordinary MIDlet startup unchanged.
            if (sleepScreen == null) sleepScreen = new SleepScreen();
            setCurrentInternal(sleepScreen, before, true, true);
        }
    }
    // Only the Display event loop consumes this marker. Native owner
    // transitions already wake Display; no new timer or game callback.
    private int lastEventQueueEnergyIntent = -1;

    private void reconcileSleepIntent() {
        int requested = NativeBridge.angelSleepRequested();
        if (requested < 0) return; // desktop H remains independent
        if (lastEventQueueEnergyIntent != requested) {
            lastEventQueueEnergyIntent = requested;
            eventQueue.schedulingPolicyChanged();
        }
        boolean asleep = current != null && current == sleepScreen;
        if (asleep && requested != 0) {
            // A parked game can later choose a GameCanvas or an explicit buffer
            // Canvas. Do not suppress its required drawing lifecycle. Release
            // screenChange before inspecting paintLock (same order as entry).
            Displayable target;
            synchronized (screenChange) { target = sleepSaved; }
            if (target instanceof Canvas && !((Canvas)target).sleepEligible()) {
                toggleSleep();
            }
            return;
        }
        if ((requested != 0) != asleep) toggleSleep();
    }
    // Preserve the native screen while hidden, but retain the newest game
    // Displayable and its automatic Alert timeout. Never synthesize user input.
    private void deferSleepScreen(Displayable d) {
        sleepSaved = d;
        sleepAlertDeadline = 0;
        sleepAlertExpired = false;
        if (d instanceof Alert) {
            int timeout = ((Alert)d).getTimeout();
            if (timeout > 0) sleepAlertDeadline = System.nanoTime() + (long)timeout * 1000000L;
        }
        d.width = screenWidth;
        d.height = screenHeight;
    }

    // Called only with screenChange held, using the same automatic next-screen
    // behavior as native Alert timeout event 12.
    private void expireSleepAlert() {
        if (sleepAlertDeadline != 0 && System.nanoTime() - sleepAlertDeadline >= 0) {
            sleepAlertDeadline = 0;
            sleepAlertExpired = true;
            if (sleepSaved instanceof Alert) {
                Displayable next = ((Alert)sleepSaved).nextDisplayable;
                if (next != null && next != sleepScreen && next != sleepSaved) deferSleepScreen(next);
            }
        }
    }

    private int displayWaitTimeout() {
        // Only an acknowledged iOS Sleep uses the longer idle watchdog.
        // Desktop H, normal display and the transition path stay at 250ms.
        // Native owner/input transitions signal the condition immediately.
        final int watchdog = current != null && current == sleepScreen
                && NativeBridge.angelSleepRequested() > 0 ? 1000 : 250;
        synchronized (screenChange) {
            if (current != null && current == sleepScreen && sleepAlertDeadline != 0) {
                long left = sleepAlertDeadline - System.nanoTime();
                if (left <= 0) return 1;
                return (int)Math.min((long)watchdog, (left + 999999L) / 1000000L);
            }
            return watchdog;
        }
    }

    private void tickSleepAlert() {
        synchronized (screenChange) {
            if (current == sleepScreen && current != null) expireSleepAlert();
        }
    }

    private final Object screenChange = new Object();
    private volatile boolean running;
    private static final EventQueue eventQueue = new EventQueue();
    private MIDlet currentMIDlet;

    // Screen dimensions (configurable via system properties)
    private static int screenWidth = 240;
    private static int screenHeight = 320;

    static {
        String w = System.getProperty("j2me.screen.width");
        String h = System.getProperty("j2me.screen.height");
        if (w != null) try { screenWidth = Integer.parseInt(w); } catch (Exception e) {}
        if (h != null) try { screenHeight = Integer.parseInt(h); } catch (Exception e) {}
    }

    private Display() {
    }

    public static synchronized Display getDisplay(MIDlet midlet) {
        if (instance == null) {
            instance = new Display();
        }
        if (midlet != null) {
            instance.currentMIDlet = midlet;
        }
        return instance;
    }

    public void setCurrent(Displayable d) {
        setCurrentInternal(d, null, false, false);
    }

    private void setCurrentInternal(Displayable d, Displayable expected, boolean enterSleep, boolean conditional) {
        Displayable old;
        int alertTimeout = Integer.MIN_VALUE;
        synchronized (screenChange) {
            if (conditional && current != expected) return;
            if (!conditional && (d == null || d == sleepScreen)) return;
            if (!conditional && current != null && current == sleepScreen) {
                deferSleepScreen(d);
                NativeBridge.displayWake(); // new deadline/target may need earlier service
                return;
            }
            if (conditional && !enterSleep) {
                expireSleepAlert();
                d = sleepSaved;
                if (d == null) return;
                if (d instanceof Alert) {
                    if (sleepAlertExpired) alertTimeout = Alert.FOREVER;
                    else if (sleepAlertDeadline != 0) {
                        long remaining = sleepAlertDeadline - System.nanoTime();
                        alertTimeout = (int)Math.max(1L, (remaining + 999999L) / 1000000L);
                    }
                }
            }
            if (d == null) return;
            if (conditional && !enterSleep) NativeBridge.angelSleepGcSet(false);
            if (enterSleep) deferSleepScreen(expected);
            else {
                sleepSaved = null;
                sleepAlertDeadline = 0;
                sleepAlertExpired = false;
            }
            NativeBridge.lockScreen();
            try {
                old = current;
                current = d;

                d.width = screenWidth;
                d.height = screenHeight;

                if (d instanceof Canvas) {
                    // Pass canvas commands to native (for soft-key display)
                    java.util.ArrayList<Command> cmds = d.getCommands();
                    NativeBridge.formBegin("", 0); // reset command buffer
                    for (int i = 0; i < cmds.size(); i++) {
                        Command c = cmds.get(i);
                        NativeBridge.formAddCommand(c.getLabel(), c.getCommandType(), c.getPriority(), i);
                    }
                    NativeBridge.showCanvas();
                } else if (d instanceof TextBox) {
                    ((TextBox) d).showNative();
                } else if (d instanceof Form) {
                    ((Form) d).showNative();
                } else if (d instanceof List) {
                    ((List) d).showNative();
                } else if (d instanceof Alert) {
                    if (alertTimeout == Integer.MIN_VALUE) ((Alert) d).showNative();
                    else ((Alert) d).showNative(alertTimeout);
                }
            } finally {
                NativeBridge.unlockScreen();
            }
        }
        if (d instanceof Canvas && current == d) {
            Canvas canvas = (Canvas) d;
            canvas.initContext();
            canvas.repaintPending = true;
            canvas.showNotify();
        }

        if (old instanceof Canvas && old != d) {
            ((Canvas) old).hideNotify();
            ((Canvas) old).destroyContext();
        }
        NativeBridge.displayWake();
        if (conditional) {
            if (enterSleep && current == sleepScreen) NativeBridge.angelSleepGcSet(true);
            System.out.println(enterSleep ? "JARBOX_SLEEP_ENTER" : "JARBOX_SLEEP_EXIT");
        }
    }

    public void setCurrent(Alert alert, Displayable nextDisplayable) {
        alert.nextDisplayable = nextDisplayable;
        setCurrent(alert);
    }

    public Displayable getCurrent() {
        synchronized (screenChange) {
            // The emulator-owned SleepScreen is not part of the MIDlet's
            // UI. Preserve game menu/Canvas identity for Auto logic while
            // isShown and native painting still use physical visibility.
            return current != null && current == sleepScreen ? sleepSaved : current;
        }
    }

    public void callSerially(Runnable r) {
        if (r != null) {
            Display.eventQueue.postEvent(RunnableEvent.getInstance(r));
        }
    }

    /**
     * Post an event to the event queue (analogous to J2ME-Loader's Display.postEvent).
     */
    public static void postEvent(Event event) {
        Display.eventQueue.postEvent(event);
    }

    /** Internal owner-local completion, always deferred even in immediate mode. */
    public static void postMediaCompletion(Runnable r) {
        if (r != null) Display.eventQueue.postDeferredEvent(RunnableEvent.getInstance(r));
    }

    // --- Display capabilities (MIDP 2.0) ---

    public boolean isColor() { return true; }
    public int numColors() { return 16777216; } // 24-bit (2^24)
    public int numAlphaLevels() { return 256; } // 8-bit alpha
    public boolean flashBacklight(int duration) { return false; }
    public int getBestImageHeight(int imageType) { return 0; }
    public int getBestImageWidth(int imageType) { return 0; }
    public int getBorderStyle(boolean highlighted) {
        return highlighted ? Graphics.SOLID : Graphics.DOTTED;
    }
    public int getColor(int colorSpecifier) { return 0; }

    // --- Vibration ---

    public boolean vibrate(int duration) {
        if (duration < 0) throw new IllegalArgumentException();
        NativeBridge.vibrate(duration);
        return true;
    }

    // --- Screen size ---

    public static int getScreenWidth() { return screenWidth; }
    public static int getScreenHeight() { return screenHeight; }

    // --- Render loop ---

    /**
     * Run the render/event loop. Blocks until MIDlet calls notifyDestroyed().
     * Called by MIDletRunner after startApp().
     */
    public void runEventLoop() {
        running = true;
        eventQueue.startProcessing();
        System.out.println("[Display] Event loop started (" + screenWidth + "x" + screenHeight + ")");

        while (running && !MIDlet.isDestroyRequested()) {
            // Capture BEFORE checking input/repaint so events cannot be lost.
            final boolean eventWait = NativeBridge.displayWaitEnabled();
            final int wakeGeneration = eventWait ? NativeBridge.displayWaitVersion() : 0;
            // 0. Check if native side requested stop (e.g. user pressed Back)
            if (NativeBridge.isStopRequested()) {
                System.out.println("[Display] Native stop requested, exiting event loop");
                MIDlet.requestDestroy();
                break;
            }

            // A focused owner may already have queued its first user input.
            // Restore its logical screen before consuming that input; entry
            // is still reconciled after draining the old release events.
            if (current != null && current == sleepScreen && NativeBridge.angelSleepRequested() == 0)
                toggleSleep();

            // 1. Poll native input events and post to EventQueue
            int[] nativeEvent;
            while ((nativeEvent = NativeBridge.pollInputEvent()) != null) {
                int type = nativeEvent[0];
                if (type == SLEEP_TOGGLE_EVENT) {
                    // Desktop H is manual; iOS has exactly one owner intent.
                    if (NativeBridge.angelSleepRequested() < 0) toggleSleep();
                    continue;
                }
                Displayable target;
                synchronized (screenChange) {
                    if (type >= 10 && nativeEvent[1] != NativeBridge.screenRevision()) continue;
                    target = current;
                }
                if (target == sleepScreen && target != null) continue;
                if (type <= 2 && target instanceof Canvas) {
                    // Pointer event → post CanvasEvent
                    Canvas c = (Canvas) target;
                    int ceType = type == 0 ? CanvasEvent.POINTER_PRESSED :
                                 type == 1 ? CanvasEvent.POINTER_DRAGGED : CanvasEvent.POINTER_RELEASED;
                    Display.eventQueue.postEvent(CanvasEvent.getInstance(c, ceType, 0, (float)nativeEvent[1], (float)nativeEvent[2]));
                } else if (type >= 3 && type <= 5 && target instanceof Canvas) {
                    // Key event → post CanvasEvent
                    Canvas c = (Canvas) target;
                    int ceType = type == 3 ? CanvasEvent.KEY_PRESSED :
                                 type == 4 ? CanvasEvent.KEY_RELEASED : CanvasEvent.KEY_REPEATED;
                    Display.eventQueue.postEvent(CanvasEvent.getInstance(c, ceType, nativeEvent[3]));
                } else if (type == 10) {
                    int cmdId = nativeEvent[2];
                    if (target instanceof TextBox) {
                        char[] text = NativeBridge.takeText(0, nativeEvent[1]);
                        if (text != null) ((TextBox) target).setString(new String(text));
                    } else if (target instanceof Form) {
                        Form form = (Form) target;
                        for (int i = 0; i < form.size(); i++) {
                            Item item = form.get(i);
                            if (item instanceof TextField) {
                                char[] text = NativeBridge.takeText(i, nativeEvent[1]);
                                if (text != null) ((TextField) item).setString(new String(text));
                            } else if (item instanceof ChoiceGroup) {
                                char[] value = NativeBridge.takeText(i, nativeEvent[1]);
                                if (value != null) {
                                    ChoiceGroup group = (ChoiceGroup) item;
                                    try {
                                        int selected = Integer.parseInt(new String(value));
                                        if (selected >= 0 && selected < group.size()) {
                                            group.setSelectedIndex(selected, true);
                                        }
                                    } catch (NumberFormatException ignored) {}
                                }
                            }
                        }
                    }
                    if (target != null) target.fireCommandAction(cmdId);
                } else if (type == 11 && target instanceof List) {
                    ((List) target).handleListSelect(nativeEvent[2]);
                } else if (type == 12 && target instanceof Alert) {
                    Alert alert = (Alert) target;
                    if (alert.nextDisplayable != null) setCurrent(alert.nextDisplayable);
                }
            }

            // 2. Handle resumeRequest — call startApp() again
            if (MIDlet.isResumeRequested() && currentMIDlet != null) {
                try {
                    currentMIDlet.callStartApp();
                } catch (Exception e) {
                    System.out.println("[Display] resumeRequest startApp error: " + e.getMessage());
                }
            }

            // Process queued releases before applying the latest owner intent.
            reconcileSleepIntent();
            // Timed alerts advance their logical next screen even during Sleep.
            if (current != null && current == sleepScreen) tickSleepAlert();
            int refreshAfterAfk = NativeBridge.takeAfkRefresh();
            // 3. Repaint if needed (Canvas only)
            if (current instanceof Canvas) {
                Canvas canvas = (Canvas) current;
                if (refreshAfterAfk == 2) {
                    canvas.refreshAfterAfk(true);
                } else if (canvas.repaintPending) {
                    canvas.doPaint();
                } else if (refreshAfterAfk == 1) {
                    canvas.refreshAfterAfk(false);
                } else if (NativeBridge.jarSparsePaintDue()) {
                    // Diagnostic: invoke genuine Java paint() sparingly, even
                    // if the JAR's treo mode stopped requesting repaint().
                    // Does not alter repaintPending or the game tick loop.
                    // Canvas.doPaint() already serializes with paintLock.
                    canvas.doPaint();
                }
            }

            // Sleep in short intervals so we react quickly to destroyRequested
            try {
                if (eventWait && NativeBridge.displayWaitEnabled()
                        && refreshAfterAfk == 0
                        && !(current instanceof Canvas && ((Canvas) current).repaintPending)) {
                    // Bounded watchdog only for lifecycle paths without a wake signal.
                    NativeBridge.displayWaitIfUnchanged(wakeGeneration, displayWaitTimeout());
                } else if (current != null && current == sleepScreen) {
                    // No game repaint wakeups while hidden. Keep a bounded
                    // watchdog for toggle/stop/Alert timeout, without touching game ticks.
                    if (!MIDlet.isDestroyRequested()) Thread.sleep(40);
                } else if (NativeBridge.afkSuspended()) {
                    if (!MIDlet.isDestroyRequested()) Thread.sleep(16);
                } else {
                    for (int i = 0; i < 4 && !MIDlet.isDestroyRequested(); i++) {
                        Thread.sleep(4);
                    }
                }
            } catch (InterruptedException e) {
                break;
            }
        }

        if (current != null && current == sleepScreen) NativeBridge.angelSleepGcSet(false);
        eventQueue.stopProcessing();

        // Destroy current Canvas context to release native CGBitmapContext memory
        if (current instanceof Canvas) {
            ((Canvas) current).hideNotify();
            ((Canvas) current).destroyContext();
        }
        current = null;
        sleepSaved = null;
        sleepScreen = null;
        currentMIDlet = null;
        instance = null; // Reset for next MIDlet launch
        System.out.println("[Display] Event loop stopped");
    }

    /**
     * Stop the event loop.
     */
    public void stopEventLoop() {
        running = false;
        NativeBridge.displayWake();
    }
}
