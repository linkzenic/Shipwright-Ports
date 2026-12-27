package com.dishii.soh;

import android.app.Activity;
import android.content.Intent;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.content.pm.Signature;
import android.net.Uri;
import android.os.Build;
import android.provider.Settings;
import androidx.core.content.FileProvider;

import java.io.File;
import java.io.IOException;
import java.util.Arrays;
import java.util.concurrent.atomic.AtomicBoolean;

/** One non-blocking check per launch. Only install after an explicit choice in the foreground. */
final class AppUpdate {
    private boolean checked;
    private boolean noticeEnded;
    private boolean downloadStarted;
    private boolean menuVisible;

    void setMenuVisible(boolean visible) {
        menuVisible = visible;
        if (strip != null && !downloadStarted && !noticeEnded)
            strip.setVisibility(visible ? android.view.View.GONE : android.view.View.VISIBLE);
    }

    void endNotice() {
        noticeEnded = true;
        // Only retire the launch offer, never hide a user-requested download or install prompt.
        if (!downloadStarted && strip != null) strip.dismiss();
    }
    private static final String APK_TYPE = "application/vnd.android.package-archive";
    private final Activity activity;
    private final UpdateTransfer transfer = new UpdateTransfer();
    private volatile boolean closed;
    private boolean resumed;
    private boolean awaitingPermission;
    private Runnable pending;
    private UpdateStrip strip;
    private File verified;


    AppUpdate(Activity activity) {
        this.activity = activity;
    }

    void check() {
        if (closed || checked || noticeEnded) return;
        if (!BuildConfig.DEBUG && !"com.linkzenic.soh".equals(activity.getPackageName())) return;
        // Exercise the real catalog in the isolated preview without ever invoking the installer.
        boolean preview = BuildConfig.DEBUG && activity.getIntent().getBooleanExtra("soh_update_preview", false);
        if (BuildConfig.DEBUG && !preview && !activity.getIntent().getBooleanExtra("soh_update_current", false)) return;
        checked = true;
        strip = new UpdateStrip(activity, "Checking for updates…", null, null, null, null);
        setMenuVisible(menuVisible);
        new Thread(() -> {
            try {
                File directory = new File(activity.getCacheDir(), "app-update");
                File[] old = directory.listFiles();
                if (old != null) {
                    for (File file : old) if (file.getName().endsWith(".apk")) file.delete();
                }
                AndroidRelease release = AndroidRelease.select(transfer.releases(), preview ? "9.3.3-ports.2" : BuildConfig.VERSION_NAME);
                post(() -> {
                    if (noticeEnded) return;
                    strip.dismiss();
                    if (release != null) offer(release, directory);
                });
            } catch (IOException | RuntimeException ignored) {
                post(() -> {
                    if (noticeEnded) return;
                    strip.dismiss();
                    strip = new UpdateStrip(activity, "Couldn’t check for updates", null, null, null, null);
                    setMenuVisible(menuVisible);
                    UpdateStrip notice = strip;
                    notice.postDelayed(notice::dismiss, 3000);
                });
            }
        }, "ShipwrightUpdateCheck").start();
    }

    void resume() {
        resumed = true;
        if (awaitingPermission) {
            awaitingPermission = false;
            pending = () -> {
                if (Build.VERSION.SDK_INT >= 26 && activity.getPackageManager().canRequestPackageInstalls()) {
                    install();
                } else {
                    discard();
                    showError("Installation permission was not granted. Ship of Harkinian has not been changed.");
                }
            };
        }
        showPending();
    }

    void pause() { resumed = false; }

    void close() {
        closed = true;
        transfer.cancel();
        pending = null;
        if (strip != null) strip.dismiss();
    }

    private void post(Runnable action) {
        activity.runOnUiThread(() -> {
            if (closed) return;
            pending = action;
            showPending();
        });
    }

    void showPending() {
        if (pending == null || closed || !resumed || activity.isFinishing() || activity.isDestroyed()) return;
        if (!activity.hasWindowFocus()) return;
        Runnable action = pending;
        pending = null;
        action.run();
    }

    private void offer(AndroidRelease release, File directory) {
        long size = release.size;
        strip = new UpdateStrip(activity, "Update available!", "DOWNLOAD " + release.tag + " (" +
                ((size + 999999) / 1000000) + " MB)", () -> download(release, size, directory), "Not now", null);
        setMenuVisible(menuVisible);
    }

    private void download(AndroidRelease release, long size, File directory) {
        downloadStarted = true;
        AtomicBoolean cancelled = new AtomicBoolean();
        Runnable cancel = () -> {
            cancelled.set(true);
            transfer.cancel();
        };
        strip = new UpdateStrip(activity, "Downloading " + release.tag, null, null, "Cancel", cancel);
        UpdateStrip bar = strip;
        new Thread(() -> {
            File apk = null;
            try {
                if (!directory.isDirectory() && !directory.mkdirs()) throw new IOException();
                apk = File.createTempFile("soh-", ".apk", directory);
                transfer.download(release.url, apk, size, release.sha256, percent ->
                        activity.runOnUiThread(() -> {
                            if (!closed && !cancelled.get()) bar.setStatus("Downloading " + release.tag + " · " + percent + "%");
                        }));
                verifyPackage(apk, release.tag);
                File ready = apk;
                post(() -> {
                    if (cancelled.get()) {
                        ready.delete();
                        return;
                    }
                    strip.dismiss();
                    if (BuildConfig.DEBUG) {
                        ready.delete();
                        strip = new UpdateStrip(activity, "Update verified. Preview only, no installation.",
                                null, null, "Dismiss", null);
                        return;
                    }
                    verified = ready;
                    strip = new UpdateStrip(activity, "Save first. Android will close Ship of Harkinian to install the update.",
                            "INSTALL " + release.tag, this::install, "Not now", this::discard);
                });
            } catch (Exception failure) {
                if (apk != null) apk.delete();
                post(() -> {
                    if (!cancelled.get()) {
                        strip.dismiss();
                        showError(failure instanceof SecurityException
                                ? "The update doesn’t match this installation. Check the app version and signing key."
                                : "The download could not be verified. Check your connection and free space, then reopen Ship of Harkinian to retry.");
                    }
                });
            }
        }, "ShipwrightApkDownload").start();
    }

    @SuppressWarnings("deprecation")
    private static Signature[] signers(PackageInfo info) {
        if (Build.VERSION.SDK_INT >= 28) {
            return info.signingInfo == null ? null : info.signingInfo.getApkContentsSigners();
        }
        return info.signatures;
    }

    @SuppressWarnings("deprecation")
    private void verifyPackage(File apk, String tag) throws PackageManager.NameNotFoundException {
        PackageManager pm = activity.getPackageManager();
        int flags = Build.VERSION.SDK_INT >= 28 ? PackageManager.GET_SIGNING_CERTIFICATES : PackageManager.GET_SIGNATURES;
        PackageInfo installed = pm.getPackageInfo(BuildConfig.DEBUG ? "com.linkzenic.soh" : activity.getPackageName(), flags);
        PackageInfo next = pm.getPackageArchiveInfo(apk.getAbsolutePath(), flags);
        if (next == null || !installed.packageName.equals(next.packageName)
                || !tag.substring(1).equals(next.versionName)
                || androidx.core.content.pm.PackageInfoCompat.getLongVersionCode(next)
                   <= (BuildConfig.DEBUG ? 26 : androidx.core.content.pm.PackageInfoCompat.getLongVersionCode(installed))) {
            throw new SecurityException();
        }
        Signature[] current = signers(installed);
        if (current == null || current.length == 0 || !Arrays.equals(current, signers(next))) {
            throw new SecurityException();
        }
    }

    private void discard() {
        if (verified != null) verified.delete();
        verified = null;
    }

    private void install() {
        if (BuildConfig.DEBUG || closed || !resumed || verified == null) return;
        try {
            if (Build.VERSION.SDK_INT >= 26 && !activity.getPackageManager().canRequestPackageInstalls()) {
                // Returning from Settings must never reopen it in a loop.
                strip = new UpdateStrip(activity, "Allow installs from Ship of Harkinian in Android settings, then return here.",
                        "OPEN SETTINGS", this::openSettings, "Cancel", this::discard);
                return;
            }
            Uri uri = FileProvider.getUriForFile(activity, activity.getPackageName() + ".updates", verified);
            Intent installer = new Intent(Intent.ACTION_VIEW).setDataAndType(uri, APK_TYPE)
                    .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_ACTIVITY_NEW_TASK);
            activity.startActivity(installer);
        } catch (RuntimeException failure) {
            discard();
            showError("Android couldn’t open the package installer. Check your device’s installation restrictions.");
        }
    }

    private void openSettings() {
        try {
            awaitingPermission = true;
            activity.startActivity(new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                    Uri.parse("package:" + activity.getPackageName())));
        } catch (RuntimeException failure) {
            awaitingPermission = false;
            discard();
            showError("Open Android settings and allow Ship of Harkinian to install unknown apps, then try again.");
        }
    }

    private void showError(String message) {
        strip = new UpdateStrip(activity, message, null, null, "Dismiss", null);
    }
}
