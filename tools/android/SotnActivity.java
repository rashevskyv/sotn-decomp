// SPDX-License-Identifier: AGPL-3.0-or-later
package org.sotnnative.sotn;

import android.content.Context;
import android.media.AudioManager;
import android.os.Bundle;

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
