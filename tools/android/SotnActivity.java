// SPDX-License-Identifier: AGPL-3.0-or-later
package org.sotnnative.sotn;

import android.content.Context;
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

    @Override
    protected String[] getLibraries() {
        return new String[] {"main"};
    }

    /**
     * The descriptor of the built-in pad of an AYN handheld whose key codes
     * follow Nintendo letters, or null. ThorOS: always this name with the ID of
     * an Xbox 360 pad, which a real one does not have; an app cannot read its
     * layout setting, so its default counts. AYN's system: 0112 is the Xbox layout.
     */
    static String nintendoPad() { // android.c
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice d = InputDevice.getDevice(id);
            if (d == null || !d.supportsSource(InputDevice.SOURCE_GAMEPAD)) {
                continue;
            }
            int vendor = d.getVendorId(), product = d.getProductId();
            if (vendor == 0x2020 && product == 0x0111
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
    @SuppressWarnings("deprecation")
    protected void onDestroy() {
        audio().abandonAudioFocus(focus);
        super.onDestroy();
    }
}
