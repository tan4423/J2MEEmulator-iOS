package javax.microedition.media;

import java.io.IOException;
import java.io.InputStream;
import javax.microedition.media.tone.ToneManager;

public class Manager {
    public static final String TONE_DEVICE_LOCATOR = "device://tone";
    public static final String MIDI_DEVICE_LOCATOR = "device://midi";

    public static Player createPlayer(InputStream stream, String type) throws IOException, MediaException {
        if (stream == null) throw new IllegalArgumentException("stream is null");
        // Own and close the stream as before, but do not read or buffer discarded audio.
        stream.close();
        if (type != null && (type.contains("midi") || type.contains("mid") || type.contains("sp-midi"))) {
            return new MidiPlayer(null);
        }
        return new MicroPlayer(null);
    }

    public static Player createPlayer(String locator) throws IOException, MediaException {
        if (locator == null) throw new IllegalArgumentException("locator is null");
        if (locator.equals(TONE_DEVICE_LOCATOR)) {
            return new TonePlayer();
        }
        if (locator.equals(MIDI_DEVICE_LOCATOR)) {
            return new MidiPlayer(null);
        }
        // Never download media that will be discarded.
        if (locator.startsWith("http://") || locator.startsWith("https://")) {
            return new MicroPlayer(null);
        }
        throw new MediaException("Unsupported locator: " + locator);
    }

    public static void playTone(int note, int duration, int volume) throws MediaException {
        ToneManager.play(note, duration, volume);
    }

    public static String[] getSupportedContentTypes(String protocol) {
        return new String[]{
            "audio/wav", "audio/x-wav",
            "audio/mpeg", "audio/mp3",
            "audio/midi", "audio/x-midi", "audio/sp-midi",
            "audio/x-tone-seq"
        };
    }

    public static String[] getSupportedProtocols(String contentType) {
        return new String[]{"device", "http", "https"};
    }

}
