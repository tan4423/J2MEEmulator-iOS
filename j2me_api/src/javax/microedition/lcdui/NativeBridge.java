package javax.microedition.lcdui;

/**
 * Native bridge to Core Graphics rendering on iOS.
 * Each method maps to a CGContext operation via miniJVM native methods.
 * Analogous to J2ME-Loader's use of android.graphics.Canvas.
 */
public class NativeBridge {
    static native char[] takeText(int itemIndex, int revision);
    static native void lockScreen();
    static native void unlockScreen();
    static native int screenRevision();
    // Context
    public static native long createContext(int w, int h);
    public static native void destroyContext(long ctx);
    public static native void flushToScreen(long ctx);
    // Optional GameCanvas AFK diagnostic. -1 skips only the display buffer
    // blit, 0 does normal unmeasured work, >0 is a thread CPU clock stamp.
    static native long afkBufferBlitBegin(int canvasWidth, int canvasHeight, boolean safeGameBuffer);
    static native void afkBufferBlitEnd(long cpuStamp);
    static native long profilePaintBegin();
    static native void profilePaintEnd(long cpuStart);
    static native boolean afkSuspended();
    static native void angelSleepGcSet(boolean enabled);
    static native int angelSleepRequested(); // -1: desktop H control; 0/1: iOS owner intent
    static native int takeAfkRefresh();
    static native int afkPaintPolicy();
    static native boolean ninjaDeepActive();
    static native boolean ninjaDeepSkip(Object canvas, int stage);
    static native boolean ninjaCorePaint(Object canvas);
    static native void ninjaCorePaintResult(int reason);
    // Native build switch: only deep Treo (mode 8) can use byte caching.
    static native boolean afkImageCacheEnabled();
    static native void imageCacheNote(int batchedHits, int storedSourceBytes);
    static native void afkCanvasResult(int result);
    static native boolean afkBypassPaint();
    static native long beginAfkPaint(long canvas, boolean headless);
    static native void endAfkPaint(long previous);

    // Color & State
    public static native void setColor(long ctx, int argb);
    public static native void setClip(long ctx, int x, int y, int w, int h);
    public static native void setStrokeStyle(long ctx, int style);

    // Drawing
    public static native void drawLine(long ctx, int x1, int y1, int x2, int y2);
    public static native void fillRect(long ctx, int x, int y, int w, int h);
    public static native void drawRect(long ctx, int x, int y, int w, int h);
    public static native void fillArc(long ctx, int x, int y, int w, int h, int sa, int aa);
    public static native void drawArc(long ctx, int x, int y, int w, int h, int sa, int aa);
    public static native void fillRoundRect(long ctx, int x, int y, int w, int h, int aw, int ah);
    public static native void drawRoundRect(long ctx, int x, int y, int w, int h, int aw, int ah);

    // Text
    public static native void setFont(long ctx, int face, int style, int size);
    public static native void drawString(long ctx, String str, int x, int y, int anchor);
    public static native int getStringWidth(long ctx, String str);
    public static native int getFontHeight(long ctx);
    public static native int getFontAscent(long ctx);

    // Image
    public static native long createMutableImage(int w, int h);
    public static native long createImageFromData(byte[] data, int offset, int length);
    public static native void destroyImage(long img);
    public static native int getImageWidth(long img);
    public static native int getImageHeight(long img);
    public static native long getImageContext(long img);
    public static native void drawImage(long ctx, long img, int x, int y, int anchor);
    public static native void drawRegion(long ctx, long img, int xSrc, int ySrc,
        int wSrc, int hSrc, int transform, int xDst, int yDst, int anchor);
    public static native void drawRGB(long ctx, int[] rgbData, int offset,
        int scanlength, int x, int y, int w, int h, int processAlpha);
    public static native void getImageRGB(long img, int[] rgbData, int offset,
        int scanlength, int x, int y, int w, int h);
    public static native void fillPolygon(long ctx, int[] xPoints, int[] yPoints, int nPoints);
    public static native void drawPolygon(long ctx, int[] xPoints, int[] yPoints, int nPoints);
    public static native void copyArea(long ctx, int xSrc, int ySrc, int w, int h, int xDst, int yDst);

    // Input
    public static native int[] pollInputEvent();

    // Lifecycle — check if native side requested MIDlet stop
    public static native boolean isStopRequested();
    // Called only by MIDletRunner on startup/lifecycle failure, never per tick.
    public static native void reportLaunchError(String detail);
    public static native void startupPhase(int phase, long elapsedNanos);
    // Event-only network diagnostic phases, no host, URL, or packet bytes.
    public static native void netTraceStage(int stage);

    // Event wake generation is taken before polling input, to avoid lost
    // signals in the diagnostic idle Display sleep path.
    static native boolean displayWaitEnabled();
    static native int displayWaitVersion();
    static native int displayWaitIfUnchanged(int generation, int maxMilliseconds);
    static native void displayWake();

    // Diagnostic only: due at most 1 or 3 times/s. Renderer still blocks
    // frame submission; JAR/game code and its normal tick are unchanged.
    static native boolean jarSparsePaintDue();

    // UI (Forms/Lists/Alerts)
    public static native void formBegin(String title, int type);
    public static native void formAddStringItem(String label, String text, int appearance);
    public static native void formAddTextField(String label, String text, int maxSize, int constraints);
    static native void formAddChoice(String label, int selected);
    static native void formAddChoiceOption(String text);
    public static native void formAddCommand(String label, int type, int priority, int id);
    public static native void formShow();
    public static native void showCanvas();
    static native void listSetLastIcon(long handle);
    public static native void listAddItem(String text);
    public static native void setListType(int type);
    public static native void setAlertText(String text, int timeout);

    // Audio — WAV/MP3 (AVAudioPlayer)
    public static native long audioCreatePlayer(byte[] data);
    public static native void audioStart(long handle);
    public static native void audioStop(long handle);
    public static native void audioClose(long handle);
    public static native void audioSetLoop(long handle, int count);
    public static native void audioSetVolume(long handle, float volume);
    public static native long audioGetDuration(long handle);
    public static native long audioGetTime(long handle);

    // Audio — MIDI (AVMIDIPlayer + gs_instruments.sf2)
    public static native long audioCreateMidiPlayer(byte[] data);
    public static native void audioMidiStart(long handle);
    public static native void audioMidiStop(long handle);
    public static native void audioMidiClose(long handle);

    // Audio — Tone (convenience, uses MIDI internally)
    public static native void audioPlayTone(int note, int duration, int volume);

    // MascotCapsule micro3D — blit GL framebuffer pixels to CGBitmapContext
    public static native void mc3dBlitToGraphics(long ctx, long pixelsAddr, int width, int height);
    // MascotCapsule micro3D — read Canvas CGBitmapContext pixels as RGBA for GL texture upload
    public static native void mc3dReadCanvasPixels(long ctx, long dstAddr, int width, int height);

    // Platform
    public static native void platformRequest(String url);

    // Haptics
    public static native void vibrate(int durationMs);
}
