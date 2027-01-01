// SPDX-License-Identifier: AGPL-3.0-or-later
package org.sotnnative.sotn;

import android.content.Context;
import android.content.res.Configuration;
import android.media.AudioManager;
import android.view.InputDevice;

import org.libsdl.app.SDLActivity;

/** SDL's activity: one library (SDL is linked into it) and the audio focus. */
public class SotnActivity extends SDLActivity {
    private static native void nativeAudioFocus(boolean has); // android.c

    // a short "may duck" loss (a notification) keeps the sound
    private final AudioManager.OnAudioFocusChangeListener focus =
            new AudioManager.OnAudioFocusChangeListener() { // no lambda: android.jar
        @Override
        public void onAudioFocusChange(int change) {
            if (!mBrokenLibraries) {
                nativeAudioFocus(change != AudioManager.AUDIOFOCUS_LOSS
                        && change != AudioManager.AUDIOFOCUS_LOSS_TRANSIENT);
            }
        }
    };

    private SecondScreen panel; // from onStart to onStop

    @Override
    protected String[] getLibraries() {
        return new String[] {"main"};
    }

    /**
     * The descriptor of the built-in pad of an AYN handheld whose key codes
     * follow Nintendo letters, or null. ThorOS: always this name with the ID of
     * an Xbox 360 pad, which a real one does not have; an app cannot read its
     * layout setting, so its default counts. AYN's system: 0112 is the Xbox layout,
     * taken only when the player says the letters are Nintendo's ({@code always}).
     */
    static String nintendoPad(boolean always) { // android.c
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice d = InputDevice.getDevice(id);
            if (d == null || !d.supportsSource(InputDevice.SOURCE_GAMEPAD)) {
                continue;
            }
            int vendor = d.getVendorId(), product = d.getProductId();
            if (vendor == 0x2020 && (product == 0x0111 || always && product == 0x0112)
                    || vendor == 0x045e && product == 0x028e
                    && "Xbox Wireless Controller".equals(d.getName())) {
                return d.getDescriptor();
            }
        }
        return null;
    }

    private AudioManager audio() {
        return (AudioManager) getSystemService(Context.AUDIO_SERVICE);
    }

    @Override
    @SuppressWarnings("deprecation") // the AudioFocusRequest form needs API 26
    protected void onResume() {
        super.onResume();
        if (audio().requestAudioFocus(focus, AudioManager.STREAM_MUSIC,
                AudioManager.AUDIOFOCUS_GAIN)
                == AudioManager.AUDIOFOCUS_REQUEST_GRANTED && !mBrokenLibraries) {
            nativeAudioFocus(true);
        }
    }

    @Override
    protected void onStart() {
        super.onStart();
        if (!mBrokenLibraries) {
            if (panel == null) {
                panel = new SecondScreen(this);
            }
            panel.start();
        }
    }

    @Override
    protected void onStop() {
        if (panel != null) {
            panel.stop();
        }
        super.onStop();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus && panel != null) {
            panel.retry();
        }
    }

    // with a focus of its own on each display, coming back from an app on the
    // other one changes no window focus (never called before Android 10)
    @Override
    public void onTopResumedActivityChanged(boolean top) {
        super.onTopResumedActivityChanged(top);
        if (top && panel != null) {
            panel.retry();
        }
    }

    @Override
    public void onConfigurationChanged(Configuration config) {
        super.onConfigurationChanged(config);
        if (panel != null) {
            panel.retry(); // the game may be on another display now
        }
    }

    @Override
    @SuppressWarnings("deprecation")
    protected void onDestroy() {
        if (panel != null) {
            panel.stop(); // before SDL waits for its thread
        }
        audio().abandonAudioFocus(focus);
        super.onDestroy();
    }
}
