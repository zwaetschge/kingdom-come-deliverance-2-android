package ch.plum.kcd2;

import android.app.Activity;
import android.content.Intent;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.File;
import java.util.Locale;

/** Start screen: locates or imports Kingdom Come: Deliverance II PC data (internal, SD card, SAF folder/ZIP) and launches the game. */
public class Launcher extends Activity {
    private static final int PICK_FOLDER = 1, PICK_PACK = 2, PICK_DRIVER = 3, PICK_EXPORT_LOG = 4;
    static final String PREFS = "kcd2";
    static final String PREF_RES_W = "res_w";
    static final String PREF_PRESET = "preset";
    static final String PREF_FPS = "fps";
    static final String PREF_UPSCALER = "upscaler";
    static final String PREF_TOUCH_MODE = "touch_mode";
    static final String PREF_GYRO_MODE = "gyro_mode";
    static final String PREF_GYRO_SENS = "gyro_sens";

    private static final int[] RES_CHOICES = { 960, 1066, 1280, 1600, 1920, 0 };
    private static final int[] FPS_CHOICES = { 30, 40, 45, 60, 0 };
    private static final float[] GYRO_SENS_CHOICES = { 0.5f, 1.0f, 1.5f, 2.0f };

    private TextView status;
    private ProgressBar bar;
    private Button play, importBtn, packBtn;
    private Button resBtn, presetBtn, fpsBtn, touchBtn, upscalerBtn, gyroBtn, gyroSensBtn;
    private Button clearJitBtn, driverBtn, downloadTurnipBtn, importDrvBtn, removeDrvBtn, copyLogBtn, exportLogBtn;
    private CustomDriverManager customDrivers;
    private android.os.ParcelFileDescriptor packFd;
    private GameImporter importer;
    private final Handler ui = new Handler(Looper.getMainLooper());

    /** Default internal app-specific game directory. */
    static File importDir(Activity a) { return new File(a.getExternalFilesDir(null), "game"); }
    /** Plum Hub / OBB companion directory. */
    static File obbDir(Activity a) { return a.getObbDir(); }

    /**
     * Locates an installed Kingdom Come: Deliverance II folder across primary external files,
     * removable SD cards (getExternalFilesDirs), and OBB directories.
     */
    static File gameDir(Activity a) {
        File[] extDirs = a.getExternalFilesDirs(null);
        if (extDirs != null) {
            for (File root : extDirs) {
                if (root == null) continue;
                File g = new File(root, "game");
                if (GameImporter.installed(g)) return g;
            }
        }
        File[] obbs = a.getObbDirs();
        if (obbs != null) {
            for (File obb : obbs) {
                if (obb != null && GameImporter.installed(obb)) return obb;
            }
        }
        return importDir(a);
    }

    /** Picks the external files volume with the most free space (supports microSD for the ~90 GB install). */
    static File bestImportDir(Activity a) {
        File best = importDir(a);
        long bestFree = GameImporter.freeBytes(best);
        File[] extDirs = a.getExternalFilesDirs(null);
        if (extDirs != null) {
            for (File root : extDirs) {
                if (root == null) continue;
                File cand = new File(root, "game");
                try {
                    long free = GameImporter.freeBytes(cand);
                    if (free > bestFree + (2L << 30)) {
                        best = cand;
                        bestFree = free;
                    }
                } catch (Exception ignored) { }
            }
        }
        return best;
    }

    static File userDir(Activity a) { return new File(a.getExternalFilesDir(null), "user"); }
    static File jitCacheDir(Activity a) { return new File(userDir(a), "jit_cache"); }
    static File shaderCacheDir(Activity a) { return new File(userDir(a), "vkd3d_cache"); }

    @SuppressWarnings("deprecation")
    static File savesDir(Activity a) {
        File[] media = a.getExternalMediaDirs();
        File root = (media != null && media.length > 0 && media[0] != null) ? media[0] : userDir(a);
        File dir = new File(root, "saves");
        dir.mkdirs();
        File nomedia = new File(root, ".nomedia");
        if (!nomedia.exists()) { try { nomedia.createNewFile(); } catch (Exception ignored) { } }
        return dir;
    }

    private int dp(int v) { return (int) TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v, getResources().getDisplayMetrics()); }

    private static long dirSize(File f) {
        if (f == null || !f.exists()) return 0L;
        if (f.isFile()) return f.length();
        File[] list = f.listFiles();
        if (list == null) return 0L;
        long s = 0L;
        for (File c : list) s += dirSize(c);
        return s;
    }

    private static void deleteRecursive(File f) {
        if (f == null || !f.exists()) return;
        File[] list = f.listFiles();
        if (list != null) for (File c : list) deleteRecursive(c);
        f.delete();
    }

    private SharedPreferences prefs() { return getSharedPreferences(PREFS, MODE_PRIVATE); }

    private String resLabel(int w) {
        if (w <= 0) return getString(R.string.res_native);
        if (w == 960) return "540p (960px)";
        if (w == 1066) return "600p (1066px)";
        if (w == 1280) return "720p (1280px)";
        if (w == 1600) return "900p (1600px)";
        if (w == 1920) return "1080p (1920px)";
        return w + "px";
    }

    private String presetLabel(int p) {
        if (p <= 0) return getString(R.string.preset_perf);
        if (p >= 2) return getString(R.string.preset_quality);
        return getString(R.string.preset_balanced);
    }

    private String fpsLabel(int fps) {
        return fps <= 0 ? getString(R.string.fps_uncapped) : (fps + " FPS");
    }

    private String touchLabel(String mode) {
        if ("on".equals(mode)) return getString(R.string.touch_on);
        if ("off".equals(mode)) return getString(R.string.touch_off);
        return getString(R.string.touch_auto);
    }

    private String upscalerLabel(int u) {
        if (u == 1) return getString(R.string.upscaler_sgsr_quality);
        if (u == 2) return getString(R.string.upscaler_sgsr_balanced);
        if (u == 3) return getString(R.string.upscaler_sgsr_perf);
        if (u >= 4) return getString(R.string.upscaler_sgsr_ultra);
        return getString(R.string.upscaler_off);
    }

    private String gyroLabel(String mode) {
        if ("aim".equals(mode)) return getString(R.string.gyro_aim);
        if ("always".equals(mode)) return getString(R.string.gyro_always);
        return getString(R.string.gyro_off);
    }

    private void updateSettingButtons() {
        SharedPreferences sp = prefs();
        int w = sp.getInt(PREF_RES_W, 1280);
        int preset = sp.getInt(PREF_PRESET, 0);
        int fps = sp.getInt(PREF_FPS, 30);
        int upscaler = sp.getInt(PREF_UPSCALER, 0);
        String touch = sp.getString(PREF_TOUCH_MODE, "auto");
        String gyro = sp.getString(PREF_GYRO_MODE, "off");
        float gsens = sp.getFloat(PREF_GYRO_SENS, 1.0f);
        if (resBtn != null) resBtn.setText(getString(R.string.btn_resolution, resLabel(w)));
        if (presetBtn != null) presetBtn.setText(getString(R.string.btn_preset, presetLabel(preset)));
        if (fpsBtn != null) fpsBtn.setText(getString(R.string.btn_fps, fpsLabel(fps)));
        if (touchBtn != null) touchBtn.setText(getString(R.string.btn_touch, touchLabel(touch)));
        if (upscalerBtn != null) upscalerBtn.setText(getString(R.string.btn_upscaler, upscalerLabel(upscaler)));
        if (gyroBtn != null) gyroBtn.setText(getString(R.string.btn_gyro, gyroLabel(gyro)));
        if (gyroSensBtn != null) {
            gyroSensBtn.setText(getString(R.string.btn_gyro_sens, String.format(Locale.ROOT, "%.1fx", gsens)));
            gyroSensBtn.setVisibility("off".equals(gyro) ? View.GONE : View.VISIBLE);
        }
    }

    private void updateJitCacheButton() {
        if (clearJitBtn == null) return;
        long bytes = dirSize(jitCacheDir(this)) + dirSize(shaderCacheDir(this));
        String sz = bytes <= 0L
                ? getString(R.string.status_jit_cache_empty)
                : String.format(Locale.ROOT, "%.1f MB", bytes / (1024.0 * 1024.0));
        clearJitBtn.setText(getString(R.string.btn_clear_jit_cache, sz));
        clearJitBtn.setEnabled(bytes > 0L);
    }

    private void updateDriverControls() {
        if (driverBtn == null || customDrivers == null) return;
        String mode = customDrivers.getMode();
        String modeLabel;
        if ("system".equals(mode)) {
            modeLabel = getString(R.string.drv_mode_system);
        } else if ("turnip".equals(mode)) {
            modeLabel = customDrivers.hasDdTurnip()
                    ? getString(R.string.drv_mode_turnip, customDrivers.getDdTurnipVersion())
                    : getString(R.string.drv_mode_turnip_none);
        } else if ("custom".equals(mode)) {
            modeLabel = customDrivers.hasInstalled()
                    ? getString(R.string.drv_mode_custom, customDrivers.getName())
                    : getString(R.string.drv_mode_custom_none);
        } else {
            modeLabel = getString(R.string.drv_mode_auto);
        }
        driverBtn.setText(getString(R.string.btn_vulkan_driver, modeLabel));
        if (downloadTurnipBtn != null) {
            if (customDrivers.hasDdTurnip()) {
                downloadTurnipBtn.setText(getString(R.string.btn_update_turnip, customDrivers.getDdTurnipVersion()));
            } else {
                downloadTurnipBtn.setText(R.string.btn_download_turnip);
            }
        }
        if (removeDrvBtn != null) {
            boolean has = customDrivers.hasInstalled();
            removeDrvBtn.setVisibility(has ? View.VISIBLE : View.GONE);
            if (has) removeDrvBtn.setText(getString(R.string.btn_remove_driver, customDrivers.getName()));
        }
    }

    private void cycleDriverMode() {
        String[] modes = { "auto", "turnip", "system", "custom" };
        String cur = customDrivers.getMode();
        int idx = 0;
        for (int i = 0; i < modes.length; i++) if (modes[i].equals(cur)) idx = i;
        customDrivers.setMode(modes[(idx + 1) % modes.length]);
        updateDriverControls();
    }

    private void downloadDdTurnip() {
        if (downloadTurnipBtn != null) downloadTurnipBtn.setEnabled(false);
        status.setText(R.string.drv_downloading);
        new Thread(() -> {
            CustomDriverManager.Result r = customDrivers.downloadLatestDdTurnip();
            ui.post(() -> {
                if (downloadTurnipBtn != null) downloadTurnipBtn.setEnabled(true);
                updateDriverControls();
                status.setText(r.message);
            });
        }, "dd-turnip-dl").start();
    }

    private void pickCustomDriver() {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("*/*");
        try {
            startActivityForResult(i, PICK_DRIVER);
        } catch (Exception e) {
            status.setText(getString(R.string.drv_err_read, String.valueOf(e.getMessage())));
        }
    }

    private String buildDiagnosticHeader() {
        String abi = android.os.Build.SUPPORTED_ABIS.length > 0 ? android.os.Build.SUPPORTED_ABIS[0] : "?";
        String ddInfo = customDrivers.hasDdTurnip()
                ? (customDrivers.getDdTurnipName() + " [" + customDrivers.getDdTurnipVersion() + "]")
                : "not downloaded";
        String customInfo = customDrivers.hasInstalled()
                ? (customDrivers.getName() + " (" + customDrivers.getPath() + ")")
                : "none";
        String lastNative = readSmallFile(new File(userDir(this), "vk_driver_last.txt"), "(not started yet)").trim();
        SharedPreferences sp = prefs();
        int w = sp.getInt(PREF_RES_W, 1280);
        int preset = sp.getInt(PREF_PRESET, 0);
        int fps = sp.getInt(PREF_FPS, 30);
        boolean aot = Kcd2Activity.hasBundledAot(this);
        return "=== Kingdom Come: Deliverance II Android Diagnostics ===\n"
                + "App: " + BuildConfig.VERSION_NAME + " (versionCode=" + BuildConfig.VERSION_CODE
                + ", mode=" + (aot ? "AOT + Lazy JIT" : "Lazy JIT") + ")\n"
                + "Device: " + android.os.Build.MANUFACTURER + " " + android.os.Build.MODEL
                + " (Android " + android.os.Build.VERSION.RELEASE + ", SDK " + android.os.Build.VERSION.SDK_INT + ", ABI " + abi + ")\n"
                + "Graphics: res=" + resLabel(w) + ", preset=" + presetLabel(preset) + ", fps=" + fpsLabel(fps)
                + ", gyro=" + sp.getString(PREF_GYRO_MODE, "off")
                + " (" + String.format(Locale.ROOT, "%.1fx", sp.getFloat(PREF_GYRO_SENS, 1.0f)) + ")\n"
                + "Vulkan Driver Config: " + customDrivers.getMode() + " | DD-Turnip: " + ddInfo + " | Custom: " + customInfo + "\n"
                + "Vulkan Driver Last Active: " + lastNative + "\n"
                + "Game Dir: " + gameDir(this).getAbsolutePath() + "\n"
                + "========================================\n";
    }

    private void copyDiagnosticLog() {
        String header = buildDiagnosticHeader();
        String body = LogExporter.readFilteredTail(new File(userDir(this), "runtime.log"), 100);
        android.content.ClipboardManager cm = (android.content.ClipboardManager) getSystemService(CLIPBOARD_SERVICE);
        if (cm != null) {
            cm.setPrimaryClip(android.content.ClipData.newPlainText("KCD2 Android log", header + body));
        }
        status.setText(R.string.status_log_copied);
    }

    private void exportDiagnosticLog() {
        Intent i = LogExporter.createExportIntent("kcd2");
        try {
            startActivityForResult(i, PICK_EXPORT_LOG);
        } catch (Exception e) {
            status.setText(getString(R.string.status_log_export_failed, String.valueOf(e.getMessage())));
        }
    }

    private static String readSmallFile(File f, String fallback) {
        if (!f.isFile()) return fallback;
        try (java.io.FileInputStream in = new java.io.FileInputStream(f)) {
            byte[] buf = new byte[(int) Math.min(f.length(), 2048L)];
            int n = in.read(buf);
            return n > 0 ? new String(buf, 0, n, java.nio.charset.StandardCharsets.UTF_8) : fallback;
        } catch (Exception e) {
            return fallback;
        }
    }

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        if (!isTaskRoot() && Intent.ACTION_MAIN.equals(getIntent().getAction())
                && getIntent().hasCategory(Intent.CATEGORY_LAUNCHER)) {
            finish();
            return;
        }
        importDir(this).mkdirs();
        userDir(this).mkdirs();
        customDrivers = new CustomDriverManager(this, prefs());

        int bgColor = Color.rgb(24, 16, 14);
        LinearLayout col = new LinearLayout(this);
        col.setOrientation(LinearLayout.VERTICAL);
        col.setPadding(dp(28), dp(24), dp(28), dp(24));
        col.setBackgroundColor(bgColor);

        LinearLayout titleCol = new LinearLayout(this);
        titleCol.setOrientation(LinearLayout.VERTICAL);
        titleCol.setPadding(0, 0, 0, dp(12));

        TextView title = new TextView(this);
        title.setText(R.string.app_name);
        title.setTextColor(Color.rgb(218, 174, 92));
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 28);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        titleCol.addView(title);

        TextView sub = new TextView(this);
        sub.setText(getString(Kcd2Activity.hasBundledAot(this) ? R.string.subtitle_aot : R.string.subtitle_lazy, BuildConfig.VERSION_NAME));
        sub.setTextColor(Color.rgb(196, 176, 150));
        titleCol.addView(sub);
        col.addView(titleCol);

        ImageView logo = new ImageView(this);
        logo.setImageResource(R.drawable.plum_productions_logo);
        logo.setAdjustViewBounds(true);
        logo.setScaleType(ImageView.ScaleType.FIT_CENTER);
        logo.setContentDescription(getString(R.string.plum_logo_desc));
        logo.setOnClickListener(v -> {
            try { startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse("https://github.com/zwaetschge"))); } catch (Throwable ignored) { }
        });

        status = new TextView(this);
        status.setTextColor(Color.rgb(240, 232, 220));
        status.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        status.setPadding(0, 0, 0, dp(10));
        col.addView(status);

        bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        bar.setMax(1000);
        bar.setVisibility(View.GONE);
        col.addView(bar, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, dp(14)));

        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setPadding(0, dp(8), 0, 0);
        play = new Button(this);
        play.setText(R.string.btn_play);
        play.setOnClickListener(v -> startGame());
        importBtn = new Button(this);
        importBtn.setText(R.string.btn_import_folder);
        importBtn.setOnClickListener(v -> pickFolder());
        packBtn = new Button(this);
        packBtn.setText(R.string.btn_import_pack);
        packBtn.setOnClickListener(v -> pickPack());
        row.addView(play, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 0.9f));
        row.addView(importBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1.0f));
        row.addView(packBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1.2f));
        col.addView(row);

        LinearLayout gfxRow = new LinearLayout(this);
        gfxRow.setOrientation(LinearLayout.HORIZONTAL);
        LinearLayout.LayoutParams glp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        glp.topMargin = dp(8);
        resBtn = new Button(this);
        resBtn.setOnClickListener(v -> {
            int cur = prefs().getInt(PREF_RES_W, 1280);
            int idx = 1;
            for (int i = 0; i < RES_CHOICES.length; i++) if (RES_CHOICES[i] == cur) idx = i;
            prefs().edit().putInt(PREF_RES_W, RES_CHOICES[(idx + 1) % RES_CHOICES.length]).apply();
            updateSettingButtons();
        });
        presetBtn = new Button(this);
        presetBtn.setOnClickListener(v -> {
            int next = (prefs().getInt(PREF_PRESET, 0) + 1) % 3;
            prefs().edit().putInt(PREF_PRESET, next).apply();
            updateSettingButtons();
        });
        fpsBtn = new Button(this);
        fpsBtn.setOnClickListener(v -> {
            int cur = prefs().getInt(PREF_FPS, 30);
            int idx = 0;
            for (int i = 0; i < FPS_CHOICES.length; i++) if (FPS_CHOICES[i] == cur) idx = i;
            prefs().edit().putInt(PREF_FPS, FPS_CHOICES[(idx + 1) % FPS_CHOICES.length]).apply();
            updateSettingButtons();
        });
        touchBtn = new Button(this);
        touchBtn.setOnClickListener(v -> {
            String cur = prefs().getString(PREF_TOUCH_MODE, "auto");
            String next = "auto".equals(cur) ? "on" : ("on".equals(cur) ? "off" : "auto");
            prefs().edit().putString(PREF_TOUCH_MODE, next).apply();
            updateSettingButtons();
        });
        gfxRow.addView(resBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        gfxRow.addView(presetBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        gfxRow.addView(fpsBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 0.85f));
        gfxRow.addView(touchBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 0.9f));
        col.addView(gfxRow, glp);

        LinearLayout gyroRow = new LinearLayout(this);
        gyroRow.setOrientation(LinearLayout.HORIZONTAL);
        LinearLayout.LayoutParams gylp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        gylp.topMargin = dp(8);
        upscalerBtn = new Button(this);
        upscalerBtn.setOnClickListener(v -> {
            int next = (prefs().getInt(PREF_UPSCALER, 0) + 1) % 5;
            prefs().edit().putInt(PREF_UPSCALER, next).apply();
            updateSettingButtons();
        });
        gyroBtn = new Button(this);
        gyroBtn.setOnClickListener(v -> {
            String cur = prefs().getString(PREF_GYRO_MODE, "off");
            String next = "off".equals(cur) ? "aim" : ("aim".equals(cur) ? "always" : "off");
            prefs().edit().putString(PREF_GYRO_MODE, next).apply();
            updateSettingButtons();
        });
        gyroSensBtn = new Button(this);
        gyroSensBtn.setOnClickListener(v -> {
            float cur = prefs().getFloat(PREF_GYRO_SENS, 1.0f);
            int idx = 1;
            for (int i = 0; i < GYRO_SENS_CHOICES.length; i++) {
                if (Math.abs(GYRO_SENS_CHOICES[i] - cur) < 0.05f) idx = i;
            }
            prefs().edit().putFloat(PREF_GYRO_SENS, GYRO_SENS_CHOICES[(idx + 1) % GYRO_SENS_CHOICES.length]).apply();
            updateSettingButtons();
        });
        gyroRow.addView(upscalerBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1.35f));
        gyroRow.addView(gyroBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1.0f));
        gyroRow.addView(gyroSensBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 0.7f));
        col.addView(gyroRow, gylp);
        updateSettingButtons();

        LinearLayout drvRow = new LinearLayout(this);
        drvRow.setOrientation(LinearLayout.HORIZONTAL);
        LinearLayout.LayoutParams dlp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        dlp.topMargin = dp(8);
        driverBtn = new Button(this);
        driverBtn.setOnClickListener(v -> cycleDriverMode());
        downloadTurnipBtn = new Button(this);
        downloadTurnipBtn.setOnClickListener(v -> downloadDdTurnip());
        importDrvBtn = new Button(this);
        importDrvBtn.setText(R.string.btn_import_driver);
        importDrvBtn.setOnClickListener(v -> pickCustomDriver());
        removeDrvBtn = new Button(this);
        removeDrvBtn.setOnClickListener(v -> {
            customDrivers.remove();
            updateDriverControls();
            status.setText(R.string.drv_removed);
        });
        drvRow.addView(driverBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1.15f));
        drvRow.addView(downloadTurnipBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1.0f));
        drvRow.addView(importDrvBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 0.95f));
        drvRow.addView(removeDrvBtn, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 0.8f));
        col.addView(drvRow, dlp);
        updateDriverControls();

        LinearLayout utilRow = new LinearLayout(this);
        utilRow.setOrientation(LinearLayout.HORIZONTAL);
        LinearLayout.LayoutParams ulp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        ulp.topMargin = dp(8);
        clearJitBtn = new Button(this);
        clearJitBtn.setOnClickListener(v -> {
            deleteRecursive(jitCacheDir(this));
            deleteRecursive(shaderCacheDir(this));
            updateJitCacheButton();
            status.setText(R.string.status_jit_cache_cleared);
        });
        utilRow.addView(clearJitBtn, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        updateJitCacheButton();

        copyLogBtn = new Button(this);
        copyLogBtn.setText(R.string.btn_copy_log);
        copyLogBtn.setOnClickListener(v -> copyDiagnosticLog());
        LinearLayout.LayoutParams clp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        clp.leftMargin = dp(8);
        utilRow.addView(copyLogBtn, clp);

        exportLogBtn = new Button(this);
        exportLogBtn.setText(R.string.btn_export_log);
        exportLogBtn.setOnClickListener(v -> exportDiagnosticLog());
        LinearLayout.LayoutParams elp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        elp.leftMargin = dp(8);
        utilRow.addView(exportLogBtn, elp);
        col.addView(utilRow, ulp);

        TextView help = new TextView(this);
        help.setTextColor(Color.rgb(184, 166, 144));
        help.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        help.setPadding(0, dp(14), 0, 0);
        help.setText(getString(R.string.help_text,
                importDir(this).getAbsolutePath(),
                obbDir(this) != null ? obbDir(this).getAbsolutePath() : "Android/obb/ch.plum.kcd2",
                savesDir(this).getAbsolutePath(),
                userDir(this).getAbsolutePath()));

        boolean wideLandscape = getResources().getConfiguration().screenWidthDp >= 680;
        View rootView;
        if (wideLandscape) {
            col.addView(help);
            LinearLayout split = new LinearLayout(this);
            split.setOrientation(LinearLayout.HORIZONTAL);
            split.setBackgroundColor(bgColor);
            split.setPadding(dp(20), dp(16), dp(20), dp(16));
            col.setPadding(0, 0, dp(16), 0);
            split.addView(col, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

            LinearLayout sideBrand = new LinearLayout(this);
            sideBrand.setOrientation(LinearLayout.VERTICAL);
            sideBrand.setGravity(Gravity.CENTER);
            LinearLayout.LayoutParams blp = new LinearLayout.LayoutParams(dp(236), dp(204));
            sideBrand.addView(logo, blp);
            LinearLayout.LayoutParams slp = new LinearLayout.LayoutParams(dp(248), ViewGroup.LayoutParams.MATCH_PARENT);
            slp.gravity = Gravity.CENTER_VERTICAL;
            split.addView(sideBrand, slp);
            rootView = split;
        } else {
            LinearLayout.LayoutParams logoLp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, dp(188));
            logoLp.gravity = Gravity.CENTER_HORIZONTAL;
            logoLp.topMargin = dp(16);
            col.addView(logo, logoLp);
            col.addView(help);
            rootView = col;
        }

        ScrollView sv = new ScrollView(this);
        sv.setFillViewport(true);
        sv.setBackgroundColor(bgColor);
        sv.addView(rootView);
        setContentView(sv);
        refresh();
    }

    @Override protected void onResume() {
        super.onResume();
        updateSettingButtons();
        updateJitCacheButton();
        updateDriverControls();
        if (play != null && importer == null) refresh();
        File fb = new File(userDir(this), ".vk_fallback_notice");
        if (fb.isFile()) {
            fb.delete();
            if (status != null) status.setText(R.string.drv_fallback_notice);
        }
    }

    private void refresh() {
        File gd = gameDir(this);
        boolean ok = GameImporter.installed(gd);
        File pack = ok ? null : GameImporter.findPack(obbDir(this), GameImporter.HUB_FALLBACK);
        if (pack != null && importer == null) { unpack(pack, pack::delete); return; }
        play.setEnabled(ok);
        if (ok) {
            String src;
            if (gd.equals(importDir(this))) src = getString(R.string.status_source_imported);
            else if (obbDir(this) != null && gd.equals(obbDir(this))) src = getString(R.string.status_source_hub);
            else src = getString(R.string.status_source_sdcard);
            status.setText(getString(R.string.status_data_found, src));
        } else {
            status.setText(R.string.status_no_data);
        }
    }

    private void unpack(File pack, Runnable afterwards) {
        play.setEnabled(false);
        importBtn.setEnabled(false);
        packBtn.setEnabled(false);
        bar.setVisibility(View.VISIBLE);
        importer = new GameImporter(this, bestImportDir(this), (file, done, total, bps) -> ui.post(() -> {
            bar.setProgress(total > 0 ? (int) (done * 1000 / total) : 0);
            String rate = bps > 0 ? String.format(Locale.ROOT, " (%.0f MB/s)", bps / 1e6) : "";
            status.setText(getString(R.string.progress_extracting, file, done / 1e9, total / 1e9, rate));
        }));
        final GameImporter imp = importer;
        final android.os.ParcelFileDescriptor pfd = packFd;
        new Thread(() -> {
            GameImporter.Result r;
            if (pfd != null) {
                try (java.io.FileInputStream fis = new java.io.FileInputStream(pfd.getFileDescriptor())) {
                    r = imp.extractPack(fis.getChannel(), afterwards);
                } catch (Exception e) {
                    r = new GameImporter.Result(false, getString(R.string.imp_extract_failed, String.valueOf(e.getMessage())));
                }
            } else {
                r = imp.extractPack(pack, afterwards);
            }
            final GameImporter.Result res = r;
            ui.post(() -> {
                importer = null;
                if (packFd != null) { try { packFd.close(); } catch (Exception ignored) { } packFd = null; }
                bar.setVisibility(View.GONE);
                importBtn.setEnabled(true);
                packBtn.setEnabled(true);
                boolean ok = GameImporter.installed(gameDir(this));
                play.setEnabled(ok);
                status.setText(ok ? getString(R.string.status_ready_to_play, res.message) : res.message);
            });
        }, "unpack").start();
    }

    private void startGame() {
        startActivity(new Intent(this, Kcd2Activity.class));
    }

    private void pickPack() {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("*/*");
        i.putExtra(Intent.EXTRA_MIME_TYPES, new String[] { "application/zip", "application/x-zip-compressed", "application/octet-stream" });
        startActivityForResult(i, PICK_PACK);
    }

    private void pickFolder() {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        startActivityForResult(i, PICK_FOLDER);
    }

    @Override protected void onActivityResult(int req, int res, Intent data) {
        super.onActivityResult(req, res, data);
        if (req == PICK_EXPORT_LOG) {
            if (res != RESULT_OK || data == null || data.getData() == null) return;
            final Uri dst = data.getData();
            final String hdr = buildDiagnosticHeader();
            final File udir = userDir(this);
            status.setText(R.string.status_log_exporting);
            new Thread(() -> {
                try {
                    String content = LogExporter.buildFullExport(hdr, udir, "runtime.log");
                    long n = LogExporter.writeToUri(getContentResolver(), dst, content);
                    ui.post(() -> status.setText(getString(R.string.status_log_exported, Math.max(1L, (n + 1023L) / 1024L))));
                } catch (Exception e) {
                    ui.post(() -> status.setText(getString(R.string.status_log_export_failed, String.valueOf(e.getMessage()))));
                }
            }, "log-export").start();
            return;
        }
        if (req == PICK_DRIVER) {
            if (res != RESULT_OK || data == null || data.getData() == null) return;
            final Uri drvUri = data.getData();
            status.setText(R.string.drv_importing);
            new Thread(() -> {
                CustomDriverManager.Result r = customDrivers.importUri(drvUri);
                ui.post(() -> {
                    updateDriverControls();
                    status.setText(r.message);
                });
            }, "drv-import").start();
            return;
        }
        if (req == PICK_PACK && res == RESULT_OK && data != null && data.getData() != null) {
            Uri doc = data.getData();
            try {
                packFd = getContentResolver().openFileDescriptor(doc, "r");
                if (packFd == null) { status.setText(R.string.status_pack_unreadable); return; }
                unpack(null, null);
            } catch (Exception e) {
                status.setText(getString(R.string.status_pack_unreadable_err, String.valueOf(e.getMessage())));
            }
            return;
        }
        if (req != PICK_FOLDER || res != RESULT_OK || data == null || data.getData() == null) return;
        Uri tree = data.getData();
        play.setEnabled(false);
        importBtn.setEnabled(false);
        packBtn.setEnabled(false);
        bar.setVisibility(View.VISIBLE);
        importer = new GameImporter(this, bestImportDir(this), (file, done, total, bps) -> ui.post(() -> {
            bar.setProgress(total > 0 ? (int) (done * 1000 / total) : 0);
            String rate = bps > 0 ? String.format(Locale.ROOT, " (%.0f MB/s)", bps / 1e6) : "";
            status.setText(getString(R.string.progress_copying, file, done / 1e9, total / 1e9, rate));
        }));
        new Thread(() -> {
            GameImporter.Result r = importer.importTree(tree);
            ui.post(() -> {
                importer = null;
                bar.setVisibility(View.GONE);
                importBtn.setEnabled(true);
                packBtn.setEnabled(true);
                refresh();
                if (!r.ok || !GameImporter.installed(gameDir(this))) status.setText(r.message);
                else status.setText(getString(R.string.status_ready_to_play, r.message));
            });
        }, "import").start();
    }
}
