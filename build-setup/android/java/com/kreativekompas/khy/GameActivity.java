package com.kreativekompas.khy;

import android.content.Context;
import android.content.pm.ActivityInfo;
import android.content.pm.PackageManager;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.drawable.ColorDrawable;
import android.os.Build;
import android.os.Bundle;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.FrameLayout;

import org.libsdl.app.SDLActivity;

/**
 * Runs one game. Every game is its own shared library (lib<game>.so, built
 * by khy_add_game) with the engine and SDL linked in statically, and its
 * ordinary main() is the entry point. Which game: the "game" extra from
 * LauncherActivity, else the khy.game meta-data in the manifest.
 *
 * Optional extras: "env", a String[] of NAME=value environment variables set before the
 * game's library loads (the benchmark's KHY_BENCHMARK=..., a demo's
 * autopilot switch), "args", the String[] main() gets after argv[0], and
 * "label", the name shown on the right edge (else the app's name), so a
 * screenshot says which demo it was.
 */
public class GameActivity extends SDLActivity {
    public static final String EXTRA_GAME = "game";
    public static final String EXTRA_ENV = "env";
    public static final String EXTRA_ARGS = "args";
    public static final String EXTRA_LABEL = "label";
    private static final String TAG_GAME = "khy.game";

    private String game() {
        String fromIntent = getIntent() != null ? getIntent().getStringExtra(EXTRA_GAME) : null;
        if (fromIntent != null && !fromIntent.isEmpty()) {
            return fromIntent;
        }
        try {
            ActivityInfo info = getPackageManager().getActivityInfo(getComponentName(), PackageManager.GET_META_DATA);
            if (info.metaData != null) {
                String fromManifest = info.metaData.getString(TAG_GAME);
                if (fromManifest != null) {
                    return fromManifest;
                }
            }
        } catch (PackageManager.NameNotFoundException e) {
            // Cannot happen for our own activity; fall through.
        }
        return "main";
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        // Before super.onCreate(), which loads the library: SDL reads the
        // process environment once, when it starts.
        String[] env = getIntent() != null ? getIntent().getStringArrayExtra(EXTRA_ENV) : null;
        if (env != null) {
            for (String pair : env) {
                int eq = pair.indexOf('=');
                if (eq <= 0) {
                    continue;
                }
                try {
                    Os.setenv(pair.substring(0, eq), pair.substring(eq + 1), true);
                } catch (ErrnoException e) {
                    Log.w("khy", "could not set " + pair + ": " + e.getMessage());
                }
            }
        }
        // The app's own folder on shared storage (/sdcard/Android/data/<package>/files): Android makes it only when the app
        // asks for it once, and the engine writes its benchmark and scenario reports there (Application.cpp "benchmark: could
        // not write ..." on proof APKs: nothing had asked, so the folder was never there).
        if (getExternalFilesDir(null) == null) {
            Log.w("khy", "no external files folder (shared storage not available): benchmark reports stay unwritten");
        }
        super.onCreate(savedInstanceState);
        // Behind the game black, not the theme's white: what shows for a frame while the keyboard opens or the
        // screen turns (G412, phone n111: a white band at the top with the keyboard up).
        getWindow().setBackgroundDrawable(new ColorDrawable(Color.BLACK));
        darkSystemBars();
        addLabel();
        // TalkBack reads the game's menus (KhyAccessibility, docs/ACCESSIBILITY.md "Android").
        KhyAccessibility.install(mSurface);
    }

    // G424 (phone n114: with the keyboard up a white band covers the top, the keyboard app's status bar background): the
    // status and navigation bars black and dark-themed, and the status bar hidden again whenever the insets change (the
    // keyboard opening brings it back on some phones). A band the keyboard app paints in its own window stays its own:
    // no app can repaint another app's window. KHY_DARK_BARS=0 in the "env" extra leaves the bars alone (the before).
    @SuppressWarnings("deprecation") // the bar colours (deprecated at API 35, still drawn below it) and the API 28-29 flags
    private void darkSystemBars() {
        String off = System.getenv("KHY_DARK_BARS");
        if ("0".equals(off)) {
            return;
        }
        Window w = getWindow();
        w.addFlags(WindowManager.LayoutParams.FLAG_DRAWS_SYSTEM_BAR_BACKGROUNDS);
        w.setStatusBarColor(Color.BLACK);
        w.setNavigationBarColor(Color.BLACK);
        final View decor = w.getDecorView();
        if (Build.VERSION.SDK_INT >= 30) {
            final WindowInsetsController c = w.getInsetsController();
            if (c != null) {
                c.setSystemBarsAppearance(0, WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS
                        | WindowInsetsController.APPEARANCE_LIGHT_NAVIGATION_BARS);
                c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                c.hide(WindowInsets.Type.statusBars());
            }
            decor.setOnApplyWindowInsetsListener(new View.OnApplyWindowInsetsListener() {
                @Override
                public WindowInsets onApplyWindowInsets(View v, WindowInsets insets) {
                    if (c != null && insets.isVisible(WindowInsets.Type.statusBars())) {
                        c.hide(WindowInsets.Type.statusBars());
                    }
                    return v.onApplyWindowInsets(insets);
                }
            });
        } else {
            decor.setOnSystemUiVisibilityChangeListener(new View.OnSystemUiVisibilityChangeListener() {
                @Override
                public void onSystemUiVisibilityChange(int visibility) {
                    if ((visibility & View.SYSTEM_UI_FLAG_FULLSCREEN) == 0) {
                        decor.setSystemUiVisibility(decor.getSystemUiVisibility() | View.SYSTEM_UI_FLAG_FULLSCREEN
                                | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
                    }
                }
            });
        }
    }

    // A small name tag over the game (an Android view, so it's in the phone's
    // screenshots but not in the benchmark's own), standing on its side against
    // the right edge, half way down. Each corner and edge band is some game's HUD:
    // at the bottom left the engine's build line covered it (G430a, APK
    // 355c830fe6), at the top right Chaos Buddies' house score (G462, 521b9f99a);
    // the games' HUDs keep the middle of the right edge for the scene (KD's minimap
    // stops short of it, buttons sit lower). Thin (9 sp, 1 dp padding) so it stays
    // in the strip the HUD leaves at the screen's side.
    private void addLabel() {
        String label = getIntent() != null ? getIntent().getStringExtra(EXTRA_LABEL) : null;
        if (label == null || label.isEmpty()) {
            label = getApplicationInfo().loadLabel(getPackageManager()).toString();
        }
        // Drawn turned by the tag itself (EdgeTag), laid out at its turned size: phone9 (ec22a9043) found a TextView
        // turned with setRotation and slid out with setTranslationX at the right place in the view tree, but never on
        // screen (its unturned box lay past the screen's edge).
        EdgeTag tag = new EdgeTag(this, label, TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_SP, 9,
                getResources().getDisplayMetrics()), (int) (getResources().getDisplayMetrics().density + 0.5f));
        tag.setContentDescription(label); // what uiautomator finds
        FrameLayout.LayoutParams where = new FrameLayout.LayoutParams(FrameLayout.LayoutParams.WRAP_CONTENT,
                FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.CENTER_VERTICAL | Gravity.END);
        addContentView(tag, where);
    }

    // The name tag: its text on a dark band, read from the bottom up. Its size is the turned size (as thick as a
    // line of text, as long as the text), so its box is what it draws and nothing is turned or moved after layout.
    private static final class EdgeTag extends View {
        private final String mText;
        private final Paint mPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final int mPad;

        EdgeTag(Context context, String text, float textPx, int pad) {
            super(context);
            mText = text;
            mPad = pad;
            mPaint.setTextSize(textPx);
            mPaint.setColor(Color.argb(230, 255, 255, 255));
            setBackgroundColor(Color.argb(140, 0, 0, 0));
        }

        @Override
        protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
            Paint.FontMetrics m = mPaint.getFontMetrics();
            int thick = (int) Math.ceil(m.descent - m.ascent) + 2 * mPad;
            int along = (int) Math.ceil(mPaint.measureText(mText)) + 8 * mPad;
            setMeasuredDimension(resolveSize(thick, widthMeasureSpec), resolveSize(along, heightMeasureSpec));
        }

        @Override
        protected void onDraw(Canvas canvas) {
            super.onDraw(canvas);
            Paint.FontMetrics m = mPaint.getFontMetrics();
            canvas.save();
            // Turn a quarter to the left about the bottom left corner: x along the text now runs up the view.
            canvas.translate(0.0f, getHeight());
            canvas.rotate(-90.0f);
            canvas.drawText(mText, 4 * mPad, mPad - m.ascent, mPaint);
            canvas.restore();
        }
    }

    @Override
    protected String[] getArguments() {
        String[] args = getIntent() != null ? getIntent().getStringArrayExtra(EXTRA_ARGS) : null;
        return args != null ? args : new String[0];
    }

    @Override
    protected String[] getLibraries() {
        // SDL is inside the game's library, so that is the only one.
        return new String[] { game() };
    }

    @Override
    protected String getMainFunction() {
        return "main";
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        // The game's process ends with it: a second game (or the same one
        // again) then starts in a fresh process with fresh static state.
        if (isFinishing()) {
            System.exit(0);
        }
    }
}
