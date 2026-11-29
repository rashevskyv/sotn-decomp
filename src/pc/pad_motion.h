// The sideways tilt and the shake of the first pad with an accelerometer (the
// Switch console, a DualSense), for the HUD hearts liquid. port_menu.c and
// tools/hud_liquid_sim include it after SDL. SDL reads "up" as (0, g, 0)
// upright and x < 0 when the right side is lower. Units (m/s2 or g) do not
// matter: both values are measured against the length of the vector.
#ifndef PAD_MOTION_H
#define PAD_MOTION_H

#define PAD_SHAKE_CALM 0.08f // a change under this part of g: a calm hand
static float g_PadG; // the length of the last vector (the simulator shows it)

// Returns the screen slope of a level line x 256 (screen y goes down),
// clamped to 45 degrees; *shake = the change since the last call over a calm
// hand, x 1024 of g. Both 0 without a pad.
static int Pad_Motion(int* shake) {
    static float prev[3];
    static int seen, logged;
    int n = 0, i, k = 0;
    float a[3], d, g;
    SDL_JoystickID* ids = SDL_GetGamepads(&n);

    *shake = 0;
    for (i = 0; ids && i < n; i++) {
        SDL_Gamepad* p = SDL_GetGamepadFromID(ids[i]);
        if (!p || !SDL_GamepadHasSensor(p, SDL_SENSOR_ACCEL)) {
            continue;
        }
        if (!SDL_GamepadSensorEnabled(p, SDL_SENSOR_ACCEL)) {
            SDL_SetGamepadSensorEnabled(p, SDL_SENSOR_ACCEL, true);
        }
        if (SDL_GetGamepadSensorData(p, SDL_SENSOR_ACCEL, a, 3)) {
            g = SDL_sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
            d = SDL_sqrtf(a[1] * a[1] + a[2] * a[2]);
            k = d < g * 0.1f ? 0 : (int)(a[0] / d * 256.0f);
            if (!logged && g > 0.0f) { // sotn.log: which units the pad gives
                logged = 1;
                fprintf(stderr, "[pad] accelerometer |a| %.2f (9.8 m/s2 or 1 g)\n",
                        g);
            }
            d = SDL_sqrtf((a[0] - prev[0]) * (a[0] - prev[0]) +
                          (a[1] - prev[1]) * (a[1] - prev[1]) +
                          (a[2] - prev[2]) * (a[2] - prev[2]));
            if (seen && g > 0.0f && d > g * PAD_SHAKE_CALM) {
                *shake = (int)((d / g - PAD_SHAKE_CALM) * 1024.0f);
            }
            prev[0] = a[0];
            prev[1] = a[1];
            prev[2] = a[2];
            seen = 1;
            g_PadG = g;
        }
        break;
    }
    SDL_free(ids);
    return k < -256 ? -256 : k > 256 ? 256 : k;
}

#endif
