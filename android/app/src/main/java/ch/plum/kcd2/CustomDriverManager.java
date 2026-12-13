package ch.plum.kcd2;

import android.content.ContentResolver;
import android.content.Context;
import android.content.SharedPreferences;
import android.database.Cursor;
import android.net.Uri;
import android.provider.OpenableColumns;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.regex.Matcher;
import java.util.regex.Pattern;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/**
 * Manages on-demand Droid-Deck/Drivers (DD-Turnip-Emu + .sha256) downloads into
 * files/drivers/dd-turnip-<ver>/ (preserving meta.json, NOTICE, LICENSES/) AND
 * user-supplied custom Vulkan drivers (Adrenotools .zip or arm64-v8a .so via SAF)
 * in files/drivers/custom/. Never bundles Turnip .so binaries inside jniLibs/.
 */
final class CustomDriverManager {
    static final String PREF_DRIVER = "vk_driver";
    static final String PREF_NAME = "vk_custom_name";
    static final String PREF_LIB  = "vk_custom_lib";
    static final String PREF_DIR  = "vk_custom_dir";
    static final String PREF_MIN_API = "vk_custom_min_api";

    static final String PREF_DD_VER  = "vk_dd_ver";
    static final String PREF_DD_NAME = "vk_dd_name";
    static final String PREF_DD_DIR  = "vk_dd_dir";
    static final String PREF_DD_LIB  = "vk_dd_lib";
    static final String PREF_DD_MIN_API = "vk_dd_min_api";

    private static final String DD_API_LATEST =
            "https://api.github.com/repos/Droid-Deck/Drivers/releases/latest";
    private static final String DD_FALLBACK_VER = "v1.5.0";
    private static final String DD_FALLBACK_ZIP =
            "https://github.com/Droid-Deck/Drivers/releases/download/DD-Turnip-v1.5.0/DD-Turnip-Emu-v1.5.0.zip";
    private static final String DD_FALLBACK_SHA =
            "https://github.com/Droid-Deck/Drivers/releases/download/DD-Turnip-v1.5.0/DD-Turnip-Emu-v1.5.0.zip.sha256";
    private static final long MAX_IMPORT_BYTES = 64L * 1024L * 1024L;

    static final class Result {
        final boolean ok;
        final String name;
        final String path;
        final String message;
        Result(boolean ok, String name, String path, String message) {
            this.ok = ok;
            this.name = name;
            this.path = path;
            this.message = message;
        }
    }

    private final Context ctx;
    private final SharedPreferences prefs;

    CustomDriverManager(Context ctx, SharedPreferences prefs) {
        this.ctx = ctx;
        this.prefs = prefs;
    }

    File driversRoot() { return new File(ctx.getFilesDir(), "drivers"); }
    File customDir()   { return new File(driversRoot(), "custom"); }

    String getMode() { return prefs.getString(PREF_DRIVER, "auto"); }
    void setMode(String mode) { prefs.edit().putString(PREF_DRIVER, mode).apply(); }

    /* ---- On-Demand DD-Turnip-Emu state ---- */
    boolean hasDdTurnip() {
        String lib = prefs.getString(PREF_DD_LIB, "");
        String dir = prefs.getString(PREF_DD_DIR, "");
        return !lib.isEmpty() && !dir.isEmpty() && new File(dir, lib).isFile();
    }

    String getDdTurnipVersion() { return hasDdTurnip() ? prefs.getString(PREF_DD_VER, "") : ""; }
    String getDdTurnipName()    { return hasDdTurnip() ? prefs.getString(PREF_DD_NAME, "DD-Turnip-Emu") : ""; }
    String getDdTurnipDir()     { return hasDdTurnip() ? prefs.getString(PREF_DD_DIR, "") : ""; }
    String getDdTurnipLib()     { return hasDdTurnip() ? prefs.getString(PREF_DD_LIB, "") : ""; }
    int    getDdTurnipMinApi()  { return hasDdTurnip() ? prefs.getInt(PREF_DD_MIN_API, 30) : 30; }

    /* ---- User Custom SAF driver state ---- */
    boolean hasInstalled() {
        String lib = prefs.getString(PREF_LIB, "");
        String dir = prefs.getString(PREF_DIR, "");
        return !lib.isEmpty() && !dir.isEmpty() && new File(dir, lib).isFile();
    }

    String getName() {
        if (!hasInstalled()) return "";
        String n = prefs.getString(PREF_NAME, "");
        return !n.isEmpty() ? n : prefs.getString(PREF_LIB, "");
    }

    String getDir()    { return hasInstalled() ? prefs.getString(PREF_DIR, "") : ""; }
    String getLib()    { return hasInstalled() ? prefs.getString(PREF_LIB, "") : ""; }
    int    getMinApi() { return hasInstalled() ? prefs.getInt(PREF_MIN_API, 29) : 29; }
    String getPath()   { return hasInstalled() ? new File(getDir(), getLib()).getAbsolutePath() : ""; }

    void remove() {
        deleteRecursive(customDir());
        SharedPreferences.Editor ed = prefs.edit()
                .remove(PREF_NAME).remove(PREF_LIB).remove(PREF_DIR).remove(PREF_MIN_API);
        if ("custom".equals(getMode())) ed.putString(PREF_DRIVER, "auto");
        ed.apply();
    }

    /**
     * Fetches the latest DD-Turnip-Emu-v*.zip + .sha256 from Droid-Deck/Drivers (with pinned
     * fallback URL if GitHub API is rate-limited), verifies SHA-256, and extracts into
     * files/drivers/dd-turnip-<ver>/ preserving meta.json, NOTICE, and LICENSES/.
     */
    Result downloadLatestDdTurnip() {
        File tmpZip = new File(ctx.getCacheDir(), "dd_turnip_dl.zip.tmp");
        File stageDir = new File(ctx.getFilesDir(), "dd_turnip_staging");
        try {
            String zipUrl = DD_FALLBACK_ZIP;
            String shaUrl = DD_FALLBACK_SHA;
            String ver = DD_FALLBACK_VER;
            try {
                String json = httpGetText(DD_API_LATEST, 12000);
                JSONObject rel = new JSONObject(json);
                String tag = rel.optString("tag_name", "");
                JSONArray assets = rel.optJSONArray("assets");
                String foundZip = null, foundSha = null, foundName = null;
                if (assets != null) {
                    for (int i = 0; i < assets.length(); i++) {
                        JSONObject a = assets.getJSONObject(i);
                        String an = a.optString("name", "");
                        String au = a.optString("browser_download_url", "");
                        if (an.startsWith("DD-Turnip-Emu-") && an.endsWith(".zip")) {
                            foundZip = au; foundName = an;
                        } else if (an.startsWith("DD-Turnip-Emu-") && an.endsWith(".zip.sha256")) {
                            foundSha = au;
                        }
                    }
                }
                if (foundZip != null && !foundZip.isEmpty()) {
                    zipUrl = foundZip;
                    shaUrl = (foundSha != null && !foundSha.isEmpty()) ? foundSha : (foundZip + ".sha256");
                    Matcher m = Pattern.compile("(v[0-9]+\\.[0-9]+\\.[0-9]+[^.]*)").matcher(foundName != null ? foundName : tag);
                    if (m.find()) ver = m.group(1);
                    else if (!tag.isEmpty()) ver = tag.replace("DD-Turnip-", "");
                }
            } catch (Exception ignored) {
                /* Fall back cleanly to pinned known-good DD-Turnip-Emu release URL on API rate limits. */
            }

            String expectedSha = null;
            try {
                String shaText = httpGetText(shaUrl, 12000).trim();
                Matcher hm = Pattern.compile("([0-9a-fA-F]{64})").matcher(shaText);
                if (hm.find()) expectedSha = hm.group(1).toLowerCase(Locale.ROOT);
            } catch (Exception ignored) { }

            String actualSha = httpDownloadFileWithSha256(zipUrl, tmpZip, 45000);
            if (expectedSha != null && !expectedSha.equalsIgnoreCase(actualSha)) {
                return new Result(false, "", "", ctx.getString(R.string.drv_sha_mismatch));
            }

            deleteRecursive(stageDir);
            if (!stageDir.mkdirs()) {
                return new Result(false, "", "", ctx.getString(R.string.drv_download_failed, "mkdir staging"));
            }

            ExtractedMeta meta = extractDriverZip(tmpZip, stageDir, true);
            if (meta.error != null) {
                return new Result(false, "", "", meta.error);
            }

            String safeVer = ver.replaceAll("[^A-Za-z0-9._\\-]", "_");
            File dstDir = new File(driversRoot(), "dd-turnip-" + safeVer);
            driversRoot().mkdirs();
            deleteRecursive(dstDir);
            if (!stageDir.renameTo(dstDir)) {
                copyDirRecursive(stageDir, dstDir);
                deleteRecursive(stageDir);
            }

            File finalTarget = new File(dstDir, meta.targetRelPath);
            String finalDir = finalTarget.getParentFile() != null
                    ? finalTarget.getParentFile().getAbsolutePath()
                    : dstDir.getAbsolutePath();
            String finalLib = finalTarget.getName();
            String fullLabel = meta.name;
            if (fullLabel == null || fullLabel.isEmpty()) fullLabel = "DD-Turnip-Emu " + ver;
            else if (meta.version != null && !meta.version.isEmpty() && !fullLabel.contains(meta.version)) {
                fullLabel = fullLabel + " (" + meta.version + ")";
            }

            /* Remove older dd-turnip-* directories to keep storage clean. */
            File[] siblings = driversRoot().listFiles();
            if (siblings != null) {
                for (File f : siblings) {
                    if (f.isDirectory() && f.getName().startsWith("dd-turnip-") && !f.equals(dstDir)) {
                        deleteRecursive(f);
                    }
                }
            }

            prefs.edit()
                    .putString(PREF_DD_VER, ver)
                    .putString(PREF_DD_NAME, fullLabel)
                    .putString(PREF_DD_DIR, finalDir)
                    .putString(PREF_DD_LIB, finalLib)
                    .putInt(PREF_DD_MIN_API, meta.minApi > 0 ? meta.minApi : 30)
                    .apply();

            return new Result(true, fullLabel, finalTarget.getAbsolutePath(),
                    ctx.getString(R.string.drv_downloaded, fullLabel));
        } catch (Exception e) {
            return new Result(false, "", "", ctx.getString(R.string.drv_download_failed, String.valueOf(e.getMessage())));
        } finally {
            if (tmpZip.exists()) tmpZip.delete();
            if (stageDir.exists()) deleteRecursive(stageDir);
        }
    }

    Result importUri(Uri uri) {
        File tmpFile = new File(ctx.getCacheDir(), "vk_driver_import.tmp");
        File stageDir = new File(ctx.getFilesDir(), "drivers_staging");
        try {
            String displayName = queryDisplayName(ctx.getContentResolver(), uri);
            if (displayName == null || displayName.trim().isEmpty()) displayName = "driver.so";
            displayName = sanitizeFileName(displayName);

            long copied = 0;
            byte[] head = new byte[4];
            int headLen = 0;
            try (InputStream in = ctx.getContentResolver().openInputStream(uri);
                 FileOutputStream out = new FileOutputStream(tmpFile)) {
                if (in == null) {
                    return new Result(false, "", "", ctx.getString(R.string.drv_err_read, "null stream"));
                }
                byte[] buf = new byte[32768];
                int n;
                while ((n = in.read(buf)) > 0) {
                    if (headLen < 4) {
                        int take = Math.min(4 - headLen, n);
                        System.arraycopy(buf, 0, head, headLen, take);
                        headLen += take;
                    }
                    copied += n;
                    if (copied > MAX_IMPORT_BYTES) {
                        return new Result(false, "", "", ctx.getString(R.string.drv_err_too_large));
                    }
                    out.write(buf, 0, n);
                }
            }
            if (headLen < 4) {
                return new Result(false, "", "", ctx.getString(R.string.drv_err_invalid));
            }

            deleteRecursive(stageDir);
            if (!stageDir.mkdirs()) {
                return new Result(false, "", "", ctx.getString(R.string.drv_err_read, "mkdir staging"));
            }

            String driverName;
            String targetRelPath;
            int minApi = 29;

            boolean isZip = (head[0] == 'P' && head[1] == 'K' && head[2] == 3 && head[3] == 4);
            boolean isElf = (head[0] == 0x7f && head[1] == 'E' && head[2] == 'L' && head[3] == 'F');

            if (isZip) {
                ExtractedMeta meta = extractDriverZip(tmpFile, stageDir, true);
                if (meta.error != null) return new Result(false, "", "", meta.error);
                targetRelPath = meta.targetRelPath;
                minApi = meta.minApi > 0 ? meta.minApi : 29;
                driverName = (meta.name != null && !meta.name.isEmpty()) ? meta.name : stripExt(displayName);
                if (meta.version != null && !meta.version.isEmpty() && !driverName.contains(meta.version)) {
                    driverName = driverName + " (" + meta.version + ")";
                }
            } else if (isElf) {
                if (!isElf64Aarch64(tmpFile)) {
                    return new Result(false, "", "", ctx.getString(R.string.drv_err_not_arm64));
                }
                String soName = displayName.toLowerCase(Locale.ROOT).endsWith(".so") ? displayName : (displayName + ".so");
                File outFile = new File(stageDir, soName);
                copyFile(tmpFile, outFile);
                outFile.setReadable(true, false);
                targetRelPath = soName;
                driverName = stripExt(soName);
            } else {
                return new Result(false, "", "", ctx.getString(R.string.drv_err_invalid));
            }

            File dstDir = customDir();
            driversRoot().mkdirs();
            deleteRecursive(dstDir);
            if (!stageDir.renameTo(dstDir)) {
                copyDirRecursive(stageDir, dstDir);
                deleteRecursive(stageDir);
            }

            File finalTarget = new File(dstDir, targetRelPath);
            String finalDir = finalTarget.getParentFile() != null
                    ? finalTarget.getParentFile().getAbsolutePath()
                    : dstDir.getAbsolutePath();
            String finalLib = finalTarget.getName();

            prefs.edit()
                    .putString(PREF_NAME, driverName)
                    .putString(PREF_DIR, finalDir)
                    .putString(PREF_LIB, finalLib)
                    .putInt(PREF_MIN_API, minApi)
                    .putString(PREF_DRIVER, "custom")
                    .apply();

            return new Result(true, driverName, finalTarget.getAbsolutePath(),
                    ctx.getString(R.string.drv_imported, driverName));
        } catch (Exception e) {
            return new Result(false, "", "", ctx.getString(R.string.drv_err_read, String.valueOf(e.getMessage())));
        } finally {
            if (tmpFile.exists()) tmpFile.delete();
            if (stageDir.exists()) deleteRecursive(stageDir);
        }
    }

    private static final class ExtractedMeta {
        String name, version, targetRelPath, error;
        int minApi;
    }

    private ExtractedMeta extractDriverZip(File zipFile, File stageDir, boolean preserveNotices) throws Exception {
        ExtractedMeta out = new ExtractedMeta();
        String metaName = null, metaVer = null, metaLib = null;
        int metaMinApi = 0;
        List<String> extractedSos = new ArrayList<>();
        String stageCanon = stageDir.getCanonicalPath() + File.separator;

        try (ZipInputStream zis = new ZipInputStream(new FileInputStream(zipFile))) {
            ZipEntry e;
            byte[] buf = new byte[32768];
            while ((e = zis.getNextEntry()) != null) {
                if (e.isDirectory()) continue;
                String rawName = e.getName().replace('\\', '/');
                while (rawName.startsWith("/")) rawName = rawName.substring(1);
                if (rawName.isEmpty() || rawName.contains("..")) continue;
                String base = rawName.contains("/") ? rawName.substring(rawName.lastIndexOf('/') + 1) : rawName;
                String lower = rawName.toLowerCase(Locale.ROOT);
                boolean isMeta = base.equalsIgnoreCase("meta.json");
                boolean isSo = base.toLowerCase(Locale.ROOT).endsWith(".so");
                boolean isNotice = preserveNotices && (
                        base.equalsIgnoreCase("NOTICE") || base.equalsIgnoreCase("LICENSE")
                        || lower.startsWith("licenses/") || lower.contains("/licenses/"));
                if (!isMeta && !isSo && !isNotice) continue;

                File outFile = new File(stageDir, rawName);
                String outCanon = outFile.getCanonicalPath();
                if (!outCanon.startsWith(stageCanon)) continue;
                File parent = outFile.getParentFile();
                if (parent != null) parent.mkdirs();

                ByteArrayOutputStream metaBytes = isMeta ? new ByteArrayOutputStream() : null;
                try (FileOutputStream fos = new FileOutputStream(outFile)) {
                    int n;
                    long entryBytes = 0;
                    while ((n = zis.read(buf)) > 0) {
                        entryBytes += n;
                        if (entryBytes > MAX_IMPORT_BYTES) {
                            out.error = ctx.getString(R.string.drv_err_too_large);
                            return out;
                        }
                        fos.write(buf, 0, n);
                        if (metaBytes != null && metaBytes.size() < 65536) metaBytes.write(buf, 0, n);
                    }
                }
                outFile.setReadable(true, false);
                if (isMeta && metaBytes != null) {
                    try {
                        JSONObject j = new JSONObject(new String(metaBytes.toByteArray(), StandardCharsets.UTF_8));
                        if (j.has("name")) metaName = j.optString("name", "").trim();
                        if (j.has("driverVersion")) metaVer = j.optString("driverVersion", "").trim();
                        if (j.has("libraryName")) metaLib = j.optString("libraryName", "").trim();
                        if (j.has("minApi")) metaMinApi = j.optInt("minApi", 0);
                    } catch (Exception ignored) { }
                } else if (isSo) {
                    extractedSos.add(rawName);
                }
            }
        }

        if (extractedSos.isEmpty()) {
            out.error = ctx.getString(R.string.drv_err_no_so);
            return out;
        }
        String picked = pickTargetSo(extractedSos, metaLib);
        if (picked == null) {
            out.error = ctx.getString(R.string.drv_err_missing_lib, metaLib != null ? metaLib : "*.so");
            return out;
        }
        if (!isElf64Aarch64(new File(stageDir, picked))) {
            out.error = ctx.getString(R.string.drv_err_not_arm64);
            return out;
        }
        out.name = metaName;
        out.version = metaVer;
        out.minApi = metaMinApi;
        out.targetRelPath = picked;
        return out;
    }

    private static String httpGetText(String urlStr, int timeoutMs) throws Exception {
        HttpURLConnection conn = (HttpURLConnection) new URL(urlStr).openConnection();
        conn.setConnectTimeout(timeoutMs);
        conn.setReadTimeout(timeoutMs);
        conn.setInstanceFollowRedirects(true);
        conn.setRequestProperty("User-Agent", "KCD2-Android-Launcher/0.1.0");
        conn.setRequestProperty("Accept", "application/vnd.github+json");
        int code = conn.getResponseCode();
        if (code < 200 || code >= 300) throw new Exception("HTTP " + code);
        try (InputStream is = conn.getInputStream(); ByteArrayOutputStream baos = new ByteArrayOutputStream()) {
            byte[] buf = new byte[16384];
            int n;
            while ((n = is.read(buf)) > 0 && baos.size() < 512 * 1024) baos.write(buf, 0, n);
            return new String(baos.toByteArray(), StandardCharsets.UTF_8);
        } finally {
            conn.disconnect();
        }
    }

    private static String httpDownloadFileWithSha256(String urlStr, File dst, int timeoutMs) throws Exception {
        HttpURLConnection conn = (HttpURLConnection) new URL(urlStr).openConnection();
        conn.setConnectTimeout(timeoutMs);
        conn.setReadTimeout(timeoutMs);
        conn.setInstanceFollowRedirects(true);
        conn.setRequestProperty("User-Agent", "KCD2-Android-Launcher/0.1.0");
        int code = conn.getResponseCode();
        if (code < 200 || code >= 300) throw new Exception("HTTP " + code);
        MessageDigest md = MessageDigest.getInstance("SHA-256");
        long total = 0;
        try (InputStream is = conn.getInputStream(); FileOutputStream fos = new FileOutputStream(dst)) {
            byte[] buf = new byte[32768];
            int n;
            while ((n = is.read(buf)) > 0) {
                total += n;
                if (total > MAX_IMPORT_BYTES) throw new Exception("archive too large");
                md.update(buf, 0, n);
                fos.write(buf, 0, n);
            }
        } finally {
            conn.disconnect();
        }
        StringBuilder hex = new StringBuilder(64);
        for (byte b : md.digest()) hex.append(String.format(Locale.ROOT, "%02x", b & 0xff));
        return hex.toString();
    }

    private static String pickTargetSo(List<String> extractedSos, String metaLib) {
        if (metaLib != null && !metaLib.isEmpty()) {
            String wanted = metaLib.replace('\\', '/');
            for (String s : extractedSos) if (s.equals(wanted)) return s;
            String wantedBase = wanted.contains("/") ? wanted.substring(wanted.lastIndexOf('/') + 1) : wanted;
            for (String s : extractedSos) {
                String base = s.contains("/") ? s.substring(s.lastIndexOf('/') + 1) : s;
                if (base.equals(wantedBase)) return s;
            }
            return null;
        }
        for (String s : extractedSos) {
            String base = (s.contains("/") ? s.substring(s.lastIndexOf('/') + 1) : s).toLowerCase(Locale.ROOT);
            if (base.startsWith("vulkan.") || base.startsWith("libvulkan")) return s;
        }
        return extractedSos.get(0);
    }

    private static boolean isElf64Aarch64(File f) {
        byte[] hdr = new byte[20];
        try (FileInputStream fis = new FileInputStream(f)) {
            if (fis.read(hdr) < 20) return false;
        } catch (Exception e) {
            return false;
        }
        if (hdr[0] != 0x7f || hdr[1] != 'E' || hdr[2] != 'L' || hdr[3] != 'F') return false;
        if (hdr[4] != 2 || hdr[5] != 1) return false;
        int machine = (hdr[18] & 0xff) | ((hdr[19] & 0xff) << 8);
        return machine == 183;
    }

    private static String queryDisplayName(ContentResolver cr, Uri uri) {
        try (Cursor c = cr.query(uri, new String[] { OpenableColumns.DISPLAY_NAME }, null, null, null)) {
            if (c != null && c.moveToFirst() && !c.isNull(0)) return c.getString(0);
        } catch (Exception ignored) { }
        String seg = uri.getLastPathSegment();
        if (seg != null && seg.contains("/")) seg = seg.substring(seg.lastIndexOf('/') + 1);
        return seg;
    }

    private static String sanitizeFileName(String s) {
        String clean = s.replace('\\', '/');
        if (clean.contains("/")) clean = clean.substring(clean.lastIndexOf('/') + 1);
        clean = clean.replaceAll("[^A-Za-z0-9._\\- ]", "_").trim();
        return clean.isEmpty() ? "custom_vulkan.so" : clean;
    }

    private static String stripExt(String s) {
        int dot = s.lastIndexOf('.');
        return dot > 0 ? s.substring(0, dot) : s;
    }

    private static void copyFile(File src, File dst) throws Exception {
        try (FileInputStream in = new FileInputStream(src); FileOutputStream out = new FileOutputStream(dst)) {
            byte[] buf = new byte[32768];
            int n;
            while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
        }
    }

    private static void copyDirRecursive(File src, File dst) throws Exception {
        if (src.isDirectory()) {
            dst.mkdirs();
            File[] children = src.listFiles();
            if (children != null) for (File c : children) copyDirRecursive(c, new File(dst, c.getName()));
        } else {
            copyFile(src, dst);
        }
    }

    private static void deleteRecursive(File f) {
        if (f == null || !f.exists()) return;
        if (f.isDirectory()) {
            File[] children = f.listFiles();
            if (children != null) for (File c : children) deleteRecursive(c);
        }
        f.delete();
    }
}
