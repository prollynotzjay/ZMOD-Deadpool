package com.zmod.deadpool;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.content.res.ColorStateList;
import android.database.Cursor;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Bundle;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.nio.channels.FileChannel;
import java.util.Locale;
import java.util.concurrent.atomic.AtomicBoolean;

/**
 * Launcher: pick the Deadpool ISO, install it, then play.
 * Works with touch or a gamepad (D-pad / stick to move, Cross / A to press).
 */
public class LauncherActivity extends Activity {
    private static final int REQ_PICK_ISO = 1001;

    private static final int BLACK = 0xFF0A0A0A;
    private static final int RED = 0xFFC8102E;
    private static final int RED_HOT = 0xFFE3122F;
    private static final int DARK_RED = 0xFF4A050E;
    private static final int WHITE = 0xFFFFFFFF;
    private static final int GRAY = 0xFF9A9A9A;
    private static final int YELLOW = 0xFFFFD400;
    private static final int GREEN = 0xFF4CD964;

    private Typeface condensed;

    private Button selectBtn;
    private Button installBtn;
    private Button playBtn;
    private Button bootBtn;
    private TextView bootText;
    private boolean booting;
    private TextView isoText;
    private TextView statusText;
    private TextView gameStateText;
    private TextView engineText;
    private ProgressBar progress;

    private Uri isoUri;
    private boolean installing;
    private boolean installed;
    private String xexNote = "";
    private boolean engineChecked;
    private boolean engineReady;
    private String engineInfo = "";
    private final AtomicBoolean cancel = new AtomicBoolean(false);

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        condensed = Typeface.create("sans-serif-condensed", Typeface.BOLD_ITALIC);
        setContentView(buildUi());
        updateUi();
        refreshInstallState();
        refreshEngineState();
    }

    @Override
    protected void onResume() {
        super.onResume();
        showPlayCrash();
    }

    /** If Play crashed, its crash report (engine_boot.cpp) is in engine-work/crash.txt: show it once. */
    private void showPlayCrash() {
        final File base = getExternalFilesDir(null);
        if (base == null || bootText == null) return;
        final File work = new File(base, "engine-work");
        final File crash = new File(work, "crash.txt");
        if (!crash.isFile()) return;
        String report;
        try {
            report = new String(java.nio.file.Files.readAllBytes(crash.toPath()), "UTF-8");
        } catch (java.io.IOException e) {
            report = String.valueOf(e.getMessage());
        }
        final File last = new File(work, "crash-last.txt");
        last.delete();
        crash.renameTo(last);
        bootText.setTextColor(RED);
        bootText.setText("THE GAME CRASHED (saved as engine-work/crash-last.txt, log: engine-work/game.log):\n"
            + report);
    }

    /** Loads the native engine library and runs its device checks, off the UI thread. */
    private void refreshEngineState() {
        new Thread(() -> {
            boolean ok = false;
            String info;
            try {
                ok = Engine.load();
                info = ok ? Engine.nativeInfo() : Engine.loadError();
            } catch (UnsatisfiedLinkError | RuntimeException e) {
                ok = false;
                info = String.valueOf(e.getMessage());
            }
            final boolean ready = ok;
            final String text = info == null ? "" : (info.endsWith("\n") ? info : info + "\n");
            runOnUiThread(() -> {
                engineChecked = true;
                engineReady = ready;
                engineInfo = text;
                updateUi();
            });
        }, "engine-check").start();
    }

    @Override
    protected void onDestroy() {
        cancel.set(true);
        super.onDestroy();
    }

    // ---------------------------------------------------------------- UI

    private int dp(int v) {
        return Math.round(v * getResources().getDisplayMetrics().density);
    }

    private TextView text(String s, int sp, int color, boolean bold) {
        TextView t = new TextView(this);
        t.setText(s);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, sp);
        t.setTextColor(color);
        t.setTypeface(bold ? condensed : Typeface.create("sans-serif-condensed", Typeface.NORMAL));
        return t;
    }

    private Button button(String label) {
        Button b = new Button(this);
        b.setText(label);
        b.setAllCaps(true);
        b.setTypeface(condensed);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 18);
        b.setStateListAnimator(null);
        b.setFocusable(true);
        b.setPadding(dp(16), dp(10), dp(16), dp(10));
        b.setOnFocusChangeListener((v, hasFocus) -> styleButton((Button) v));
        return b;
    }

    private void styleButton(Button b) {
        boolean enabled = b.isEnabled();
        GradientDrawable g = new GradientDrawable();
        g.setColor(enabled ? (b.isFocused() ? RED_HOT : RED) : 0xFF2A2A2A);
        g.setStroke(dp(3), b.isFocused() ? YELLOW : (enabled ? WHITE : 0xFF555555));
        b.setBackground(g);
        b.setTextColor(enabled ? WHITE : 0xFF777777);
    }

    private LinearLayout.LayoutParams fullWidth(int topMarginDp) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(topMarginDp);
        return lp;
    }

    private View buildUi() {
        FrameLayout root = new FrameLayout(this);
        root.addView(new ComicBackground(this), new FrameLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(true);
        root.addView(scroll, new FrameLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(dp(32), dp(20), dp(32), dp(20));
        scroll.addView(row, new FrameLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        // ---- left: title block
        LinearLayout left = new LinearLayout(this);
        left.setOrientation(LinearLayout.VERTICAL);
        left.setGravity(Gravity.CENTER_VERTICAL);
        row.addView(left, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        TextView brand = text("ZMOD", 16, GRAY, true);
        brand.setLetterSpacing(0.35f);
        left.addView(brand);

        TextView title = text("DEADPOOL", 56, RED, true);
        title.setShadowLayer(0.1f, dp(4), dp(4), WHITE);
        left.addView(title);

        left.addView(text("ANDROID PORT  //  XBOX 360 VERSION", 14, WHITE, true));

        engineText = text("", 13, YELLOW, false);
        LinearLayout.LayoutParams ep = fullWidth(18);
        left.addView(engineText, ep);

        // ---- right: install card
        LinearLayout card = new LinearLayout(this);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setPadding(dp(18), dp(16), dp(18), dp(16));
        GradientDrawable cardBg = new GradientDrawable();
        cardBg.setColor(0xE6000000);
        cardBg.setStroke(dp(2), WHITE);
        card.setBackground(cardBg);
        LinearLayout.LayoutParams cp = new LinearLayout.LayoutParams(
            0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        cp.leftMargin = dp(24);
        row.addView(card, cp);

        selectBtn = button("1  Browse for ISO");
        selectBtn.setOnClickListener(v -> pickIso());
        card.addView(selectBtn, fullWidth(0));

        isoText = text("No ISO selected", 13, GRAY, false);
        card.addView(isoText, fullWidth(6));

        installBtn = button("2  Install game");
        installBtn.setOnClickListener(v -> onInstallClicked());
        card.addView(installBtn, fullWidth(14));

        progress = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        progress.setMax(1000);
        progress.setProgressTintList(ColorStateList.valueOf(RED));
        progress.setVisibility(View.GONE);
        card.addView(progress, fullWidth(8));

        statusText = text("", 13, WHITE, false);
        card.addView(statusText, fullWidth(6));

        playBtn = button("3  Play");
        playBtn.setOnClickListener(v -> startActivity(new Intent(this, MainActivity.class)
            .putExtra(MainActivity.EXTRA_GAME, engineInfo.contains("Game code: included"))));
        card.addView(playBtn, fullWidth(14));

        gameStateText = text("", 13, GRAY, false);
        card.addView(gameStateText, fullWidth(6));

        bootBtn = button("4  Runtime boot test");
        bootBtn.setOnClickListener(v -> onBootTestClicked());
        card.addView(bootBtn, fullWidth(14));

        bootText = text("", 12, GRAY, false);
        card.addView(bootText, fullWidth(6));

        selectBtn.requestFocus();
        return root;
    }

    private void updateUi() {
        selectBtn.setEnabled(!installing);
        installBtn.setEnabled(installing || isoUri != null);
        installBtn.setText(installing ? "CANCEL INSTALL"
            : (installed ? "2  INSTALL AGAIN" : "2  INSTALL GAME"));
        playBtn.setEnabled(installed && !installing);
        bootBtn.setEnabled(installed && !installing && !booting && engineReady);
        final boolean game = engineInfo.contains("Game code: included");
        bootBtn.setText(booting ? "4  RUNNING..." : (game ? "4  GAME BOOT TEST" : "4  RUNTIME BOOT TEST"));
        progress.setVisibility(installing ? View.VISIBLE : View.GONE);

        if (installed) {
            gameStateText.setTextColor(GREEN);
            gameStateText.setText("GAME FILES: INSTALLED" + (xexNote.isEmpty() ? "" : "\n" + xexNote));
        } else {
            gameStateText.setTextColor(GRAY);
            gameStateText.setText("GAME FILES: NOT INSTALLED");
        }

        if (!engineChecked) {
            engineText.setTextColor(GRAY);
            engineText.setText("ENGINE: CHECKING...");
        } else if (engineReady) {
            engineText.setTextColor(GREEN);
            engineText.setText("ENGINE: READY\n" + engineInfo + (engineInfo.contains("Game code: included")
                ? "PLAY starts the game (graphics test)." : "PLAY opens the test screen for now."));
        } else {
            engineText.setTextColor(YELLOW);
            engineText.setText("ENGINE: NOT LOADED\n" + engineInfo);
        }

        styleButton(selectBtn);
        styleButton(installBtn);
        styleButton(playBtn);
        styleButton(bootBtn);
    }

    private void setStatus(String s) {
        statusText.setText(s);
    }

    // ------------------------------------------------------------ actions

    /** M2: starts the SDK runtime without graphics and loads the installed default.xex; shows the report. */
    private void onBootTestClicked() {
        final File game = installDir();
        final File base = getExternalFilesDir(null);
        if (game == null || base == null) {
            return;
        }
        booting = true;
        bootText.setTextColor(YELLOW);
        bootText.setText(engineInfo.contains("Game code: included")
            ? "Running the game for 30 seconds..." : "Booting the runtime...");
        updateUi();
        final File work = new File(base, "engine-work");
        new Thread(() -> {
            String report;
            try {
                report = Engine.nativeBoot(game.getAbsolutePath(), work.getAbsolutePath());
            } catch (UnsatisfiedLinkError | RuntimeException e) {
                report = "FAIL: " + e;
            }
            final String text = report == null ? "" : report;
            runOnUiThread(() -> {
                booting = false;
                bootText.setTextColor(text.contains("BOOT TEST: PASS") ? GREEN
                    : (text.contains("ENDED EARLY") ? YELLOW : RED));
                bootText.setText(text);
                updateUi();
            });
        }, "engine-boot").start();
    }

    private File installDir() {
        File base = getExternalFilesDir(null);
        return base == null ? null : new File(base, "deadpool-extract");
    }

    private void pickIso() {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("*/*");
        startActivityForResult(i, REQ_PICK_ISO);
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode != REQ_PICK_ISO || resultCode != RESULT_OK
                || data == null || data.getData() == null) {
            return;
        }
        isoUri = data.getData();

        String name = "selected file";
        long size = -1;
        try (Cursor c = getContentResolver().query(isoUri, null, null, null, null)) {
            if (c != null && c.moveToFirst()) {
                int ni = c.getColumnIndex(OpenableColumns.DISPLAY_NAME);
                int si = c.getColumnIndex(OpenableColumns.SIZE);
                if (ni >= 0 && !c.isNull(ni)) {
                    name = c.getString(ni);
                }
                if (si >= 0 && !c.isNull(si)) {
                    size = c.getLong(si);
                }
            }
        } catch (RuntimeException ignored) {
            // The name and size are only for display.
        }

        StringBuilder sb = new StringBuilder(name);
        if (size > 0) {
            sb.append(String.format(Locale.US, "  (%.2f GB)", size / (1024.0 * 1024.0 * 1024.0)));
        }
        if (!name.toLowerCase(Locale.US).endsWith(".iso")) {
            sb.append("\nThis is not named .iso; the installer will still try it.");
        }
        isoText.setText(sb.toString());
        setStatus("");
        updateUi();
    }

    private void onInstallClicked() {
        if (installing) {
            cancel.set(true);
            setStatus("Cancelling...");
            return;
        }
        if (isoUri == null) {
            return;
        }
        final File dest = installDir();
        if (dest == null) {
            setStatus("Storage is not available on this device.");
            return;
        }
        final Uri uri = isoUri;
        installing = true;
        cancel.set(false);
        progress.setProgress(0);
        setStatus("Reading the ISO...");
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        updateUi();
        new Thread(() -> runInstall(uri, dest), "iso-install").start();
    }

    private void runInstall(final Uri uri, final File dest) {
        String error = null;
        boolean cancelled = false;
        try (ParcelFileDescriptor pfd = getContentResolver().openFileDescriptor(uri, "r")) {
            if (pfd == null) {
                throw new IOException("Could not open the ISO file");
            }
            try (FileInputStream in = new FileInputStream(pfd.getFileDescriptor());
                 FileChannel ch = in.getChannel()) {
                IsoInstaller.install(ch, dest, (done, total, file) -> runOnUiThread(() -> {
                    progress.setProgress((int) (done * 1000L / Math.max(1L, total)));
                    setStatus(String.format(Locale.US, "%d%%   %d / %d MB\n%s",
                        done * 100L / Math.max(1L, total),
                        done / (1024 * 1024), total / (1024 * 1024), file));
                }), cancel);
            }
        } catch (IsoInstaller.CancelledException e) {
            cancelled = true;
        } catch (IOException | RuntimeException e) {
            error = e.getMessage() != null ? e.getMessage() : e.toString();
        }

        final boolean ok = IsoInstaller.isInstalled(dest);
        final String note = ok && error == null && !cancelled ? checkXex(dest) : "";
        final String err = error;
        final boolean wasCancelled = cancelled;
        runOnUiThread(() -> {
            installing = false;
            getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            installed = ok;
            xexNote = note;
            if (err != null) {
                setStatus("INSTALL FAILED: " + err);
            } else if (wasCancelled) {
                setStatus("Install cancelled. Install again to continue; finished files are kept.");
            } else {
                setStatus("Install complete.");
            }
            updateUi();
        });
    }

    private String checkXex(File dest) {
        try {
            String hash = IsoInstaller.sha256(new File(dest, "default.xex"));
            return hash.equals(IsoInstaller.SUPPORTED_XEX_SHA256)
                ? "default.xex: supported version"
                : "default.xex: a different version than this port supports";
        } catch (IOException e) {
            return "default.xex: could not be checked";
        }
    }

    private void refreshInstallState() {
        final File dest = installDir();
        new Thread(() -> {
            final boolean ok = dest != null && IsoInstaller.isInstalled(dest);
            final String note = ok ? checkXex(dest) : "";
            runOnUiThread(() -> {
                if (!installing) {
                    installed = ok;
                    xexNote = note;
                    updateUi();
                }
            });
        }, "install-check").start();
    }

    // --------------------------------------------------------- background

    /** Red-and-black comic look: halftone dots and a diagonal slash. */
    static final class ComicBackground extends View {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path path = new Path();

        ComicBackground(Context context) {
            super(context);
        }

        private void polygon(Canvas canvas, int color, float... xy) {
            path.reset();
            path.moveTo(xy[0], xy[1]);
            for (int i = 2; i < xy.length; i += 2) {
                path.lineTo(xy[i], xy[i + 1]);
            }
            path.close();
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(color);
            canvas.drawPath(path, paint);
        }

        @Override
        protected void onDraw(Canvas canvas) {
            final float w = getWidth();
            final float h = getHeight();
            final float d = getResources().getDisplayMetrics().density;
            canvas.drawColor(BLACK);

            // Halftone dots, large in the bottom-left corner and fading out.
            final float gap = 14f * d;
            final float maxDist = (float) Math.hypot(w * 0.6f, h);
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(0xFF2B0A10);
            int rowIndex = 0;
            for (float y = 0; y < h + gap; y += gap, rowIndex++) {
                float shift = (rowIndex % 2 == 0) ? 0f : gap / 2f;
                for (float x = shift; x < w * 0.6f; x += gap) {
                    float dist = (float) Math.hypot(x, h - y);
                    float r = gap * 0.45f * (1f - dist / maxDist);
                    if (r > 0.8f) {
                        canvas.drawCircle(x, y, r, paint);
                    }
                }
            }

            // Diagonal slash behind the install card.
            polygon(canvas, DARK_RED, w * 0.60f, 0, w, 0, w, h, w * 0.36f, h);
            polygon(canvas, RED, w * 0.56f, 0, w * 0.60f, 0, w * 0.36f, h, w * 0.32f, h);

            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(2f * d);
            paint.setColor(WHITE);
            canvas.drawLine(w * 0.545f, 0, w * 0.305f, h, paint);
        }
    }
}
