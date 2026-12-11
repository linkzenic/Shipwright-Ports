package com.dishii.soh;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;

final class SetupDiagnostics {
    private final String root;
    private final String appRoot;
    private final StringBuilder report = new StringBuilder("SOH Android setup diagnostic\n");
    private String step = "Starting setup";

    SetupDiagnostics(File root, File appRoot) {
        this.root = root.getAbsolutePath();
        this.appRoot = appRoot.getAbsolutePath();
    }
    synchronized void add(String text) {
        if (report.length() < 24000) report.append(redact(text)).append('\n');
    }
    synchronized void step(String text) {
        step = text;
        add("Step: " + text);
    }
    synchronized String failure(Throwable error) {
        StringBuilder message = new StringBuilder("Failed while: ").append(step);
        int depth = 0;
        for (Throwable cause = error; cause != null && depth++ < 5; cause = cause.getCause()) {
            message.append("\n").append(cause.getClass().getSimpleName()).append(": ")
                   .append(redact(String.valueOf(cause.getMessage())));
        }
        add(message.toString());
        return message.toString();
    }
    private String redact(String text) {
        return text.replace(root, "<SOH>").replace(appRoot, "<APP>");
    }
    synchronized String text() { return report.toString(); }
    void write(File target) throws IOException {
        try (FileOutputStream out = new FileOutputStream(target)) {
            out.write(text().getBytes(StandardCharsets.UTF_8));
        }
    }
}
