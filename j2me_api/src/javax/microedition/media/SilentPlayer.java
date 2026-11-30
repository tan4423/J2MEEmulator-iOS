package javax.microedition.media;

import javax.microedition.lcdui.Display;

/**
 * Silent compatibility player: zero-duration finite playback completes once
 * on the owner-local event queue. Infinite playback lasts until stopped.
 * No media buffers, decoders, native handles, timers or extra threads.
 */
public class SilentPlayer extends BasePlayer {
    private long generation;
    private boolean infinite;

    public synchronized void realize() throws MediaException { super.realize(); }
    public synchronized void prefetch() throws MediaException { super.prefetch(); }

    public synchronized void setLoopCount(int count) {
        super.setLoopCount(count);
        infinite = count == -1;
    }

    public void start() throws MediaException {
        final long ticket;
        final boolean finite;
        synchronized (this) {
            prefetch();
            if (state != PREFETCHED) return;
            state = STARTED;
            ticket = ++generation;
            finite = !infinite;
        }
        try {
            postEvent(PlayerListener.STARTED, Long.valueOf(0));
        } finally {
            if (finite) {
                boolean current;
                synchronized (this) { current = state == STARTED && generation == ticket; }
                if (current) Display.postMediaCompletion(new Runnable() {
                    public void run() { finish(ticket); }
                });
            }
        }
    }

    private void finish(long ticket) {
        synchronized (this) {
            if (state != STARTED || generation != ticket) return;
            state = PREFETCHED;
            ++generation;
        }
        postEvent(PlayerListener.END_OF_MEDIA, Long.valueOf(0));
    }

    public void complete() {
        // No native completion is admitted; only the captured ticket ends playback.
    }

    public void stop() throws MediaException {
        synchronized (this) {
            if (state != STARTED) return;
            ++generation;
            state = PREFETCHED;
        }
        postEvent(PlayerListener.STOPPED, Long.valueOf(0));
    }

    public void deallocate() {
        boolean stopped;
        synchronized (this) {
            stopped = state == STARTED;
            if (!stopped && state != PREFETCHED) return;
            ++generation;
            state = REALIZED;
        }
        if (stopped) postEvent(PlayerListener.STOPPED, Long.valueOf(0));
    }

    public void close() {
        boolean stopped;
        synchronized (this) {
            if (state == CLOSED) return;
            stopped = state == STARTED;
            ++generation;
            state = CLOSED;
        }
        try {
            if (stopped) postEvent(PlayerListener.STOPPED, Long.valueOf(0));
        } finally {
            postEvent(PlayerListener.CLOSED, null);
        }
    }

    protected long doGetDuration() { return 0; }
    protected long doGetMediaTime() { return 0; }
    protected long doSetMediaTime(long now) throws MediaException { return 0; }
}
