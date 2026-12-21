package com.wingedbreakfast.screensaver;

import android.service.dreams.DreamService;

/** The system screensaver ("Daydream") entry point. */
public final class ToasterDream extends DreamService {
    @Override
    public void onAttachedToWindow() {
        super.onAttachedToWindow();
        setInteractive(false);     // any remote button wakes the TV
        setFullscreen(true);
        setContentView(new FlockView(this));
    }
}
