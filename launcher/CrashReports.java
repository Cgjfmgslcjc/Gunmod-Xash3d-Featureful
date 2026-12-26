package su.xash.engine.util;

import android.content.Context;
import java.io.File;
import java.io.IOException;

/** Minimal crash metadata writer for the bundled XashActivity. */
public final class CrashReports {
    public static final String STACKTRACE_NAME = "crash.log";

    private CrashReports() {}

    public static void writeSystemInfo(Context context) {
        File dir = new File(context.getFilesDir(), "crashes");
        if (!dir.exists()) dir.mkdirs();
        File file = new File(dir, "sysinfo.txt");
        String text = "Android: " + android.os.Build.VERSION.RELEASE
            + " (SDK " + android.os.Build.VERSION.SDK_INT + ")\n"
            + "Device: " + android.os.Build.MANUFACTURER + " "
            + android.os.Build.MODEL + "\n";
        try (java.io.FileOutputStream out = new java.io.FileOutputStream(file)) {
            out.write(text.getBytes(java.nio.charset.StandardCharsets.UTF_8));
        } catch (IOException ignored) {}
    }

    public static void writeIntentInfo(Context context, String text) {
        File dir = new File(context.getFilesDir(), "crashes");
        if (!dir.exists()) dir.mkdirs();
        try (java.io.FileOutputStream out = new java.io.FileOutputStream(new File(dir, "intent.txt"))) {
            out.write(text.getBytes(java.nio.charset.StandardCharsets.UTF_8));
        } catch (IOException ignored) {}
    }
}
