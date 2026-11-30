"""Host-Java behavior check; actual iOS device remains a separate gate."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "j2me_api/src"

FIXTURE = r"""
import java.io.*;
import java.util.*;
import javax.microedition.media.*;
import javax.microedition.media.control.*;
import javax.microedition.lcdui.Display;

public class SilentMediaHarness {
    static void check(boolean ok) { if (!ok) throw new AssertionError(); }
    static class UnreadStream extends InputStream {
        boolean closed;
        public int read() { throw new AssertionError("audio stream was read"); }
        public void close() { closed = true; }
    }
    public static void main(String[] args) throws Exception {
        UnreadStream stream = new UnreadStream();
        Player p = Manager.createPlayer(stream, "audio/midi");
        check(stream.closed && p instanceof MidiPlayer);
        check(p.getState() == Player.UNREALIZED);
        final List<String> events = new ArrayList<String>();
        p.addPlayerListener(new PlayerListener() {
            public void playerUpdate(Player src, String e, Object data) { events.add(e); }
        });
        p.realize();
        check(p.getState() == Player.REALIZED);
        VolumeControl volume = (VolumeControl)p.getControl("VolumeControl");
        check(volume != null && volume.setLevel(67) == 67);
        volume.setMute(true);
        check(volume.isMuted());
        p.prefetch();
        check(p.getState() == Player.PREFETCHED);
        p.setLoopCount(3);
        p.start(); p.start();
        check(p.getState() == Player.STARTED && events.size() == 1);
        Display.drain();
        check(p.getState() == Player.PREFETCHED);
        check(events.equals(Arrays.asList("started", "stopped", "endOfMedia")));
        check(p.getDuration() == Player.TIME_UNKNOWN && p.getMediaTime() == Player.TIME_UNKNOWN);

        events.clear();
        p.start(); p.stop(); p.start(); Display.drain();
        check(events.equals(Arrays.asList("started", "stopped", "started", "stopped", "endOfMedia")));
        events.clear();
        p.setLoopCount(-1); p.start(); Display.drain();
        check(p.getState() == Player.STARTED && events.equals(Arrays.asList("started")));
        p.deallocate();
        check(p.getState() == Player.REALIZED);
        p.setLoopCount(1); p.start(); p.close(); Display.drain();
        check(p.getState() == Player.CLOSED);
        check(!events.contains("endOfMedia"));
        try { p.start(); throw new AssertionError("closed player started"); }
        catch (IllegalStateException expected) {}

        Player wav = Manager.createPlayer(new UnreadStream(), "audio/wav");
        check(wav instanceof MicroPlayer);
        Player url = Manager.createPlayer("https://invalid.invalid/audio.mp3");
        check(url != null);
        url.start(); Display.drain();
        check(url.getState() == Player.PREFETCHED);
        Player tone = Manager.createPlayer(Manager.TONE_DEVICE_LOCATOR);
        tone.realize();
        ((ToneControl)tone.getControl("ToneControl")).setSequence(new byte[] {1, 2});
        tone.start(); Display.drain();
        check(tone.getState() == Player.PREFETCHED);
        Manager.playTone(60, 10, 100);
        check(Display.empty());
        try { Manager.playTone(-1, 10, 100); throw new AssertionError(); }
        catch (IllegalArgumentException expected) {}

        Player a = new MicroPlayer(null), b = new MidiPlayer(null);
        a.start(); b.setLoopCount(-1); b.start(); a.close(); Display.drain();
        check(a.getState() == Player.CLOSED && b.getState() == Player.STARTED);
        b.close();
    }
}
"""
DISPLAY = r"""
package javax.microedition.lcdui;
import java.util.ArrayList;
public class Display {
    private static final ArrayList<Runnable> pending = new ArrayList<Runnable>();
    public static void postMediaCompletion(Runnable r) { pending.add(r); }
    public static void drain() { while (!pending.isEmpty()) pending.remove(0).run(); }
    public static boolean empty() { return pending.isEmpty(); }
}
"""

class SilentGameMediaTests(unittest.TestCase):
    def test_player_contract(self):
        javac, java = shutil.which("javac"), shutil.which("java")
        if not javac or not java:
            self.skipTest("Java toolchain unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            d = Path(tmp)
            (d / "Display.java").write_text(DISPLAY)
            (d / "SilentMediaHarness.java").write_text(FIXTURE)
            m = SRC / "javax/microedition/media"
            files = [m / (n + ".java") for n in (
                "BasePlayer", "SilentPlayer", "Player", "PlayerListener", "Control",
                "Controllable", "TimeBase", "MediaException", "Manager", "MicroPlayer",
                "MidiPlayer", "TonePlayer")]
            files += [m / "control/VolumeControl.java", m / "control/ToneControl.java",
                      m / "tone/ToneManager.java", m / "tone/MidiToneConstants.java"]
            subprocess.run([javac, "--release", "8", "-d", str(d),
                            str(d / "Display.java"), str(d / "SilentMediaHarness.java")]
                           + [str(x) for x in files], check=True, timeout=45)
            subprocess.run([java, "-cp", str(d), "SilentMediaHarness"],
                           check=True, timeout=15)

if __name__ == "__main__":
    unittest.main()
