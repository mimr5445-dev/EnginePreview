package dev.mimr5445.rm;

import android.content.Context;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.nio.charset.StandardCharsets;
import java.util.Locale;

/** Persistent, platform-owned settings shared with the native engine. */
public final class EngineSettings {
    public static final String FILE_NAME = "rm_engine_settings.txt";

    public enum Language { ENGLISH, ARABIC }
    public enum Quality { BALANCED, HIGH, BATTERY }
    public enum Background { MIDNIGHT, SLATE, FOREST }

    public Language language = Language.ENGLISH;
    public Quality quality = Quality.BALANCED;
    public Background background = Background.MIDNIGHT;
    public int cameraSensitivityPercent = 100;
    public boolean soundEnabled = true;
    public boolean showPerformanceMetrics = true;
    public String lastScene = "material";

    public static EngineSettings load(Context context) {
        EngineSettings settings = new EngineSettings();
        File file = new File(context.getFilesDir(), FILE_NAME);
        if (!file.isFile()) {
            return settings;
        }
        try (FileInputStream input = new FileInputStream(file)) {
            ByteArrayOutputStream bytes = new ByteArrayOutputStream();
            byte[] buffer = new byte[1024];
            int count;
            while ((count = input.read(buffer)) > 0) {
                bytes.write(buffer, 0, count);
            }
            settings.parse(bytes.toString(StandardCharsets.UTF_8.name()));
        } catch (Exception ignored) {
            return new EngineSettings();
        }
        return settings;
    }

    public synchronized void save(Context context) {
        cameraSensitivityPercent = Math.max(25, Math.min(300, cameraSensitivityPercent));
        if (!SceneCatalog.isValid(lastScene)) {
            lastScene = "material";
        }
        File file = new File(context.getFilesDir(), FILE_NAME);
        File parent = file.getParentFile();
        if (parent != null && !parent.exists() && !parent.mkdirs()) {
            return;
        }
        try (FileOutputStream output = new FileOutputStream(file, false)) {
            output.write(serialize().getBytes(StandardCharsets.UTF_8));
        } catch (Exception ignored) {
            // A read-only profile still runs with the in-memory settings.
        }
    }

    public boolean isArabic() {
        return language == Language.ARABIC;
    }

    private void parse(String text) {
        String[] lines = text.split("\\n");
        for (String rawLine : lines) {
            String line = rawLine.trim();
            if (line.isEmpty() || line.startsWith("#")) {
                continue;
            }
            int separator = line.indexOf('=');
            if (separator <= 0) {
                continue;
            }
            String key = line.substring(0, separator).trim();
            String value = line.substring(separator + 1).trim();
            switch (key) {
                case "language":
                    language = "ar".equals(value) ? Language.ARABIC : Language.ENGLISH;
                    break;
                case "quality":
                    if ("high".equals(value)) {
                        quality = Quality.HIGH;
                    } else if ("battery".equals(value)) {
                        quality = Quality.BATTERY;
                    } else {
                        quality = Quality.BALANCED;
                    }
                    break;
                case "background":
                    if ("slate".equals(value)) {
                        background = Background.SLATE;
                    } else if ("forest".equals(value)) {
                        background = Background.FOREST;
                    } else {
                        background = Background.MIDNIGHT;
                    }
                    break;
                case "camera_sensitivity":
                    cameraSensitivityPercent = parseSensitivity(value);
                    break;
                case "sound":
                    soundEnabled = parseBoolean(value, soundEnabled);
                    break;
                case "show_metrics":
                    showPerformanceMetrics = parseBoolean(value, showPerformanceMetrics);
                    break;
                case "last_scene":
                    if (SceneCatalog.isValid(value)) {
                        lastScene = value;
                    }
                    break;
                default:
                    break;
            }
        }
    }

    private static int parseSensitivity(String value) {
        try {
            float parsed = Float.parseFloat(value);
            if (!Float.isFinite(parsed)) {
                return 100;
            }
            return Math.max(25, Math.min(300, Math.round(parsed * 100.0f)));
        } catch (NumberFormatException exception) {
            return 100;
        }
    }

    private static boolean parseBoolean(String value, boolean fallback) {
        if ("1".equals(value) || "true".equalsIgnoreCase(value) ||
            "on".equalsIgnoreCase(value) || "yes".equalsIgnoreCase(value)) {
            return true;
        }
        if ("0".equals(value) || "false".equalsIgnoreCase(value) ||
            "off".equalsIgnoreCase(value) || "no".equalsIgnoreCase(value)) {
            return false;
        }
        return fallback;
    }

    private String serialize() {
        return "version=1\n" +
            "language=" + (isArabic() ? "ar" : "en") + "\n" +
            "quality=" + quality.name().toLowerCase(Locale.ROOT) + "\n" +
            "background=" + background.name().toLowerCase(Locale.ROOT) + "\n" +
            String.format(Locale.ROOT, "camera_sensitivity=%.2f\n",
                cameraSensitivityPercent / 100.0f) +
            "sound=" + (soundEnabled ? "1" : "0") + "\n" +
            "show_metrics=" + (showPerformanceMetrics ? "1" : "0") + "\n" +
            "last_scene=" + lastScene + "\n";
    }
}