package javax.microedition.media;

import javax.microedition.lcdui.Display;

/**
 * Silent compatibility backend. BasePlayer owns the standard J2ME lifecycle;
 * only finite playback completion is synthesized on the existing event queue.
 * No media buffers, decoders, native handles, timers or extra threads.
 */
public class SilentPlayer extends BasePlayer {
    private long generation;
    private boolean infinite;

    public synchronized void setLoopCount(int count) {
        super.setLoopCount(count);
        infinite = count == -1;
    }

    public synchronized void start() throws MediaException {
        long before = generation;
        boolean alreadyStarted = state == STARTED;
        super.start();
        // STARTED listeners may stop/close/restart this player reentrantly.
        // Only the still-current start is allowed to schedule completion.
        if (!alreadyStarted && state == STARTED && generation == before && !infinite) {
            final long ticket = ++generation;
            Display.postMediaCompletion(new Runnable() {
                public void run() { finish(ticket); }
            });
        }
    }

    private void finish(long ticket) {
        final long completionGeneration;
        synchronized (this) {
            if (state != STARTED || generation != ticket) return;
            completionGeneration = ++generation;
        }

        // Match BasePlayer's normal completion ordering: STOPPED, then
        // END_OF_MEDIA. A listener that restarts/closes the player invalidates
        // the old completion, preventing an event from leaking into new play.
        try {
            super.stop();
        } catch (MediaException ignored) {
            return;
        }

        synchronized (this) {
            if (generation != completionGeneration || state != PREFETCHED) return;
        }
        postEvent(PlayerListener.END_OF_MEDIA, Long.valueOf(TIME_UNKNOWN));
    }

    public synchronized void stop() throws MediaException {
        ++generation;
        super.stop();
    }

    public synchronized void deallocate() {
        ++generation;
        super.deallocate();
    }

    public synchronized void close() {
        ++generation;
        super.close();
    }
}
