package dev.ran.aot;

import android.app.Activity;
import android.os.Bundle;
import android.widget.ScrollView;
import android.widget.TextView;
import java.io.File;
import java.io.IOException;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;

public final class MainActivity extends Activity {
    private static final int OUTPUT_LIMIT = 32 * 1024;
    private final Object processLock = new Object();
    private Process child;
    private boolean destroyed;

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        ScrollView scroll = new ScrollView(this);
        TextView output = new TextView(this);
        output.setPadding(32, 64, 32, 32);
        output.setTextIsSelectable(true);
        output.setText("Running native Ran program…");
        scroll.addView(output);
        setContentView(scroll);
        new Thread(() -> runProgram(output), "ran-aot").start();
    }

    private void runProgram(TextView output) {
        String result;
        try {
            File binary = new File(getApplicationInfo().nativeLibraryDir, "libran_program.so");
            final Process process;
            synchronized (processLock) {
                if (destroyed) return;
                child = new ProcessBuilder(binary.getAbsolutePath()).directory(getFilesDir())
                        .redirectErrorStream(true).start();
                process = child;
            }
            process.getOutputStream().close();
            StringBuilder text = new StringBuilder();
            boolean truncated = false;
            try (InputStreamReader reader = new InputStreamReader(process.getInputStream(), StandardCharsets.UTF_8)) {
                char[] buffer = new char[1024];
                int count;
                while ((count = reader.read(buffer)) != -1) {
                    int keep = Math.min(count, OUTPUT_LIMIT - text.length());
                    text.append(buffer, 0, keep);
                    truncated |= keep != count;
                }
            }
            int status = process.waitFor();
            if (truncated) text.append("\n[output truncated]");
            result = text + "\nExit status: " + status;
        } catch (IOException | InterruptedException error) {
            result = "Unable to run native Ran program: " + error.getMessage();
            if (error instanceof InterruptedException) Thread.currentThread().interrupt();
        } finally {
            synchronized (processLock) {
                if (child != null) child.destroy();
                child = null;
            }
        }
        final String message = result;
        runOnUiThread(() -> { if (!isDestroyed()) output.setText(message); });
    }

    @Override protected void onDestroy() {
        synchronized (processLock) {
            destroyed = true;
            if (child != null) child.destroy();
        }
        super.onDestroy();
    }
}
