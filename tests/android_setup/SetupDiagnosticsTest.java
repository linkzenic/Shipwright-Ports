package com.dishii.soh;

import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.util.concurrent.*;

public final class SetupDiagnosticsTest {
    private static void check(boolean value) {
        if (!value) throw new AssertionError();
    }
    public static void main(String[] args) throws Exception {
        ExecutorService worker = Executors.newSingleThreadExecutor();
        File root = Files.createTempDirectory("soh-diagnostic-test").toFile();
        try {
            SetupGate failed = new SetupGate();
            Future<Boolean> waiting = worker.submit(failed::awaitReady);
            failed.fail();
            failed.succeed();
            try {
                waiting.get(50, TimeUnit.MILLISECONDS);
                throw new AssertionError("Failure allowed native startup");
            } catch (TimeoutException expected) {}
            failed.close();
            check(!waiting.get(1, TimeUnit.SECONDS));

            SetupGate success = new SetupGate();
            success.succeed();
            check(success.awaitReady());
            SetupGate cancelled = new SetupGate();
            cancelled.close();
            cancelled.succeed();
            check(!cancelled.awaitReady());

            SetupDiagnostics report = new SetupDiagnostics(root, new File(root, "private"));
            report.step("Copy extractor support files");
            String error = report.failure(new IOException("Cannot write " + root + "/assets/example.yaml"));
            check(error.contains("<SOH>/assets/example.yaml"));
            check(!report.text().contains(root.getAbsolutePath()));
            File log = new File(root, "setup-diagnostics.log");
            report.write(log);
            check(Files.readString(log.toPath()).contains("Copy extractor support files"));
            Files.delete(log.toPath());
            System.out.println("Setup gate and diagnostic checks passed");
        } finally {
            worker.shutdownNow();
            Files.delete(root.toPath());
        }
    }
}
