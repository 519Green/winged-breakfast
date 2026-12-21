package com.wingedbreakfast.screensaver;

import android.content.Context;
import android.content.SharedPreferences;

/** The three settings, shared by the screensaver and the settings screen. */
final class Prefs {
    static final int SPEED_MIN = 25, SPEED_MAX = 300, SPEED_STEP = 5, COUNT_MAX = 30;
    static final String SPEED = "speed", TOASTERS = "toasters", TOAST = "toast";

    private Prefs() { }

    private static SharedPreferences store(Context c) {
        return c.getSharedPreferences("settings", Context.MODE_PRIVATE);
    }

    private static int clamp(int v, int lo, int hi) {
        return v < lo ? lo : (v > hi ? hi : v);
    }

    /** Speed in percent. */
    static int speed(Context c) { return clamp(store(c).getInt(SPEED, 100), SPEED_MIN, SPEED_MAX); }

    static int toasters(Context c) { return clamp(store(c).getInt(TOASTERS, 8), 0, COUNT_MAX); }

    static int toast(Context c) { return clamp(store(c).getInt(TOAST, 7), 0, COUNT_MAX); }

    static void set(Context c, String key, int value) {
        store(c).edit().putInt(key, value).apply();
    }
}
