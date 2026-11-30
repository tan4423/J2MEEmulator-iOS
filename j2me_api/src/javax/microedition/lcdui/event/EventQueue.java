/*
 * Copyright 2012 Kulikov Dmitriy
 * Copyright 2017 Nikita Shakarun
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

package javax.microedition.lcdui.event;

import javax.microedition.util.LinkedList;

/**
 * One monitor protects queue contents, worker identity and stop predicate.
 * No polling; callbacks run outside the queue monitor.
 */
public class EventQueue implements Runnable {
    private static volatile boolean immediate;
    private final LinkedList<Event> queue = new LinkedList<>();
    private final Object callbackLock = new Object();
    private boolean enabled;
    private boolean stopped;
    private Thread thread;
    private long generation;
    // Set only while holding callbackLock, observed under queue.
    private Thread callbackThread;

    public static void setImmediate(boolean value) { immediate = value; }
    public static boolean isImmediate() { return immediate; }

    public void postEvent(Event event) {
        if (immediate) {
            final long submitted;
            synchronized (queue) {
                if (stopped) { event.recycle(); return; }
                submitted = generation;
            }
            synchronized (callbackLock) {
                runCallback(event, false, true, submitted);
            }
            return;
        }
        postDeferredEvent(event);
    }

    /** Media completion must never re-enter start() in immediate mode. */
    public void postDeferredEvent(Event event) {
        synchronized (queue) {
            // Before the first start, MIDlet startup may enqueue callSerially.
            // After stop, reject late producers until explicitly restarted.
            if (stopped) { event.recycle(); return; }
            if (queue.isEmpty() || event.placeableAfter(queue.getLast())) {
                event.enterQueue();
                queue.addLast(event);
                queue.notifyAll();
            } else {
                event.recycle();
            }
        }
    }

    // Internal scheduler transition: wake the emulator's own idle worker
    // once, without enqueuing a game event or changing the wait predicate.
    // miniJVM's Object.wait exit checkpoint applies/restores owner QoS.
    public void schedulingPolicyChanged() {
        synchronized (queue) {
            if (enabled && !stopped && thread != null) queue.notifyAll();
        }
    }

    public boolean isEmpty() {
        synchronized (queue) { return queue.isEmpty(); }
    }

    private void clearLocked() {
        Event event;
        while ((event = queue.removeFirst()) != null) {
            try { event.leaveQueue(); } finally { event.recycle(); }
        }
    }

    public void clear() {
        synchronized (queue) { clearLocked(); }
    }

    public void startProcessing() {
        synchronized (queue) {
            // Do not revive an old worker while its stop is draining.
            if (thread != null || callbackThread != null) return;
            enabled = true;
            stopped = false;
            Thread next = new Thread(this, "MIDletEventQueue");
            thread = next;
            try {
                next.start();
            } catch (RuntimeException ex) {
                thread = null;
                enabled = false;
                stopped = true;
                clearLocked();
                queue.notifyAll();
                throw ex;
            } catch (Error ex) {
                thread = null;
                enabled = false;
                stopped = true;
                clearLocked();
                queue.notifyAll();
                throw ex;
            }
        }
    }

    public void stopProcessing() {
        synchronized (queue) {
            enabled = false;
            stopped = true;
            ++generation;
            Thread retiring = thread;
            queue.notifyAll();
            clearLocked();
            // A game callback may stop its own queue. Never wait on itself,
            // or on a worker waiting for the callback lock it currently owns.
            Thread caller = Thread.currentThread();
            if (caller != null && (caller == retiring || caller == callbackThread)) return;
            while ((retiring != null && thread == retiring) || callbackThread != null) {
                try {
                    queue.wait();
                } catch (InterruptedException ex) {
                    // Native teardown still owns the worker lifetime barrier.
                    // Keep its identity published; do not fake completion.
                    return;
                }
            }
        }
    }

    // Caller holds callbackLock. Claim callback ownership and check stop
    // atomically, even when an event was dequeued just before stop.
    private void runCallback(Event event, boolean paintOnly, boolean immediateAdmission, long submitted) {
        Thread previous;
        synchronized (queue) {
            if (stopped || submitted != generation) {
                if (!paintOnly) {
                    try { if (!immediateAdmission) event.leaveQueue(); } finally { event.recycle(); }
                }
                return;
            }
            if (immediateAdmission) event.enterQueue();
            previous = callbackThread;
            callbackThread = Thread.currentThread();
        }
        try {
            if (paintOnly) event.process();
            else event.run();
        } finally {
            synchronized (queue) {
                callbackThread = previous;
                queue.notifyAll();
            }
        }
    }

    @Override
    public void run() {
        final Thread worker = Thread.currentThread();
        synchronized (queue) {
            if (thread != worker) return;
        }
        try {
            for (;;) {
                Event event;
                long submitted;
                synchronized (queue) {
                    while (enabled && queue.isEmpty()) {
                        try {
                            queue.wait();
                        } catch (InterruptedException ex) {
                            // Interrupt is a shutdown signal here, not a
                            // reason to re-enter an indefinite wait.
                            enabled = false;
                            stopped = true;
                            break;
                        }
                    }
                    if (!enabled) return;
                    event = queue.removeFirst();
                    submitted = generation;
                }
                synchronized (callbackLock) {
                    runCallback(event, false, false, submitted);
                }
            }
        } finally {
            synchronized (queue) {
                if (thread == worker) {
                    enabled = false;
                    stopped = true;
                    ++generation;
                    try { clearLocked(); } finally {
                        thread = null;
                        queue.notifyAll();
                    }
                }
            }
        }
    }

    public void serviceRepaints(Event paintEvent) {
        if (immediate) return;
        final long submitted;
        synchronized (queue) {
            if (stopped) return;
            submitted = generation;
        }
        synchronized (callbackLock) {
            runCallback(paintEvent, true, false, submitted);
        }
    }
}
