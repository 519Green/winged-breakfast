package com.wingedbreakfast.screensaver;

import android.app.Activity;
import android.graphics.Color;
import android.os.Bundle;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.TextView;

/** Three sliders over a live preview. Values are saved as they change. */
public final class SettingsActivity extends Activity {

    private FlockView preview;

    private int dp(float v) {
        return Math.round(TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v, getResources().getDisplayMetrics()));
    }

    private TextView text(String s, float sizeSp, int color) {
        TextView t = new TextView(this);
        t.setText(s);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, sizeSp);
        t.setTextColor(color);
        return t;
    }

    /** Adds a labelled slider. The stored value is min + step * progress. */
    private SeekBar addSlider(LinearLayout panel, final int titleRes, final String key, final int min,
                              final int step, int max, int value, final String suffix, final boolean rebuild) {
        final TextView label = text("", 20, Color.WHITE);
        label.setPadding(0, dp(18), 0, dp(4));
        final SeekBar bar = new SeekBar(this);
        bar.setMax((max - min) / step);
        bar.setProgress((value - min) / step);
        bar.setKeyProgressIncrement(1);
        bar.setFocusable(true);
        final Runnable show = new Runnable() {
            @Override public void run() {
                label.setText(getString(titleRes) + ": " + (min + step * bar.getProgress()) + suffix);
            }
        };
        show.run();
        bar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar b, int progress, boolean fromUser) {
                Prefs.set(SettingsActivity.this, key, min + step * progress);
                show.run();
                if (rebuild) preview.rebuild();
            }
            @Override public void onStartTrackingTouch(SeekBar b) { }
            @Override public void onStopTrackingTouch(SeekBar b) { }
        });
        panel.addView(label);
        panel.addView(bar, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        return bar;
    }

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(Color.BLACK);
        preview = new FlockView(this);
        root.addView(preview, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        LinearLayout panel = new LinearLayout(this);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setBackgroundColor(0xD9101114);
        panel.setPadding(dp(28), dp(24), dp(28), dp(28));
        panel.addView(text(getString(R.string.settings_title), 26, Color.WHITE));

        SeekBar first = addSlider(panel, R.string.speed, Prefs.SPEED, Prefs.SPEED_MIN, Prefs.SPEED_STEP,
                Prefs.SPEED_MAX, Prefs.speed(this), "%", false);
        addSlider(panel, R.string.toasters, Prefs.TOASTERS, 0, 1, Prefs.COUNT_MAX, Prefs.toasters(this), "", true);
        addSlider(panel, R.string.toast, Prefs.TOAST, 0, 1, Prefs.COUNT_MAX, Prefs.toast(this), "", true);

        TextView hint = text(getString(R.string.hint), 14, 0xFFAEB4C0);
        hint.setPadding(0, dp(22), 0, 0);
        panel.addView(hint);

        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(dp(420), ViewGroup.LayoutParams.WRAP_CONTENT,
                Gravity.START | Gravity.CENTER_VERTICAL);
        lp.leftMargin = dp(48);
        root.addView(panel, lp);
        setContentView(root);
        first.requestFocus();
    }
}
