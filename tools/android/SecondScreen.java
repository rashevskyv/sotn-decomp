// SPDX-License-Identifier: AGPL-3.0-or-later
package org.sotnnative.sotn;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.ActivityOptions;
import android.app.Presentation;
import android.content.Context;
import android.content.DialogInterface;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Insets;
import android.graphics.Paint;
import android.graphics.Rect;
import android.hardware.display.DisplayManager;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.util.Log;
import android.view.Display;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowManager;

import java.nio.ByteBuffer;

/**
 * The map and status panel on the other display. C draws the picture
 * (second_screen.c), this shows it: in a Presentation where the display takes
 * one, else in a small activity of our own (Side). The game runs from onStart
 * to onStop; all of this is on the UI thread.
 */
public class SecondScreen implements DisplayManager.DisplayListener {
    static native void nativeOpen(int w, int h); // android.c
    static native void nativeClose();
    static native int nativeCopy(ByteBuffer rgba, int serial);
    static native void nativeTap(int x, int y);
    static native boolean nativeEnabled();

    // A tap on the other display makes it the system's focused display, and the
    // keys and sticks go there. So the window takes the focus and hands them to
    // the game (FLAG_NOT_FOCUSABLE lost them to whatever was under it).
    private static final int FLAGS = WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL
            | WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON;

    private static SecondScreen live; // the started one, for Side

    private final Activity game;
    private final DisplayManager displays;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private Presentation dialog;
    private Side side;
    private int shown = -1; // the display a window is on or asked for
    private long retryAt;
    private int tries; // since the last event: a refusal can last, do not poll it
    private boolean noSide; // the system refused our activity there
    private String said;

    private final Runnable poll = new Runnable() { // no lambda: android.jar
        @Override
        public void run() {
            boolean on = update();
            if (on && Panel.current != null) {
                Panel.current.pull();
            }
            handler.postDelayed(this, on && Panel.current != null ? 100 : 1000);
        }
    };

    SecondScreen(Activity game) {
        this.game = game;
        displays = (DisplayManager) game.getSystemService(Context.DISPLAY_SERVICE);
    }

    void start() {
        live = this;
        displays.registerDisplayListener(this, handler);
        retry();
    }

    void stop() {
        if (live != this) {
            return;
        }
        live = null;
        handler.removeCallbacks(poll);
        displays.unregisterDisplayListener(this);
        close();
    }

    /** Focus or configuration changed: look again at once. */
    void retry() {
        if (live == this) {
            retryAt = 0;
            tries = 0;
            handler.removeCallbacks(poll);
            handler.post(poll);
        }
    }

    @Override
    public void onDisplayAdded(int id) {
        noSide = false;
        retry();
    }

    @Override
    public void onDisplayRemoved(int id) {
        noSide = false;
        retry();
    }

    @Override
    public void onDisplayChanged(int id) {
        update();
    }

    private void say(String line) {
        if (!line.equals(said)) {
            said = line;
            Log.i("sotn-screen", line);
        }
    }

    private static int displayOf(Activity a) {
        return a.getWindowManager().getDefaultDisplay().getDisplayId();
    }

    /** The other display for the panel, or null. */
    private Display pick() {
        if (displayOf(game) != Display.DEFAULT_DISPLAY) {
            say("no panel: the game is not on the main display");
            return null;
        }
        Display best = null;
        for (Display d : displays.getDisplays()) {
            if (d.getDisplayId() != Display.DEFAULT_DISPLAY
                    && (d.getFlags() & Display.FLAG_PRIVATE) == 0
                    && d.getState() != Display.STATE_OFF
                    && (best == null || d.getDisplayId() < best.getDisplayId())) {
                best = d;
            }
        }
        if (best == null) {
            say("no panel: no other display");
        }
        return best;
    }

    /** Opens or closes the window as things are now; false: the setting is off. */
    private boolean update() {
        if (live != this) {
            return false;
        }
        if (!nativeEnabled()) {
            if (shown >= 0) {
                close();
                front();
            }
            noSide = false;
            tries = 0;
            return false;
        }
        Display d = pick();
        if (shown >= 0 && (d == null || shown != d.getDisplayId())) {
            close();
            front();
        }
        if (d == null || shown >= 0 || !game.hasWindowFocus() || tries >= 3
                || SystemClock.uptimeMillis() < retryAt) {
            return true;
        }
        retryAt = SystemClock.uptimeMillis() + 1000;
        tries++;
        if ((d.getFlags() & Display.FLAG_PRESENTATION) != 0) {
            present(d);
        } else if (!noSide) {
            startSide(d.getDisplayId());
        }
        return true;
    }

    private void present(Display d) {
        final Presentation p;
        try {
            p = new Presentation(game, d) {
                @Override
                public boolean dispatchKeyEvent(KeyEvent e) {
                    return game.dispatchKeyEvent(e) || super.dispatchKeyEvent(e);
                }

                @Override
                public boolean dispatchGenericMotionEvent(MotionEvent e) {
                    return stick(game, e) || super.dispatchGenericMotionEvent(e);
                }
            };
            p.getWindow().addFlags(FLAGS);
            p.getWindow().clearFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
            p.requestWindowFeature(Window.FEATURE_NO_TITLE);
            p.setContentView(new Panel(p.getContext()));
            p.setCancelable(false);
            // Android closes it when the display goes: forget it
            p.setOnDismissListener(new DialogInterface.OnDismissListener() {
                @Override
                public void onDismiss(DialogInterface i) {
                    if (dialog == p) {
                        dialog = null;
                        shown = -1;
                    }
                }
            });
            p.show();
        } catch (RuntimeException e) { // InvalidDisplayException, BadTokenException
            // the name only: the message differs every time
            say("display " + d.getDisplayId() + " refused the presentation: "
                    + e.getClass().getSimpleName());
            // show() leaks a listener when it fails: update() gives up after a few
            return;
        }
        dialog = p;
        shown = d.getDisplayId();
        say("panel on display " + shown + ": presentation");
    }

    // sticks, triggers and the hat only: a pointer has coordinates of its own
    private static boolean stick(Activity game, MotionEvent e) {
        return (e.getSource() & InputDevice.SOURCE_CLASS_JOYSTICK) != 0
                && game.dispatchGenericMotionEvent(e);
    }

    private void startSide(int id) {
        if (Build.VERSION.SDK_INT < 29) { // isActivityStartAllowedOnDisplay
            say("no panel: display " + id + " takes no presentation, Android is too old");
            return;
        }
        Intent intent = new Intent(game, Side.class)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_NO_ANIMATION);
        ActivityManager am = (ActivityManager) game.getSystemService(Context.ACTIVITY_SERVICE);
        try {
            if (am.isActivityStartAllowedOnDisplay(game, id, intent)) {
                shown = id;
                game.startActivity(intent,
                        ActivityOptions.makeBasic().setLaunchDisplayId(id).toBundle());
                say("panel on display " + id + ": activity");
                return;
            }
        } catch (RuntimeException e) {
            Log.w("sotn-screen", e);
        }
        shown = -1;
        noSide = true;
        say("no panel: display " + id + " refused the activity");
    }

    /**
     * The pad follows the top display. A new activity there takes it along, and a
     * panel that closes leaves it to what was under it: take it back.
     */
    private void front() {
        ActivityManager am = (ActivityManager) game.getSystemService(Context.ACTIVITY_SERVICE);
        for (ActivityManager.AppTask task : am.getAppTasks()) {
            try {
                if (task.getTaskInfo().id == game.getTaskId()) {
                    task.moveToFront();
                    Log.i("sotn-screen", "game task to the front");
                }
            } catch (RuntimeException e) { // a task that just went away
                Log.w("sotn-screen", e);
            }
        }
    }

    private void close() {
        shown = -1;
        if (dialog != null) {
            Presentation p = dialog;
            dialog = null;
            p.dismiss();
        }
        if (side != null) {
            side.finishAndRemoveTask();
            side = null;
        }
    }

    /** The panel as an activity, for a display that takes no presentation. */
    public static class Side extends Activity {
        @Override
        protected void onCreate(Bundle state) {
            super.onCreate(state);
            SecondScreen s = live;
            // no game (a restore after the process died), not wanted any more,
            // or the system put us over the game
            if (s == null || s.shown != displayOf(this)) {
                if (s != null && displayOf(this) == Display.DEFAULT_DISPLAY) {
                    s.noSide = true;
                    s.shown = -1;
                    s.say("no panel: the activity came to the main display");
                }
                finishAndRemoveTask();
                return;
            }
            s.side = this;
            getWindow().addFlags(FLAGS);
            getWindow().clearFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
            setContentView(new Panel(this));
        }

        @Override
        protected void onResume() {
            super.onResume();
            if (live != null && live.side == this) {
                live.front();
            }
        }

        @Override
        public boolean dispatchKeyEvent(KeyEvent e) {
            return live != null && live.game.dispatchKeyEvent(e) || super.dispatchKeyEvent(e);
        }

        @Override
        public boolean dispatchGenericMotionEvent(MotionEvent e) {
            return live != null && stick(live.game, e) || super.dispatchGenericMotionEvent(e);
        }

        @Override
        protected void onDestroy() {
            if (live != null && live.side == this) {
                live.side = null; // shown stays: no new one before the next onStart
            }
            super.onDestroy();
        }
    }

    /** The picture, enlarged by a whole number, black around it. */
    static class Panel extends View {
        static Panel current; // the one C draws for

        private final Paint paint = new Paint();
        private final Rect dst = new Rect();
        private final Rect bars = new Rect(); // what the system bars cover
        private Bitmap bitmap;
        private ByteBuffer pixels;
        private int scale, serial;

        // lay out under the bars and keep the picture between them. Do not hide
        // them (here or by the theme's FLAG_FULLSCREEN): a window that can take
        // the focus would, and they are the way to the apps of this display
        @SuppressWarnings("deprecation") // the insets controller needs API 30
        Panel(Context context) {
            super(context);
            paint.setFilterBitmap(false);
            setSystemUiVisibility(SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                    | SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
        }

        @Override
        @SuppressWarnings("deprecation") // getInsets needs API 30
        public WindowInsets onApplyWindowInsets(WindowInsets in) {
            if (Build.VERSION.SDK_INT >= 30) {
                Insets i = in.getInsetsIgnoringVisibility(
                        WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
                bars.set(i.left, i.top, i.right, i.bottom);
            } else {
                bars.set(in.getSystemWindowInsetLeft(), in.getSystemWindowInsetTop(),
                        in.getSystemWindowInsetRight(), in.getSystemWindowInsetBottom());
            }
            fit();
            return in;
        }

        @Override
        protected void onSizeChanged(int w, int h, int oldw, int oldh) {
            fit();
        }

        private void fit() {
            int w = getWidth() - bars.left - bars.right;
            int h = getHeight() - bars.top - bars.bottom;
            if (w <= 0 || h <= 0) {
                return;
            }
            scale = Math.max(1, Math.min(w / 288, h / 240));
            // C refuses more than 800x480
            int pw = Math.max(1, Math.min(w / scale, 800));
            int ph = Math.max(1, Math.min(h / scale, 480));
            dst.left = bars.left + (w - pw * scale) / 2;
            dst.top = bars.top + (h - ph * scale) / 2;
            dst.right = dst.left + pw * scale;
            dst.bottom = dst.top + ph * scale;
            invalidate();
            if (current == this && bitmap.getWidth() == pw && bitmap.getHeight() == ph) {
                return;
            }
            bitmap = Bitmap.createBitmap(pw, ph, Bitmap.Config.ARGB_8888); // bytes R,G,B,A
            pixels = ByteBuffer.allocateDirect(pw * ph * 4);
            serial = 0;
            current = this;
            nativeClose(); // a size C refuses must not keep the old one open
            nativeOpen(pw, ph);
            Log.i("sotn-screen", "picture " + pw + "x" + ph + " at scale " + scale);
            if (live != null) {
                live.retry(); // pull it at once
            }
        }

        @Override
        protected void onDetachedFromWindow() {
            super.onDetachedFromWindow();
            if (current == this) { // an old window can go after the new one came
                current = null;
                nativeClose();
            }
        }

        void pull() {
            int next = nativeCopy(pixels, serial);
            if (next != serial) {
                serial = next;
                pixels.rewind();
                bitmap.copyPixelsFromBuffer(pixels);
                invalidate();
            }
        }

        @Override
        protected void onDraw(Canvas canvas) {
            canvas.drawColor(Color.BLACK);
            if (bitmap != null) {
                canvas.drawBitmap(bitmap, null, dst, paint);
            }
        }

        @Override
        public boolean onTouchEvent(MotionEvent e) {
            if (current == this && e.getActionMasked() == MotionEvent.ACTION_DOWN) {
                // no front() here: the focus stays on this window, which feeds the
                // game. Each move of it makes Android release the held buttons
                if (dst.contains((int) e.getX(), (int) e.getY())) {
                    nativeTap(((int) e.getX() - dst.left) / scale,
                            ((int) e.getY() - dst.top) / scale);
                }
            }
            return true;
        }
    }
}
