package com.dishii.soh;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

public class AssetCopyUtil {

    public static void copyDirectory(File sourceDir, File targetDir) throws IOException {
        if (!targetDir.exists() && !targetDir.mkdirs()) {
            throw new IOException("Failed to create target directory: " + targetDir.getAbsolutePath());
        }
        File[] files = sourceDir.listFiles();
        if (files == null) {
            throw new IOException("Failed to list source directory: " + sourceDir.getAbsolutePath());
        }
        for (File file : files) {
            File dest = new File(targetDir, file.getName());
            if (file.isDirectory()) {
                copyDirectory(file, dest);
            } else {
                copyFile(file, dest);
            }
        }
    }

    public static void copyDirectoryNoOverwrite(File sourceDir, File targetDir) throws IOException {
        if (!targetDir.exists() && !targetDir.mkdirs()) {
            throw new IOException("Failed to create target directory: " + targetDir.getAbsolutePath());
        }
        File[] files = sourceDir.listFiles();
        if (files == null) {
            throw new IOException("Failed to list source directory: " + sourceDir.getAbsolutePath());
        }
        for (File file : files) {
            File dest = new File(targetDir, file.getName());
            if (file.isDirectory()) {
                copyDirectoryNoOverwrite(file, dest);
            } else {
                copyFileNoOverwrite(file, dest);
            }
        }
    }

    public static void copyDirectoryContentsNoOverwrite(File sourceDir, File targetDir) throws IOException {
        if (!targetDir.exists() && !targetDir.mkdirs()) {
            throw new IOException("Failed to create target directory: " + targetDir.getAbsolutePath());
        }

        File[] files = sourceDir.listFiles();
        if (files == null) {
            throw new IOException("Failed to list source directory: " + sourceDir.getAbsolutePath());
        }

        for (File file : files) {
            // Per-ROM support now lives in private scratch space, not the user data folder.
            if (file.getName().equals("assets") || file.getName().equals(".android_extractor_version") ||
                    file.getName().equals(".android_support_files_version")) continue;
            File dest = new File(targetDir, file.getName());
            if (file.isDirectory()) {
                copyDirectoryNoOverwrite(file, dest);
            } else {
                copyFileNoOverwrite(file, dest);
            }
        }
    }

    public static void copyFile(File source, File dest) throws IOException {
        File parentDir = dest.getParentFile();
        if (parentDir != null && !parentDir.exists() && !parentDir.mkdirs()) {
            throw new IOException("Failed to create target parent directory: " + parentDir.getAbsolutePath());
        }

        try (InputStream in = new FileInputStream(source);
             OutputStream out = new FileOutputStream(dest)) {
            byte[] buf = new byte[64*1024];
            int len;
            while ((len = in.read(buf)) > 0) {
                out.write(buf, 0, len);
            }
        }
    }

    public static void copyFileNoOverwrite(File source, File dest) throws IOException {
        if (dest.exists()) {
            return;
        }

        copyFile(source, dest);
    }
}
