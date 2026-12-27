package com.beyondthefissure.game;

import android.content.Context;
import android.content.pm.PackageManager;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.Rect;
import android.media.AudioFormat;
import android.media.AudioManager;
import android.media.AudioTrack;
import android.os.Build;
import android.util.Log;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;

/** The picture, the sound and the controls. */
final class Game extends SurfaceView implements SurfaceHolder.Callback {
    static final int WIDTH = 320, HEIGHT = 200, RATE = 44100;
    static final int RIGHT = 1, LEFT = 2, DOWN = 4, UP = 8, ACTION = 16;

    static native boolean start(int part);
    static native int play(int ticks, int keys, int[] picture);
    static native void mix(short[] out);
    static { System.loadLibrary("fissure"); }

    interface Listener { void part(int part); void finished(); }

    private final Listener listener;
    private volatile boolean awake, surface, chosen;
    private Thread pictures, sounds;
    private volatile int touched, pressed, tilted;      // what is held: on the glass, buttons and keys, sticks
    private volatile boolean glass;                     // draw the controls: not when a controller or keyboard is used
    private final java.util.concurrent.atomic.AtomicInteger tapped = new java.util.concurrent.atomic.AtomicInteger();   // went down since the last look, however shortly
    private float stickX, stickY;                       // where the thumb came down
    private int stickPointer = -1;

    Game(Context context, Listener listener) {
        super(context);
        this.listener = listener;
        glass = context.getPackageManager().hasSystemFeature(PackageManager.FEATURE_TOUCHSCREEN) && !Build.MANUFACTURER.equalsIgnoreCase("OUYA");
        getHolder().addCallback(this);
        setFocusable(true);
        setFocusableInTouchMode(true);
        setKeepScreenOn(true);
    }

    void begin(int part) { chosen = start(part); run(); }
    void wake() { awake = true; run(); }
    void sleep() { awake = false; run(); touched = pressed = tilted = 0; tapped.set(0); stickPointer = -1; }

    /** Before Android 8 the processor fills this surface: 600 lines are enough for it, and the graphics chip makes the rest. */
    @Override protected void onSizeChanged(int w, int h, int oldW, int oldH) {
        super.onSizeChanged(w, h, oldW, oldH);
        if (Build.VERSION.SDK_INT < 26 && h > 600) getHolder().setFixedSize(w * 600 / h, 600);
    }

    @Override public void surfaceCreated(SurfaceHolder h) { surface = true; run(); }
    @Override public void surfaceChanged(SurfaceHolder h, int format, int w, int hh) {}
    @Override public void surfaceDestroyed(SurfaceHolder h) { surface = false; run(); }

    /** Starts or stops the threads, as things now stand. Only called on the main thread. */
    private void run() {
        boolean on = awake && surface && chosen;
        if (on && pictures == null) {
            pictures = new Thread(this::showPictures, "pictures");
            sounds = new Thread(this::playSounds, "sounds");
            pictures.start(); sounds.start();
        } else if (!on && pictures != null) {
            Thread p = pictures, s = sounds;
            pictures = sounds = null;
            p.interrupt(); s.interrupt();
            try { p.join(); s.join(); } catch (InterruptedException e) { Thread.currentThread().interrupt(); }
        }
    }

    private boolean on() { return awake && surface && !Thread.currentThread().isInterrupted(); }

    private void showPictures() {
        int[] pixels = new int[WIDTH * HEIGHT];
        Bitmap picture = Bitmap.createBitmap(WIDTH, HEIGHT, Bitmap.Config.ARGB_8888);
        Paint sharp = new Paint();
        sharp.setFilterBitmap(false);
        Rect where = new Rect();
        long began = System.nanoTime(), ticks = 0, told = 0, spent = 0, waited = 0, shown = 0;
        int before = 0;
        while (on()) {
            // the game runs at 50 ticks a second, whatever the display does
            long due = (System.nanoTime() - began) / 20_000_000L - ticks;
            if (due < 1) {
                try { Thread.sleep(1); } catch (InterruptedException e) { return; }
                continue;
            }
            if (due > 5) { ticks += due - 5; due = 5; }   // it was held up: do not race to catch up
            ticks += due;
            int keys = touched | pressed | tilted | tapped.getAndSet(0);
            if ((keys & RIGHT) != 0) keys &= ~LEFT;
            if ((keys & UP) != 0) keys &= ~DOWN;
            int part = play((int) due, keys, pixels);
            if (part != before) { before = part; Log.i("Fissure", "part " + part); post(part == 0 ? listener::finished : () -> listener.part(part)); }
            if (part == 0) return;
            if (ticks - told >= 500) { told = ticks; Log.i("Fissure", "ticks " + ticks + " in " + (System.nanoTime() - began) / 1_000_000 + " ms, " + shown + " pictures of " + spent / 1000 / Math.max(shown, 1) + " us, of it waiting " + waited / 1000 / Math.max(shown, 1)); spent = waited = shown = 0; }
            picture.setPixels(pixels, 0, WIDTH, 0, 0, WIDTH, HEIGHT);
            long drawing = System.nanoTime();
            Canvas c = Build.VERSION.SDK_INT >= 26 ? getHolder().lockHardwareCanvas() : getHolder().lockCanvas();
            if (c == null) continue;
            waited += System.nanoTime() - drawing;
            try {
                int w = c.getWidth(), h = c.getHeight(), pw = Math.min(w, h * WIDTH / HEIGHT), ph = pw * HEIGHT / WIDTH;
                where.set((w - pw) / 2, (h - ph) / 2, (w + pw) / 2, (h + ph) / 2);
                c.drawColor(Color.BLACK);
                c.drawBitmap(picture, null, where, sharp);
                if (glass) controls(c, w, h);
            } finally { long posting = System.nanoTime(); getHolder().unlockCanvasAndPost(c); waited += System.nanoTime() - posting; }
            spent += System.nanoTime() - drawing; ++shown;
        }
    }

    private void playSounds() {
        android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_URGENT_AUDIO);
        int least = AudioTrack.getMinBufferSize(RATE, AudioFormat.CHANNEL_OUT_MONO, AudioFormat.ENCODING_PCM_16BIT);
        // the old way to ask, which Android 4.1 knows too
        AudioTrack track = new AudioTrack(AudioManager.STREAM_MUSIC, RATE, AudioFormat.CHANNEL_OUT_MONO, AudioFormat.ENCODING_PCM_16BIT, Math.max(least, 4096), AudioTrack.MODE_STREAM);
        if (track.getState() != AudioTrack.STATE_INITIALIZED) { Log.w("Fissure", "no sound output"); track.release(); return; }
        short[] some = new short[441];
        long n = 0, loud = 0;
        try {
            track.play();
            while (on()) {
                mix(some);
                for (short s : some) loud = Math.max(loud, Math.abs(s));
                if (track.write(some, 0, some.length) < 0) break;
                if (++n % 1000 == 0) { Log.i("Fissure", "sound: loudest " + loud + ", gaps " + (Build.VERSION.SDK_INT >= 24 ? track.getUnderrunCount() : -1)); loud = 0; }
            }
            track.pause(); track.flush();
        } finally { track.release(); }
    }

    // --- on the glass: the left thumb steers from wherever it comes down; jump and action on the right ---

    private final Paint ink = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path arrow = new Path();

    private static float unit(int w, int h) { return Math.min(w, h) / 100f; }

    private void controls(Canvas c, int w, int h) {
        float u = unit(w, h);
        int held = touched;
        for (int i = 0; i < 4; ++i) {   // right, down, left, up
            c.save();
            c.translate(22 * u, h - 26 * u); c.rotate(90 * i);
            arrow.rewind(); arrow.moveTo(17 * u, 0); arrow.lineTo(9 * u, -6 * u); arrow.lineTo(9 * u, 6 * u); arrow.close();
            shade((held & new int[] {RIGHT, DOWN, LEFT, UP}[i]) != 0); c.drawPath(arrow, ink);
            c.restore();
        }
        disc(c, w - 16 * u, h - 20 * u, 11 * u, (held & ACTION) != 0, "ACT", u);
        disc(c, w - 16 * u, h - 48 * u, 11 * u, (held & UP) != 0, "JUMP", u);
    }

    private void shade(boolean on) { ink.setStyle(Paint.Style.FILL); ink.setColor(on ? 0xA0FFF4D8 : 0x48FFF4D8); }

    private void disc(Canvas c, float x, float y, float r, boolean on, String name, float u) {
        shade(on); c.drawCircle(x, y, r, ink);
        ink.setColor(on ? 0xE0201018 : 0xB0FFF4D8); ink.setTextSize(5.5f * u); ink.setTextAlign(Paint.Align.CENTER); ink.setFakeBoldText(true);
        c.drawText(name, x, y + 2 * u, ink);
    }

    @Override public boolean onTouchEvent(MotionEvent e) {
        if ((e.getSource() & InputDevice.SOURCE_TOUCHSCREEN) != InputDevice.SOURCE_TOUCHSCREEN) return false;   // the OUYA controller's touch pad is a mouse
        glass = true;
        int what = e.getActionMasked(), index = e.getActionIndex(), w = getWidth(), h = getHeight(), keys = 0;
        float u = unit(w, h);
        if (what == MotionEvent.ACTION_CANCEL) { touched = 0; stickPointer = -1; return true; }
        boolean lifted = what == MotionEvent.ACTION_UP || what == MotionEvent.ACTION_POINTER_UP;
        if ((what == MotionEvent.ACTION_DOWN || what == MotionEvent.ACTION_POINTER_DOWN) && stickPointer < 0 && e.getX(index) < w * .45f) {
            stickPointer = e.getPointerId(index);
            float x = e.getX(index), y = e.getY(index), ax = 22 * u, ay = h - 26 * u;
            boolean onArrows = Math.hypot(x - ax, y - ay) < 22 * u;   // there the arrows mean what they show
            stickX = onArrows ? ax : x; stickY = onArrows ? ay : y;
        }
        for (int i = 0; i < e.getPointerCount(); ++i) {
            if (lifted && i == index) { if (e.getPointerId(i) == stickPointer) stickPointer = -1; continue; }
            float x = e.getX(i), y = e.getY(i);
            if (e.getPointerId(i) == stickPointer) {
                float dx = x - stickX, dy = y - stickY, far = 5 * u;
                if (dx > far) keys |= RIGHT; else if (dx < -far) keys |= LEFT;
                if (dy < -far && -dy > Math.abs(dx) * .5f) keys |= UP; else if (dy > far && dy > Math.abs(dx)) keys |= DOWN;
            } else if (x > w * .5f) keys |= y < h - 34 * u && x > w - 32 * u ? UP : ACTION;   // anywhere else on the right acts
        }
        tap(keys & ~touched);
        touched = keys;
        return true;
    }

    private void tap(int keys) { for (int was; !tapped.compareAndSet(was = tapped.get(), was | keys); ) {} }

    // --- controllers and keyboards ---

    static int key(int code) {
        switch (code) {
            case KeyEvent.KEYCODE_DPAD_RIGHT: case KeyEvent.KEYCODE_D: return RIGHT;
            case KeyEvent.KEYCODE_DPAD_LEFT: case KeyEvent.KEYCODE_A: return LEFT;
            case KeyEvent.KEYCODE_DPAD_DOWN: case KeyEvent.KEYCODE_S: return DOWN;
            case KeyEvent.KEYCODE_DPAD_UP: case KeyEvent.KEYCODE_W: case KeyEvent.KEYCODE_BUTTON_B: case KeyEvent.KEYCODE_BUTTON_Y: return UP;
            case KeyEvent.KEYCODE_BUTTON_A: case KeyEvent.KEYCODE_BUTTON_X: case KeyEvent.KEYCODE_BUTTON_START: case KeyEvent.KEYCODE_DPAD_CENTER:
            case KeyEvent.KEYCODE_SPACE: case KeyEvent.KEYCODE_ENTER: case KeyEvent.KEYCODE_Z: return ACTION;
            default: return 0;
        }
    }
    @Override public boolean onKeyDown(int code, KeyEvent e) {
        int k = key(code);
        if (k == 0) return super.onKeyDown(code, e);
        tap(k & ~pressed);
        pressed |= k; glass = false;
        return true;
    }
    @Override public boolean onKeyUp(int code, KeyEvent e) {
        int k = key(code);
        if (k == 0) return super.onKeyUp(code, e);
        pressed &= ~k;
        return true;
    }
    @Override public boolean onGenericMotionEvent(MotionEvent e) {
        if ((e.getSource() & InputDevice.SOURCE_JOYSTICK) != InputDevice.SOURCE_JOYSTICK) return super.onGenericMotionEvent(e);
        float x = e.getAxisValue(MotionEvent.AXIS_X) + e.getAxisValue(MotionEvent.AXIS_HAT_X), y = e.getAxisValue(MotionEvent.AXIS_Y) + e.getAxisValue(MotionEvent.AXIS_HAT_Y);
        tilted = (x > .4f ? RIGHT : x < -.4f ? LEFT : 0) | (y > .5f ? DOWN : y < -.5f ? UP : 0);
        if (tilted != 0) glass = false;
        return true;
    }
}
