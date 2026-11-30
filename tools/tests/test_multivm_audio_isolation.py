"""Silent game media must not own native handles or cross JVM boundaries."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BASE = ROOT / "J2MEEmulator/NativeBridge"
JAVA = ROOT / "j2me_api/src/javax/microedition"

class MultiVMAudioIsolationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.audio = (BASE / "j2me_audio.m").read_text()
        cls.bridge = (BASE / "jvm_bridge.c").read_text()

    def test_completion_is_owner_local_and_deferred(self):
        silent = (JAVA / "media/SilentPlayer.java").read_text()
        display = (JAVA / "lcdui/Display.java").read_text()
        queue = (JAVA / "lcdui/event/EventQueue.java").read_text()
        self.assertIn("Display.postMediaCompletion", silent)
        self.assertIn("generation != ticket", silent)
        self.assertIn("Display.eventQueue.postDeferredEvent", display)
        self.assertIn("public void postDeferredEvent(Event event)", queue)
        self.assertNotIn("j2me_input_post_key", self.audio)
        self.assertNotIn("new Thread", silent)

    def test_native_game_audio_is_inert(self):
        native = self.audio.split("// Game media ABI:", 1)[1]
        self.assertNotIn("AVAudioPlayer", native)
        self.assertNotIn("AVMIDIPlayer", self.audio)
        self.assertNotIn("ensureAudioSession", native)
        self.assertIn('runtime->jnienv->push_long(runtime->stack, 0)', native)
        for name in ("audioStart", "audioStop", "audioClose", "audioSetLoop",
                     "audioSetVolume", "audioMidiStart", "audioMidiStop",
                     "audioMidiClose", "audioPlayTone"):
            self.assertRegex(native, r'"' + name + r'"[^\n]+n_audioDiscard')
        for name in ("audioCreatePlayer", "audioCreateMidiPlayer"):
            self.assertRegex(native, r'"' + name + r'"[^\n]+n_audioZero')

    def test_stop_only_owning_session(self):
        stop = self.audio.split("void j2me_audio_stop_for_vm(MiniJVM *vm) {", 1)[1].split("\n}", 1)[0]
        self.assertIn("j2me_audio_background_revalidate()", stop)
        self.assertNotIn("j2me_audio_background_stop()", stop)
        self.assertIn("j2me_audio_stop_for_vm(slot->jvm)", self.bridge)
        self.assertNotIn("j2me_audio_stop_all();", self.bridge)
        self.assertIn("j2me_input_release_vm(slot->jvm)", self.bridge)
        self.assertIn("bridge_reserve_slot_locked(", self.bridge)

    def test_sound_bank_removed_and_api_patched(self):
        self.assertFalse((ROOT / "J2MEEmulator/Resources/sound_fonts/gs_instruments.sf2").exists())
        recipe = (ROOT / "codemagic.yaml").read_text()
        self.assertIn("BasePlayer,SilentPlayer,Manager,MicroPlayer,MidiPlayer,TonePlayer", recipe)
        self.assertIn("game_media=silent", recipe)
        self.assertIn("Unexpected bundled SoundFont", recipe)

if __name__ == "__main__":
    unittest.main()
