package com.dishii.soh;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.URL;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.function.IntConsumer;

import javax.net.ssl.HttpsURLConnection;

final class UpdateTransfer {
    private volatile boolean cancelled;
    private volatile HttpsURLConnection active;

    void cancel() {
        cancelled = true;
        HttpsURLConnection connection = active;
        if (connection != null) new Thread(connection::disconnect, "UpdateCancel").start();
    }

    byte[] releases() throws IOException {
        ByteArrayOutputStream json = new ByteArrayOutputStream();
        transfer("https://api.github.com/repos/" + AndroidRelease.REPO + "/releases/latest",
                json, 1024 * 1024, null, null);
        return json.toByteArray();
    }

    void download(String url, File output, long size, String sha256, IntConsumer progress) throws IOException {
        try (FileOutputStream stream = new FileOutputStream(output)) {
            MessageDigest digest = MessageDigest.getInstance("SHA-256");
            transfer(url, stream, size, digest, progress);
            verify(size, output.length(), sha256, digest.digest());
        } catch (NoSuchAlgorithmException | IOException | RuntimeException failure) {
            output.delete();
            throw new IOException("Could not download and verify the update.", failure);
        }
    }

    static void verify(long expected, long received, String hash, byte[] actual) throws IOException {
        if (expected != received || hash.length() != 64 || actual.length != 32) throw new IOException("Invalid APK size");
        for (int i = 0; i < actual.length; ++i) {
            if (Integer.parseInt(hash.substring(2 * i, 2 * i + 2), 16) != (actual[i] & 255)) {
                throw new IOException("APK checksum mismatch");
            }
        }
    }

    private void transfer(String url, OutputStream output, long limit, MessageDigest hash, IntConsumer progress)
            throws IOException {
        URL source = new URL(url);
        for (int redirect = 0; redirect <= 5; ++redirect) {
            String host = source.getHost();
            if (!(host.equals("github.com") || host.equals("api.github.com") || host.endsWith(".githubusercontent.com"))
                    || (source.getPort() != -1 && source.getPort() != 443)
                    || cancelled || !"https".equalsIgnoreCase(source.getProtocol()) || source.getUserInfo() != null) {
                throw new IOException("Cancelled or insecure update");
            }
            HttpsURLConnection request = (HttpsURLConnection) source.openConnection();
            active = request;
            try {
                request.setConnectTimeout(hash == null ? 5000 : 15000);
                request.setReadTimeout(hash == null ? 6000 : 30000);
                request.setInstanceFollowRedirects(false);
                request.setRequestProperty("User-Agent", "Shipwright-Android");
                request.setRequestProperty("Accept-Encoding", "identity");
                int status = request.getResponseCode();
                if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
                    String next = request.getHeaderField("Location");
                    if (next == null || next.isEmpty()) throw new IOException("Missing redirect");
                    source = new URL(source, next);
                    continue;
                }
                if (status != 200 || request.getContentLengthLong() > limit) throw new IOException("Invalid response");
                try (InputStream in = request.getInputStream()) {
                    byte[] buffer = new byte[65536];
                    long total = 0;
                    int last = -1;
                    int count;
                    while ((count = in.read(buffer)) != -1) {
                        if (cancelled || count > limit - total) throw new IOException("Cancelled or oversized response");
                        output.write(buffer, 0, count);
                        if (hash != null) hash.update(buffer, 0, count);
                        total += count;
                        int percent = (int) (100 * total / limit);
                        if (progress != null && percent != last) progress.accept(percent);
                        last = percent;
                    }
                }
                return;
            } finally {
                active = null;
                request.disconnect();
            }
        }
        throw new IOException("Too many update redirects");
    }
}
