package dev.mimr5445.rm;

import android.content.Context;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.nio.charset.StandardCharsets;

/** Reads the report written by the native diagnostics controller. */
final class DiagnosticsStore {
    private static final int MAX_REPORT_BYTES = 128 * 1024;

    private DiagnosticsStore() {}

    static File externalReport(Context context) {
        File directory = context.getExternalFilesDir(null);
        return directory != null ? new File(directory, "rm-diagnostics.txt") : null;
    }

    static File internalReport(Context context) {
        return new File(context.getFilesDir(), "rm-diagnostics.txt");
    }

    static File availableReport(Context context) {
        File external = externalReport(context);
        if (external != null && external.isFile()) {
            return external;
        }
        File internal = internalReport(context);
        return internal.isFile() ? internal : null;
    }

    static String read(Context context) {
        File report = availableReport(context);
        if (report == null) {
            return "";
        }
        try (FileInputStream input = new FileInputStream(report)) {
            ByteArrayOutputStream output = new ByteArrayOutputStream();
            byte[] buffer = new byte[2048];
            int total = 0;
            int count;
            while (total < MAX_REPORT_BYTES && (count = input.read(buffer)) > 0) {
                int allowed = Math.min(count, MAX_REPORT_BYTES - total);
                output.write(buffer, 0, allowed);
                total += allowed;
            }
            return output.toString(StandardCharsets.UTF_8.name());
        } catch (Exception ignored) {
            return "";
        }
    }

    static String value(String report, String key) {
        String prefix = key + "=";
        String[] lines = report.split("\\n");
        for (String line : lines) {
            if (line.startsWith(prefix)) {
                return line.substring(prefix.length()).trim();
            }
        }
        return "";
    }

    static String summary(Context context, boolean arabic) {
        String report = read(context);
        if (report.isEmpty()) {
            return arabic ? "لا يوجد تقرير بعد — افتح مشهداً ثم اضغط DIAG"
                          : "No report yet — open a scene and tap DIAG";
        }
        String renderer = value(report, "render");
        String fps = value(report, "fps");
        String gpu = value(report, "gpu");
        StringBuilder summary = new StringBuilder();
        summary.append(renderer.isEmpty() ? "—" : renderer);
        if (!fps.isEmpty()) {
            try {
                summary.append(arabic ? " • الإطارات " : " • FPS ")
                    .append(String.format(java.util.Locale.ROOT, "%.0f",
                        Double.parseDouble(fps)));
            } catch (NumberFormatException ignored) {
                summary.append(arabic ? " • الإطارات " : " • FPS ").append(fps);
            }
        }
        if (!gpu.isEmpty()) {
            summary.append("\n").append(gpu);
        }
        return summary.toString();
    }
}