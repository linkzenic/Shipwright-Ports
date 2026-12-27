package com.dishii.soh;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import org.json.JSONArray;
import org.json.JSONObject;

public final class AppUpdateTest {
    private static void check(boolean ok) {
        if (!ok) throw new AssertionError();
    }

    private static AndroidRelease select(JSONObject release) {
        return AndroidRelease.select(release.toString().getBytes(StandardCharsets.UTF_8), "9.3.3-ports.2");
    }

    public static void main(String[] args) throws Exception {
        if (args.length == 2) {
            byte[] catalog = System.in.readAllBytes();
            AndroidRelease update = AndroidRelease.select(catalog, args[0]);
            check(update != null && update.tag.equals("v" + args[1]));
            check(AndroidRelease.select(catalog, args[1]) == null);
            System.out.println("PASS: live APK offered only to older version");
        }
        String tag = "v9.3.3-ports.3";
        String name = "Ship-of-Harkinian-9.3.3-ports.3-Android.apk";
        String url = "https://github.com/linkzenic/Shipwright-Ports/releases/download/" + tag + "/" + name;
        String hash = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
        JSONObject apk = new JSONObject().put("name", name).put("size", 3).put("digest", "sha256:" + hash)
                .put("state", "uploaded").put("browser_download_url", url);
        JSONArray assets = new JSONArray().put(new JSONObject().put("name", "iOS.ipa")).put(apk);
        JSONObject release = new JSONObject().put("tag_name", tag).put("assets", assets)
                .put("draft", false).put("prerelease", false);
        check(select(release).url.equals(url));
        check(AndroidRelease.newer("9.3.3-ports.10", "9.3.3-ports.9"));
        check(AndroidRelease.newer("9.3.4-ports.1", "9.3.3-ports.10"));
        check(!AndroidRelease.newer("9.3.3-ports.3", "9.3.3-ports.3"));
        check(!AndroidRelease.newer("9.3.3-ports.2", "9.3.3-ports.3"));
        check(!AndroidRelease.newer("9.3.4-ports.1-beta", "9.3.3-ports.3"));
        for (String key : new String[]{"draft", "prerelease"}) {
            check(select(release.put(key, true)) == null);
            release.put(key, false);
        }
        apk.put("browser_download_url", url.replace("linkzenic", "other"));
        check(select(release) == null);
        apk.put("browser_download_url", url).put("name", "other.apk");
        check(select(release) == null);
        apk.put("name", name).put("digest", "invalid");
        check(select(release) == null);
        apk.put("digest", "sha256:" + hash);
        assets.put(apk);
        check(select(release) == null);
        byte[] bytes = MessageDigest.getInstance("SHA-256").digest("abc".getBytes(StandardCharsets.UTF_8));
        UpdateTransfer.verify(3, 3, hash, bytes);
        for (int received : new int[]{2, 3}) {
            if (received == 3) bytes[0] ^= 1;
            try {
                UpdateTransfer.verify(3, received, hash, bytes);
                throw new AssertionError("Accepted a partial or corrupt APK");
            } catch (IOException expected) { }
        }
        System.out.println("PASS: SOH release selection, versions, asset identity, size and digest");
    }
}
