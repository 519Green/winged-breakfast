package com.wingedbreakfast.screensaver;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
import android.view.View;

import java.util.ArrayList;
import java.util.Collections;
import java.util.Comparator;
import java.util.Random;

/** Draws the winged toasters and toast. Used by both the screensaver and the settings preview. */
final class FlockView extends View {

    /** One piece of artwork and its anchor: the same point on the body in every wingbeat frame. */
    private static final class Sprite {
        final Bitmap bitmap;
        final float ax, ay;

        Sprite(Context c, int resId, float ax, float ay) {
            BitmapFactory.Options o = new BitmapFactory.Options();
            o.inScaled = false;
            bitmap = BitmapFactory.decodeResource(c.getResources(), resId, o);
            this.ax = ax;
            this.ay = ay;
        }
    }

    private static final class Flyer {
        boolean toaster, placed;
        float x, y, z, speed, phase, period, wobble;
        Sprite slice;
    }

    // Frame the on-screen proportions are based on, and the factor that brings the
    // wingbeat frames to the same scale as the toast.
    private static final float SRC_W = 2310f, SRC_H = 1728f, FLAP_SCALE = 0.77f;
    // Flight direction on screen (y down): the way the toasters face in the artwork.
    private static final float DIR_X = -0.94f, DIR_Y = 0.34f;
    private static final float[] SIZES = { 0.85f, 0.97f, 1.1f };

    private final Sprite[] flap, toast;
    private final ArrayList<Flyer> flyers = new ArrayList<Flyer>();
    private final Random rnd = new Random();
    private final Paint paint = new Paint(Paint.FILTER_BITMAP_FLAG);
    private final RectF dest = new RectF();
    private float s = 1f, clock;
    private long lastNanos;

    FlockView(Context c) {
        super(c);
        flap = new Sprite[] {
            new Sprite(c, R.drawable.flap_01, 163, 398), new Sprite(c, R.drawable.flap_02, 239, 345),
            new Sprite(c, R.drawable.flap_03, 319, 231), new Sprite(c, R.drawable.flap_04, 307, 190),
            new Sprite(c, R.drawable.flap_05, 280, 191), new Sprite(c, R.drawable.flap_06, 289, 191),
            new Sprite(c, R.drawable.flap_07, 262, 313), new Sprite(c, R.drawable.flap_08, 185, 380),
        };
        toast = new Sprite[] {
            new Sprite(c, R.drawable.toast_1268_16, 118.8f, 89.1f), new Sprite(c, R.drawable.toast_1698_217, 119.8f, 89.2f),
            new Sprite(c, R.drawable.toast_781_453, 120.6f, 90.4f), new Sprite(c, R.drawable.toast_1958_510, 119.1f, 90.4f),
            new Sprite(c, R.drawable.toast_1428_1354, 119.5f, 90.3f),
        };
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldW, int oldH) {
        super.onSizeChanged(w, h, oldW, oldH);
        rebuild();
    }

    /** Recreate the flock from the current settings. */
    void rebuild() {
        int w = getWidth(), h = getHeight();
        flyers.clear();
        if (w <= 0 || h <= 0) return;
        s = Math.max(w / SRC_W, h / SRC_H);
        int nToasters = Prefs.toasters(getContext()), nToast = Prefs.toast(getContext());
        for (int i = 0; i < nToasters; i++) flyers.add(make(true));
        for (int i = 0; i < nToast; i++) flyers.add(make(false));
        Collections.sort(flyers, new Comparator<Flyer>() {
            @Override public int compare(Flyer a, Flyer b) { return Float.compare(a.z, b.z); }
        });
        for (Flyer f : flyers) place(f, true);
        lastNanos = 0;
        invalidate();
    }

    private Flyer make(boolean toaster) {
        Flyer f = new Flyer();
        f.toaster = toaster;
        f.z = SIZES[rnd.nextInt(SIZES.length)];
        f.speed = (95 + rnd.nextFloat() * 50) * f.z;
        f.phase = rnd.nextFloat();
        f.period = 0.6f + rnd.nextFloat() * 0.2f;
        f.wobble = rnd.nextFloat() * 6.283f;
        if (!toaster) f.slice = toast[rnd.nextInt(toast.length)];
        return f;
    }

    private float margin(Flyer f) { return 330 * s * f.z; }

    private boolean tooClose(Flyer f) {
        float min = 300 * s;
        for (Flyer o : flyers) {
            if (o == f || !o.placed) continue;
            float dx = o.x - f.x, dy = o.y - f.y;
            if (dx * dx + dy * dy < min * min) return true;
        }
        return false;
    }

    private void place(Flyer f, boolean anywhere) {
        int w = getWidth(), h = getHeight();
        float m = margin(f);
        for (int tries = 0; tries < 25; tries++) {
            if (anywhere) {
                f.x = rnd.nextFloat() * (w + 2 * m) - m;
                f.y = rnd.nextFloat() * (h + 2 * m) - m;
            } else {
                float wTop = w * Math.abs(DIR_Y), wRight = h * Math.abs(DIR_X);
                if (rnd.nextFloat() * (wTop + wRight) < wTop) { f.x = rnd.nextFloat() * w + m; f.y = -m; }
                else { f.x = w + m; f.y = rnd.nextFloat() * h - m; }
            }
            if (!tooClose(f)) break;
        }
        f.placed = true;
    }

    private void drawSprite(Canvas c, Sprite sp, float x, float y, float scale, float alpha) {
        if (alpha <= 0.004f) return;
        float left = x - sp.ax * scale, top = y - sp.ay * scale;
        dest.set(left, top, left + sp.bitmap.getWidth() * scale, top + sp.bitmap.getHeight() * scale);
        paint.setAlpha(Math.round(Math.min(1f, alpha) * 255));
        c.drawBitmap(sp.bitmap, null, dest, paint);
    }

    @Override
    protected void onDraw(Canvas c) {
        long now = System.nanoTime();
        float dt = lastNanos == 0 ? 0f : Math.min(0.05f, (now - lastNanos) / 1e9f);
        lastNanos = now;
        clock += dt;

        c.drawColor(Color.BLACK);
        int h = getHeight();
        float speed = Prefs.speed(getContext()) / 100f;

        for (Flyer f : flyers) {
            float v = f.speed * s * speed;
            f.x += DIR_X * v * dt;
            f.y += DIR_Y * v * dt;
            f.phase = (f.phase + dt / f.period) % 1f;
            float m = margin(f);
            if (f.x < -m || f.y > h + m) place(f, false);

            float scale = s * f.z;
            if (f.toaster) {
                // Step through the eight frames. Each is held, then blended briefly into the next.
                float pos = f.phase * flap.length;
                int i = ((int) pos) % flap.length, j = (i + 1) % flap.length;
                float t = Math.max(0f, (pos - (float) Math.floor(pos) - 0.55f) / 0.45f);
                float fs = scale * FLAP_SCALE;
                // The body lifts as the wings come down and sinks as they rise.
                float y = f.y + (float) Math.cos(f.phase * Math.PI * 2) * 7 * scale;
                if (t < 0.5f) {
                    drawSprite(c, flap[i], f.x, y, fs, 1f);
                    drawSprite(c, flap[j], f.x, y, fs, t * 2);
                } else {
                    drawSprite(c, flap[i], f.x, y, fs, (1 - t) * 2);
                    drawSprite(c, flap[j], f.x, y, fs, 1f);
                }
            } else {
                float bob = (float) Math.sin(clock * 1.3 + f.wobble) * 5 * scale;
                drawSprite(c, f.slice, f.x, f.y + bob, scale, 1f);
            }
        }
        postInvalidateOnAnimation();
    }
}
