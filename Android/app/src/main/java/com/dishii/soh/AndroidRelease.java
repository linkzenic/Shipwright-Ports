package com.dishii.soh;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;
import java.nio.charset.StandardCharsets;
import java.util.regex.Pattern;

/** Only the signed Android asset from a newer stable unified release is eligible. */
final class AndroidRelease {
    static final String REPO = "linkzenic/Shipwright-Ports";
    private static final Pattern VERSION = Pattern.compile("[0-9]{1,8}\\.[0-9]{1,8}\\.[0-9]{1,8}-ports\\.[0-9]{1,8}(?:\\.[0-9]{1,8})?");
    final String tag;
    final String url;
    final String sha256;
    final long size;

    private AndroidRelease(String tag, String url, String sha256, long size) {
        this.tag = tag;
        this.url = url;
        this.sha256 = sha256;
        this.size = size;
    }

    static boolean newer(String version, String installed) {
        if (!VERSION.matcher(version).matches() || !VERSION.matcher(installed).matches()) return false;
        String[] a = version.replace("-ports.", ".").split("\\.");
        String[] b = installed.replace("-ports.", ".").split("\\.");
        for (int i = 0; i < 5; i++) {
            int left = i < a.length ? Integer.parseInt(a[i]) : 0;
            int right = i < b.length ? Integer.parseInt(b[i]) : 0;
            if (left != right) return left > right;
        }
        return false;
    }

    static AndroidRelease select(byte[] data, String installed) {
        try {
            JSONObject release = new JSONObject(new String(data, StandardCharsets.UTF_8));
            String tag = release.getString("tag_name");
            if (release.getBoolean("draft") || release.getBoolean("prerelease")
                    || !tag.startsWith("v") || !newer(tag.substring(1), installed)) return null;
            String name = "Ship-of-Harkinian-" + tag.substring(1) + "-Android.apk";
            String url = "https://github.com/" + REPO + "/releases/download/" + tag + "/" + name;
            JSONArray assets = release.getJSONArray("assets");
            AndroidRelease found = null;
            for (int i = 0; i < assets.length(); i++) {
                JSONObject asset = assets.getJSONObject(i);
                if (!name.equals(asset.getString("name"))) continue;
                long size = asset.getLong("size");
                String digest = asset.getString("digest");
                if (found != null || size <= 0 || size > 512L * 1024 * 1024
                        || !"uploaded".equals(asset.getString("state"))
                        || !url.equals(asset.getString("browser_download_url"))
                        || !digest.matches("sha256:[0-9a-fA-F]{64}")) return null;
                found = new AndroidRelease(tag, url, digest.substring(7), size);
            }
            return found;
        } catch (JSONException malformed) {
            return null;
        }
    }
}
