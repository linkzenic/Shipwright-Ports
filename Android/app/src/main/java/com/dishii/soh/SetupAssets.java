package com.dishii.soh;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.ArrayList;

/** APK inputs only. Never treats user ROM archives or the old shared assets tree as disposable. */
final class SetupAssets {
    interface Source { InputStream open(String name) throws IOException; }
    interface Progress { void update(int done, int total); }

    private static String hash(InputStream input, OutputStream output, Progress progress) throws IOException {
        MessageDigest digest;
        try {
            digest = MessageDigest.getInstance("SHA-256");
        } catch (NoSuchAlgorithmException impossible) {
            throw new IllegalStateException(impossible);
        }
        byte[] buffer = new byte[65536];
        int size = input.available(), done = 0;
        for (int n; (n = input.read(buffer)) != -1;) {
            digest.update(buffer, 0, n);
            if (output != null) output.write(buffer, 0, n);
            done += n;
            progress.update(done, size);
        }
        return String.format(java.util.Locale.ROOT, "%064x", new java.math.BigInteger(1, digest.digest()));
    }

    static boolean installSupport(File root, Source source, Progress progress) throws IOException {
        String expected;
        try (BufferedReader in = reader(source, "setup/soh.sha256")) {
            expected = in.readLine();
        }
        if (expected == null || !expected.matches("[0-9a-f]{64}"))
            throw new IOException("Invalid APK support manifest");
        File archive = new File(root, "soh.o2r");
        File temp = new File(root, ".soh-setup.o2r.part");
        if (temp.exists() && !temp.delete()) throw new IOException("Cannot clear interrupted support copy");
        if (archive.isFile()) {
            try (InputStream in = new FileInputStream(archive)) {
                if (expected.equals(hash(in, null, progress))) return false;
            }
        }
        // A same-directory rename on Android publishes only a complete, verified file.
        try {
            try (InputStream in = source.open("soh.o2r"); FileOutputStream out = new FileOutputStream(temp)) {
                if (!expected.equals(hash(in, out, progress)))
                    throw new IOException("APK support archive failed verification");
                out.getFD().sync();
            }
            if (!temp.renameTo(archive)) throw new IOException("Cannot replace soh.o2r; check folder permissions");
            return true;
        } finally {
            if (temp.exists()) temp.delete();
        }
    }

    private static BufferedReader reader(Source source, String path) throws IOException {
        return new BufferedReader(new InputStreamReader(source.open(path), StandardCharsets.UTF_8));
    }

    // The native extractor owns a fresh private scratch directory and removes it after extraction.
    static int prepareVariant(File target, String variant, Source source, Progress progress) throws IOException {
        if (!variant.matches("[a-z0-9_-]+")) throw new IOException("Invalid ROM revision");
        ArrayList<String> lines = new ArrayList<>();
        try (BufferedReader in = reader(source, "setup/" + variant + ".list")) {
            for (String line; (line = in.readLine()) != null;) lines.add(line);
        }
        if (lines.size() < 2 || !target.mkdir()) throw new IOException("Cannot initialize extraction workspace");
        byte[] buffer = new byte[65536];
        int done = 0;
        for (String entry : lines) {
            int split = entry.indexOf(' ');
            if (split < 1) throw new IOException("Invalid extraction manifest");
            String path = entry.substring(split + 1);
            if ((done == 0 ? !path.equals("config.yml") : !path.startsWith(variant + "/"))
                    || path.contains("..")) throw new IOException("Invalid extraction path");
            File file = new File(target, path);
            File parent = file.getParentFile();
            if (!parent.isDirectory() && !parent.mkdirs()) throw new IOException("Cannot create extraction directory");
            try (InputStream in = source.open("assets/" + path); OutputStream out = new FileOutputStream(file)) {
                for (int n; (n = in.read(buffer)) != -1;) out.write(buffer, 0, n);
            }
            if (file.length() != Long.parseLong(entry.substring(0, split)))
                throw new IOException("Incomplete extractor file: " + path);
            progress.update(++done, lines.size());
        }
        return done;
    }
}
