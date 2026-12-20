# Sound and vibration test

Port menu: Language and sound (title screen: Options, Sound) > Sound and vibration test.
It checks each speaker and each Joy-Con motor alone, outside the game logic.

* Left D-pad = left side, right face buttons by position = right side: up = north [X], left = west [Y], down = south [B], right = east [A]. The two buttons of a row give the same signal on the other side.
* L: sound mode. R: vibration mode. ZL / ZR: level down / up. +: exit.
* Sound: 1 kHz, 100 Hz, noise (0.5 s) or a 100 Hz to 8 kHz sweep (1 s) at -24, -12 or -3 dBFS on one physical channel, exact silence on the other. It replaces the final mix (psyz `audio_callback`): no Swap L/R, balance or volume. Game sound stays off until 0.2 s after the end. The Saturn SFX and librarian music streams are separate and stay on: test at the title or outside Saturn rooms. A voice line held under the menu pauses the audio: the page says so and plays nothing.
* Vibration (Switch only): low band 160 Hz 1 s, high band 320 Hz 1 s, 3 taps of 60 ms, or a ramp from 0.0078 to 0.25 in 1.5 s, at 0.0078, 0.05 or 0.25, raw: no rumble strength, min, max, balance or floor. Game rumble is off while the page is open.
* The L / R lines show the last vibration libnx got per handle, after the left / right routing; they stay after the end. Taps are 4 frames (67 ms): pattern time counts game frames.

How to read it:
* The same signal is quieter on one side: the speaker or its route in the system is weaker. The game is not the cause.
* Sound plays on the wrong side: the system or the speakers swap channels.
* One Joy-Con buzzes less at the same values on both L / R lines: that Joy-Con's motor is weaker.
* The L / R lines differ for a mirrored press, or a line starts with "-" (no side): the port routes the handles wrong. Report it with sotn.log.
* Nothing at the lowest level is normal for some motors: 0.0078 is the smallest step.
