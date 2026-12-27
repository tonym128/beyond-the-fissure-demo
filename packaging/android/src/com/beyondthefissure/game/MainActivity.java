package com.beyondthefissure.game;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.SharedPreferences;
import android.os.Build;
import android.os.Bundle;
import android.view.KeyEvent;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;

public final class MainActivity extends Activity implements Game.Listener {
    static final int PROLOGUE = 16001, STAGE_1 = 16002, ENDING = 16008;
    private Game game;
    private SharedPreferences saved;

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        if (Build.VERSION.SDK_INT >= 28)
            getWindow().getAttributes().layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        saved = getPreferences(MODE_PRIVATE);
        game = new Game(this, this);
        setContentView(game);
        game.requestFocus();
        int part = saved.getInt("part", PROLOGUE);
        if (part < STAGE_1 || part >= ENDING) { game.begin(PROLOGUE); return; }
        AlertDialog ask = new AlertDialog.Builder(this).setTitle("Beyond the Fissure").setCancelable(false)
            .setPositiveButton("Continue from stage " + (part - PROLOGUE), (d, w) -> game.begin(part))
            .setNegativeButton("From the beginning", (d, w) -> game.begin(PROLOGUE)).create();
        ask.setOnShowListener(d -> ask.getButton(AlertDialog.BUTTON_POSITIVE).requestFocus());   // what a controller's button picks
        ask.setOnKeyListener((d, code, e) -> {   // not every Android lets a controller's button press what is highlighted
            if (Game.key(code) != Game.ACTION) return false;
            if (e.getAction() == KeyEvent.ACTION_DOWN && e.getRepeatCount() == 0) {
                Button other = ask.getButton(AlertDialog.BUTTON_NEGATIVE);
                (other.isFocused() ? other : ask.getButton(AlertDialog.BUTTON_POSITIVE)).performClick();
            }
            return true;
        });
        ask.show();
    }

    @Override public void part(int part) { if (part >= STAGE_1) saved.edit().putInt("part", part).apply(); }

    @Override public void finished() { saved.edit().remove("part").apply(); finish(); }

    @Override protected void onResume() { super.onResume(); game.wake(); }
    @Override protected void onPause() { game.sleep(); super.onPause(); }

    @Override public void onWindowFocusChanged(boolean focus) {
        super.onWindowFocusChanged(focus);
        if (focus) game.setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
            | View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
    }
}
