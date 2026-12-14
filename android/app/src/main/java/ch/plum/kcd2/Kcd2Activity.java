package ch.plum.kcd2;

import android.content.SharedPreferences;
import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener;
import android.hardware.SensorManager;
import android.os.Build;
import android.os.Bundle;
import android.util.DisplayMetrics;
import android.util.Log;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.RelativeLayout;

import org.libsdl.app.SDLActivity;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.util.Locale;

/**
 * Runs Kingdom Come: Deliverance II (CryEngine, Win64, Direct3D 12):
 * SDL3 hosts the Vulkan surface, input and audio; vkd3d-proton translates Direct3D 12
 * to Vulkan; libmain.so hosts the Win64 runtime, Clean-Room Cranelift ARM64 JIT
 * (or Self-Build AOT bundle), and FMOD Studio WASAPI audio bridge.
 */
public class Kcd2Activity extends SDLActivity implements SensorEventListener {
    private static final float GYRO_DEADZONE_RAD_S = 0.03f;
    private static final float GYRO_BASE_GAIN = 0.14f;
    private SensorManager sensorMgr;
    private Sensor gyroSensor;
    private String gyroMode = "off";
    private float gyroSens = 1.0f;
    private long lastGyroNs = 0L;
    private volatile boolean hwLtHeld = false;
    private PadView padView;
    @Override protected String[] getLibraries() {
        return new String[] { "SDL3", "vkd3d-proton-d3d12core", "vkd3d-proton-d3d12", "main" };
    }

    static boolean hasBundledAot(android.content.Context ctx) {
        try {
            String[] list = ctx.getAssets().list("aot");
            if (list != null) {
                for (String f : list) {
                    if (f != null && f.endsWith(".bin")) return true;
                }
            }
        } catch (Throwable ignored) { }
        return false;
    }

    static void seedBundledAotCache(android.content.Context ctx, File cacheDir) {
        if (ctx == null || cacheDir == null) return;
        try {
            String[] list = ctx.getAssets().list("aot");
            if (list == null || list.length == 0) return;
            if (!cacheDir.exists()) cacheDir.mkdirs();
            byte[] buf = new byte[262144];
            for (String name : list) {
                if (name == null || !name.endsWith(".bin")) continue;
                File out = new File(cacheDir, name);
                long assetLen = -1;
                try (android.content.res.AssetFileDescriptor afd = ctx.getAssets().openFd("aot/" + name)) {
                    assetLen = afd.getLength();
                } catch (Throwable ignored) { }
                if (out.exists() && assetLen > 0 && out.length() >= assetLen) continue;
                File tmp = new File(cacheDir, name + ".tmp");
                try (InputStream is = ctx.getAssets().open("aot/" + name);
                     FileOutputStream fos = new FileOutputStream(tmp)) {
                    int n;
                    while ((n = is.read(buf)) > 0) fos.write(buf, 0, n);
                }
                if (out.exists()) out.delete();
                if (tmp.renameTo(out)) {
                    Log.i("KCD2Android", "Seeded bundled ARM64 AOT bundle: " + out.getName() + " (" + (out.length() >> 20) + " MiB)");
                }
            }
        } catch (Throwable t) {
            Log.w("KCD2Android", "seedBundledAotCache failed: " + t);
        }
    }

    @Override protected String[] getArguments() {
        File udir = Launcher.userDir(this);
        seedBundledAotCache(this, new File(udir, "jit_cache"));
        return new String[] {
            Launcher.gameDir(this).getAbsolutePath(),
            udir.getAbsolutePath()
        };
    }

    static native void nativeSetPad(int buttons, int lt, int rt, int lx, int ly, int rx, int ry);
    static native void nativeTap(float x, float y);
    static native void nativeLook(float dx, float dy);

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        try { startService(new android.content.Intent(this, GameTaskService.class)); } catch (Throwable ignored) { }
        if (mSurface == null) return;
        SharedPreferences prefs = getSharedPreferences(Launcher.PREFS, MODE_PRIVATE);

        String touchMode = prefs.getString(Launcher.PREF_TOUCH_MODE, "auto");
        if (mLayout != null && !"off".equals(touchMode)) {
            padView = new PadView(this, "on".equals(touchMode));
            mLayout.addView(padView, new RelativeLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        }

        gyroMode = prefs.getString(Launcher.PREF_GYRO_MODE, "off");
        gyroSens = prefs.getFloat(Launcher.PREF_GYRO_SENS, 1.0f);
        if (!"off".equals(gyroMode)) {
            sensorMgr = (SensorManager) getSystemService(SENSOR_SERVICE);
            if (sensorMgr != null) gyroSensor = sensorMgr.getDefaultSensor(Sensor.TYPE_GYROSCOPE);
        }

        File savesDir = Launcher.savesDir(this);
        nativeSetenv("W64_SAVEDIR", savesDir.getAbsolutePath());

        Locale sysLoc = Locale.getDefault();
        String langCode = (sysLoc != null && sysLoc.getLanguage() != null)
                ? sysLoc.getLanguage().toLowerCase(Locale.ROOT) : "en";
        String ctryCode = (sysLoc != null && sysLoc.getCountry() != null)
                ? sysLoc.getCountry().toUpperCase(Locale.ROOT) : "";
        String bcp47 = ctryCode.isEmpty() ? langCode : (langCode + "-" + ctryCode);
        if ("zh".equals(langCode)) {
            String script = (Build.VERSION.SDK_INT >= 21 && sysLoc != null) ? sysLoc.getScript() : "";
            boolean trad = "TW".equals(ctryCode) || "HK".equals(ctryCode) || "MO".equals(ctryCode)
                    || "Hant".equalsIgnoreCase(script);
            bcp47 = trad ? "zh-TW" : "zh-CN";
        }
        nativeSetenv("W64_LANG", langCode);
        nativeSetenv("W64_LOCALE", bcp47);

        CustomDriverManager drvMgr = new CustomDriverManager(this, prefs);
        String drvMode = drvMgr.getMode();
        nativeSetenv("HP_VK_DRIVER", drvMode);
        nativeSetenv("HP_CACHE_DIR", getCacheDir().getAbsolutePath());
        nativeSetenv("HP_VK_SDK_INT", String.valueOf(android.os.Build.VERSION.SDK_INT));
        if (drvMgr.hasDdTurnip()) {
            nativeSetenv("HP_VK_TURNIP_DIR", drvMgr.getDdTurnipDir());
            nativeSetenv("HP_VK_TURNIP_LIB", drvMgr.getDdTurnipLib());
            nativeSetenv("HP_VK_TURNIP_NAME", drvMgr.getDdTurnipName());
            nativeSetenv("HP_VK_TURNIP_MIN_API", String.valueOf(drvMgr.getDdTurnipMinApi()));
        } else {
            nativeSetenv("HP_VK_TURNIP_DIR", "");
            nativeSetenv("HP_VK_TURNIP_LIB", "");
            nativeSetenv("HP_VK_TURNIP_NAME", "");
            nativeSetenv("HP_VK_TURNIP_MIN_API", "30");
        }
        if ("custom".equals(drvMode) && drvMgr.hasInstalled()) {
            nativeSetenv("HP_VK_DRIVER_DIR", drvMgr.getDir());
            nativeSetenv("HP_VK_DRIVER_LIB", drvMgr.getLib());
            nativeSetenv("HP_VK_DRIVER_NAME", drvMgr.getName());
            nativeSetenv("HP_VK_DRIVER_MIN_API", String.valueOf(drvMgr.getMinApi()));
        } else {
            nativeSetenv("HP_VK_DRIVER_DIR", "");
            nativeSetenv("HP_VK_DRIVER_LIB", "");
            nativeSetenv("HP_VK_DRIVER_NAME", "");
            nativeSetenv("HP_VK_DRIVER_MIN_API", "29");
        }

        int preset = prefs.getInt(Launcher.PREF_PRESET, 0);
        int fps = prefs.getInt(Launcher.PREF_FPS, 30);
        int upscaler = prefs.getInt(Launcher.PREF_UPSCALER, 0);
        nativeSetenv("KCD2_PRESET", String.valueOf(preset));
        nativeSetenv("KCD2_FPS", String.valueOf(fps));
        nativeSetenv("KCD2_UPSCALER", String.valueOf(upscaler));
        if (fps > 0) {
            /* Keep 60 Hz for 30 FPS (clean 2:1 cadence, lower display power). For 40/45/60 FPS,
             * request the panel's highest refresh rate (e.g. 120 Hz on Odin 3) so 40 FPS locks to
             * an exact 3:1 25.0 ms cadence and 40-59 FPS gameplay never suffers a 60 Hz FIFO cliff
             * down to 30 FPS. */
            float targetHz = (fps <= 30) ? 60f : 120f;
            try {
                if (Build.VERSION.SDK_INT >= 23) {
                    android.view.Display disp = getWindowManager().getDefaultDisplay();
                    android.view.Display.Mode[] modes = disp != null ? disp.getSupportedModes() : null;
                    if (modes != null && modes.length > 0) {
                        float maxHz = 60f;
                        for (android.view.Display.Mode m : modes) {
                            if (m.getRefreshRate() > maxHz) maxHz = m.getRefreshRate();
                        }
                        targetHz = (fps <= 30) ? 60f : maxHz;
                    }
                }
                WindowManager.LayoutParams lp = getWindow().getAttributes();
                lp.preferredRefreshRate = targetHz;
                getWindow().setAttributes(lp);
            } catch (Throwable ignored) { }
            if (Build.VERSION.SDK_INT >= 30 && mSurface != null) {
                try {
                    Surface sf = mSurface.getHolder().getSurface();
                    if (sf != null && sf.isValid()) {
                        sf.setFrameRate(targetHz, Surface.FRAME_RATE_COMPATIBILITY_DEFAULT);
                    }
                } catch (Throwable ignored) { }
            }
        }

        int maxW = prefs.getInt(Launcher.PREF_RES_W, 1280);
        if (maxW > 0) {
            DisplayMetrics dm = new DisplayMetrics();
            getWindowManager().getDefaultDisplay().getRealMetrics(dm);
            int w = Math.max(dm.widthPixels, dm.heightPixels);
            int h = Math.min(dm.widthPixels, dm.heightPixels);
            if (w > maxW) {
                int sw = maxW;
                int sh = Math.max(256, Math.round((float) h * maxW / w / 16f) * 16);
                Log.i("KCD2Android", "render surface " + sw + "x" + sh + " (display " + w + "x" + h + ")");
                mSurface.setLayoutParams(new RelativeLayout.LayoutParams(
                        ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
                mSurface.getHolder().setFixedSize(sw, sh);
                nativeSetenv("W64_RENDER_SIZE", sw + "x" + sh);
            }
        }
    }

    @Override protected void onResume() {
        super.onResume();
        lastGyroNs = 0L;
        if (sensorMgr != null && gyroSensor != null && !"off".equals(gyroMode)) {
            sensorMgr.registerListener(this, gyroSensor, SensorManager.SENSOR_DELAY_GAME);
        }
    }

    @Override protected void onPause() {
        if (sensorMgr != null) sensorMgr.unregisterListener(this);
        lastGyroNs = 0L;
        super.onPause();
    }

    @Override public boolean dispatchGenericMotionEvent(MotionEvent ev) {
        if (ev != null && (ev.getSource() & android.view.InputDevice.SOURCE_JOYSTICK) != 0) {
            float lt = Math.max(ev.getAxisValue(MotionEvent.AXIS_LTRIGGER), ev.getAxisValue(MotionEvent.AXIS_BRAKE));
            hwLtHeld = lt > 0.25f;
        }
        return super.dispatchGenericMotionEvent(ev);
    }

    @Override public boolean dispatchKeyEvent(KeyEvent ev) {
        if (ev != null && ev.getKeyCode() == KeyEvent.KEYCODE_BUTTON_L2) {
            hwLtHeld = ev.getAction() == KeyEvent.ACTION_DOWN;
        }
        return super.dispatchKeyEvent(ev);
    }

    @Override public void onAccuracyChanged(Sensor sensor, int accuracy) { }

    @Override public void onSensorChanged(SensorEvent ev) {
        if (ev == null || ev.sensor == null || ev.sensor.getType() != Sensor.TYPE_GYROSCOPE) return;
        if ("off".equals(gyroMode)) return;
        if ("aim".equals(gyroMode) && !hwLtHeld && (padView == null || !padView.isLtHeld())) {
            lastGyroNs = ev.timestamp;
            return;
        }
        long ts = ev.timestamp;
        if (lastGyroNs == 0L) { lastGyroNs = ts; return; }
        float dt = (ts - lastGyroNs) * 1e-9f;
        lastGyroNs = ts;
        if (dt <= 0f || dt > 0.1f) return;

        int rot = Surface.ROTATION_90;
        try {
            if (getDisplay() != null) rot = getDisplay().getRotation();
            else rot = getWindowManager().getDefaultDisplay().getRotation();
        } catch (Throwable ignored) { }

        float gx = ev.values[0];
        float gy = ev.values[1];
        float gz = ev.values[2];
        float yawRate;
        float pitchRate;
        if (rot == Surface.ROTATION_270) {
            yawRate = -gx;
            pitchRate = gy;
        } else {
            yawRate = gx;
            pitchRate = -gy;
        }
        yawRate += (rot == Surface.ROTATION_270 ? -gz : gz) * 0.35f;
        if (Math.abs(yawRate) < GYRO_DEADZONE_RAD_S) yawRate = 0f;
        if (Math.abs(pitchRate) < GYRO_DEADZONE_RAD_S) pitchRate = 0f;
        if (yawRate == 0f && pitchRate == 0f) return;

        float scale = GYRO_BASE_GAIN * gyroSens * dt;
        nativeLook(-yawRate * scale, pitchRate * scale);
    }

    @Override protected void onDestroy() {
        if (sensorMgr != null) sensorMgr.unregisterListener(this);
        super.onDestroy();
        /* Dedicated :game process terminates cleanly so re-launch never needs Force Stop. */
        android.os.Process.killProcess(android.os.Process.myPid());
    }
}
