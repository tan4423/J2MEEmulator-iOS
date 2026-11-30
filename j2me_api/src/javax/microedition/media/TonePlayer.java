package javax.microedition.media;

import javax.microedition.media.control.ToneControl;

/** ToneControl remains available; sequences are never rendered or retained. */
public class TonePlayer extends SilentPlayer implements ToneControl {
    public TonePlayer() {
        addControl(ToneControl.class.getName(), this);
        addControl("ToneControl", this);
    }

    public synchronized void setSequence(byte[] seq) {
        if (state == STARTED || state == CLOSED)
            throw new IllegalStateException("Cannot set sequence in current state");
    }
}
