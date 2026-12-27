package com.dishii.soh;

import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.security.MessageDigest;
import static java.nio.charset.StandardCharsets.UTF_8;

public class SetupAssetsTest {
    private static void check(boolean pass) {
        if (!pass) throw new AssertionError();
    }

    private static void expectFailure(RunnableIO operation) throws IOException {
        try {
            operation.run();
            throw new AssertionError("Accepted incomplete data");
        } catch (IOException expected) { }
    }

    interface RunnableIO { void run() throws IOException; }

    public static void main(String[] args) throws Exception {
        Path dir = Files.createTempDirectory("setup");
        try {
            Map<String, String> apk = new HashMap<>();
            SetupAssets.Source source = name -> {
                if (!apk.containsKey(name)) throw new FileNotFoundException(name);
                return new ByteArrayInputStream(apk.get(name).getBytes(UTF_8));
            };
            SetupAssets.Progress progress = (done, total) -> check(done > 0 && done <= total);
            byte[] valid = "support".getBytes(UTF_8);
            apk.put("setup/soh.sha256", String.format("%064x",
                    new java.math.BigInteger(1, MessageDigest.getInstance("SHA-256").digest(valid))));
            apk.put("soh.o2r", "support");
            File root = dir.toFile();
            Path support = dir.resolve("soh.o2r");
            check(SetupAssets.installSupport(root, source, progress));
            check(!Files.exists(dir.resolve("assets")));
            apk.remove("soh.o2r");
            check(!SetupAssets.installSupport(root, source, progress));
            // The old completion markers must not hide a corrupted file of the same size.
            Files.writeString(support, "damaged");
            Files.writeString(dir.resolve(".android_support_files_version"), "soh-9.3.3-support-1");
            Files.writeString(dir.resolve("oot.o2r"), "game");
            Files.writeString(Files.createDirectory(dir.resolve("assets")).resolve("custom"), "keep");
            Files.writeString(dir.resolve(".soh-setup.o2r.part"), "interrupted");
            apk.put("soh.o2r", "short");
            expectFailure(() -> SetupAssets.installSupport(root, source, progress));
            check(Files.readString(support).equals("damaged"));
            check(!Files.exists(dir.resolve(".soh-setup.o2r.part")));
            apk.put("soh.o2r", "support");
            check(SetupAssets.installSupport(root, source, progress));
            check(Arrays.equals(valid, Files.readAllBytes(support)));
            check(Files.readString(dir.resolve("oot.o2r")).equals("game"));
            check(Files.readString(dir.resolve("assets/custom")).equals("keep"));

            apk.put("setup/ntsc_1-0.list", "3 config.yml\n4 ntsc_1-0/a.yml\n");
            apk.put("assets/config.yml", "cfg");
            expectFailure(() -> SetupAssets.prepareVariant(dir.resolve("missing").toFile(), "ntsc_1-0", source, progress));
            apk.put("assets/ntsc_1-0/a.yml", "bad");
            expectFailure(() -> SetupAssets.prepareVariant(dir.resolve("partial").toFile(), "ntsc_1-0", source, progress));
            apk.put("assets/ntsc_1-0/a.yml", "data");
            check(SetupAssets.prepareVariant(dir.resolve("good").toFile(), "ntsc_1-0", source, progress) == 2);
            apk.put("setup/ntsc_1-0.list", "3 config.yml\n4 pal_mq/a.yml\n");
            apk.put("assets/pal_mq/a.yml", "data");
            expectFailure(() -> SetupAssets.prepareVariant(dir.resolve("wrong").toFile(), "ntsc_1-0", source, progress));
            System.out.println("PASS: fresh, unchanged, stale, interrupted, corrupt, missing and wrong variant");
        } finally {
            try (java.util.stream.Stream<Path> files = Files.walk(dir)) {
                files.sorted(Comparator.reverseOrder()).forEach(p -> p.toFile().delete());
            }
        }
    }
}
