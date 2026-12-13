package dev.ran.pong;

import android.app.Activity;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.widget.FrameLayout;
import android.os.Build;
import android.os.Bundle;
import android.os.SystemClock;
import android.util.Log;
import android.view.Choreographer;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.TextView;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;

import static dev.ran.pong.PongHud.*;

/** One scene and input layer above two actual presentation backends. */
public final class MainActivity extends Activity {
    private static final String TAG = "RanPong";
    private static final int WHITE = 0xffffffff, MINT = 0xa5ecd4ff, GOLD = 0xffd490ff;
    private static final int BACKGROUND = 0x211f2b, NO_TOUCH = -1;
    private static final int PROBE_X = W / 2, PROBE_Y = H / 2;
    private static final long STEP = 8_000_000L;
    static { System.loadLibrary("ran_pong"); }
    private static native void advance(int[] pose, int target, int ticks, boolean reset);
    private static native boolean glOpen(Surface s, String ball, String font);
    private static native int vkOpen(String ball, String font, String vert, String frag);
    private static native void glClose();
    private static native void vkClose();
    private static native int glDraw(int[] list, int count, int bg);
    private static native int vkDraw(int[] list, int count, int bg, Bitmap frame);

    private final int[] pose = new int[6]; // paddle y, paddle y, ball x/y, score, score
    private final int[] commands = new int[256 * 10];
    private SurfaceView view;
    private PongHud hud;
    private Bitmap cover, vulkanFrame;
    private String diagnostic = "";
    private Surface surface;
    private boolean resumed, scheduled, redrawLog, moved, vkLibrary, vkTried, fallback;
    private int scene = MENU, requested, surfacePreference, active, count, finger = NO_TOUCH, target = NO_TOUCH;
    private boolean vkProbing;
    private int fitX, fitY, fitW, fitH;
    private long time;
    private String ball, font, vert, frag;

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if (Build.VERSION.SDK_INT >= 28) {
            WindowManager.LayoutParams params = getWindow().getAttributes();
            params.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_NEVER;
            getWindow().setAttributes(params);
        }
        try {
            ball = prepareAtlas("ball-atlas.png");
            font = prepareAtlas("ui-font.png");
            vert = copy("sprite.vert.spv");
            frag = copy("sprite.frag.spv");
        } catch (IOException ex) {
            Log.e(TAG, "assets", ex);
            showError("Не удалось загрузить файлы игры");
            return;
        }
        try (InputStream in = getAssets().open("cloudline-cover.jpg")) {
            cover = BitmapFactory.decodeStream(in);
        } catch (IOException ex) { Log.w(TAG, "optional background artwork", ex); }
        requested = getPreferences(MODE_PRIVATE).getInt("renderer", AUTO);
        surfacePreference = requested;
        installSurfaceView();
    }

    private void installSurfaceView() {
        SurfaceView installed = new SurfaceView(this);
        view = installed;
        installed.setContentDescription("Ran Pong — игровое поле");
        installed.getHolder().addCallback(new SurfaceHolder.Callback() {
            @Override public void surfaceCreated(SurfaceHolder holder) {
                if (view != installed) return;
                surface = holder.getSurface();
                if (resumed) switchRenderer(surfacePreference);
            }
            @Override public void surfaceChanged(SurfaceHolder holder, int format, int w, int h) {
                if (view != installed) return;
                fit(installed.getWidth(), installed.getHeight());
                redrawLog = true;
            }
            @Override public void surfaceDestroyed(SurfaceHolder holder) {
                if (view != installed) return;
                stopFrames();
                closeRenderer();
                surface = null;
            }
        });
        FrameLayout layers = new FrameLayout(this);
        hud = new PongHud(this, cover);
        layers.addView(installed);
        layers.addView(hud);
        hud.setOnTouchListener((ignored, event) -> touch(event));
        setContentView(layers);
        fullScreen();
    }

    private void reopenSurface(int preference) {
        // Give a new graphics producer a fresh buffer queue.
        surfacePreference = preference;
        stopFrames();
        closeRenderer();
        surface = null;
        fitW = fitH = 0;
        installSurfaceView();
    }

    private void showError(String message) {
        TextView error = new TextView(this);
        error.setText(message);
        error.setGravity(android.view.Gravity.CENTER);
        setContentView(error);
    }

    // Decode native renderer assets independently of the vector HUD.
    private String prepareAtlas(String name) throws IOException {
        Bitmap bitmap;
        try (InputStream in = getAssets().open(name)) {
            BitmapFactory.Options opts = new BitmapFactory.Options();
            opts.inScaled = false;
            bitmap = BitmapFactory.decodeStream(in, null, opts);
        }
        if (bitmap == null) throw new IOException(name);
        File out = new File(getCacheDir(), name + ".pam");
        try (FileOutputStream stream = new FileOutputStream(out)) {
            int w = bitmap.getWidth(), h = bitmap.getHeight();
            String header = "P7\nWIDTH " + w + "\nHEIGHT " + h + "\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n";
            stream.write(header.getBytes(StandardCharsets.US_ASCII));
            int[] row = new int[w];
            byte[] rgba = new byte[w * 4];
            for (int y = 0; y < h; ++y) {
                bitmap.getPixels(row, 0, w, 0, y, w, 1);
                for (int x = 0; x < w; ++x) {
                    int p = row[x];
                    rgba[x * 4] = (byte)(p >>> 16);
                    rgba[x * 4 + 1] = (byte)(p >>> 8);
                    rgba[x * 4 + 2] = (byte)p;
                    rgba[x * 4 + 3] = (byte)(p >>> 24);
                }
                stream.write(rgba);
            }
        } finally { bitmap.recycle(); }
        return out.getPath();
    }

    private String copy(String name) throws IOException {
        File out = new File(getCacheDir(), name);
        try (InputStream in = getAssets().open(name); FileOutputStream stream = new FileOutputStream(out)) {
            byte[] buffer = new byte[4096];
            for (int n; (n = in.read(buffer)) != -1; ) stream.write(buffer, 0, n);
        }
        return out.getPath();
    }

    @Override protected void onResume() {
        super.onResume();
        resumed = true;
        if (surface != null) switchRenderer(surfacePreference);
    }
    @Override protected void onPause() {
        resumed = false;
        stopFrames();
        closeRenderer();
        finger = target = NO_TOUCH;
        super.onPause();
    }
    @Override public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) fullScreen();
    }
    @SuppressWarnings("deprecation")
    private void fullScreen() {
        View decor = getWindow().getDecorView();
        if (Build.VERSION.SDK_INT >= 30) {
            WindowInsetsController controller = decor.getWindowInsetsController();
            if (controller != null) {
                controller.hide(WindowInsets.Type.systemBars());
                controller.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                return;
            }
        }
        decor.setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION |
            View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION |
            View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
    }
    @Override public void onBackPressed() {
        if (scene != MENU) changeScene(MENU);
        else super.onBackPressed();
    }

    private boolean vulkanLibrary() {
        if (!vkTried) {
            vkTried = true;
            if (Build.VERSION.SDK_INT >= 24) {
                try {
                    System.loadLibrary("pong_vulkan");
                    vkLibrary = true;
                } catch (UnsatisfiedLinkError error) { Log.i(TAG, "Vulkan loader unavailable", error); }
            }
        }
        return vkLibrary;
    }
    private void closeRenderer() {
        vkProbing = false;
        if (hud != null) hud.setVulkanFrame(null);
        if (active == VK) vkClose();
        if (active == GL) glClose();
        active = AUTO;
    }
    private void switchRenderer(int preference) {
        if (!resumed || surface == null || !surface.isValid()) return;
        closeRenderer();
        fallback = false;
        if (preference != GL) {
            diagnostic = "";
            if (!vulkanLibrary()) {
                diagnostic = Build.VERSION.SDK_INT < 24 ? "Для Vulkan нужен Android 7 или новее" : "Загрузчик Vulkan не запустился";
            } else {
                int status = vkOpen(ball, font, vert, frag);
                if (status == 1) {
                    active = VK;
                    vkProbing = true;
                    if (vulkanFrame == null) {
                        vulkanFrame = Bitmap.createBitmap(W, H, Bitmap.Config.ARGB_8888);
                        vulkanFrame.setHasAlpha(false);
                    }
                } else {
                    diagnostic = status == -2 ? "Pong не загрузил ресурсы Vulkan" : "Pong не запустил драйвер Vulkan";
                    Log.w(TAG, "Vulkan initialization stage=" + status + "; trying OpenGL ES");
                }
            }
        } else if (requested == GL) diagnostic = "";
        if (active == AUTO && glOpen(surface, ball, font)) {
            active = GL;
            fallback = requested != GL;
        }
        if (active == AUTO) {
            Log.e(TAG, "no renderer could open a surface");
            showError("Нет доступного режима графики");
            return;
        }
        time = 0;
        redrawLog = true;
        schedule();
    }
    private void glFallback(String reason, String message) {
        Log.w(TAG, reason + "; falling back to OpenGL ES");
        diagnostic = message;
        reopenSurface(GL);
    }

    private void setRenderer(int preference) {
        requested = preference;
        getPreferences(MODE_PRIVATE).edit().putInt("renderer", preference).apply();
        if (requested != active || requested == AUTO) reopenSurface(requested);
        else {
            surfacePreference = requested;
            fallback = false;
            diagnostic = "";
        }
        redrawLog = true;
    }
    private void schedule() {
        if (!scheduled && resumed && active != AUTO) {
            scheduled = true;
            Choreographer.getInstance().postFrameCallback(frame);
        }
    }
    private void stopFrames() {
        if (scheduled) Choreographer.getInstance().removeFrameCallback(frame);
        scheduled = false;
        time = 0;
    }
    private final Choreographer.FrameCallback frame = now -> {
        scheduled = false;
        if (!resumed || active == AUTO) return;
        // Menus use the vector HUD only. Do not read invisible GPU frames.
        if (active == VK && scene != GAME && !vkProbing && !redrawLog) {
            schedule();
            return;
        }
        if (scene == GAME && !won()) {
            if (time == 0 || now < time) time = now;
            if (now - time > 6 * STEP) time = now - 6 * STEP;
            int ticks = (int)((now - time) / STEP);
            if (ticks > 0) {
                int before = pose[0];
                advance(pose, target, ticks, false);
                time += ticks * STEP;
                if (!moved && pose[0] != before && target != NO_TOUCH) {
                    moved = true;
                    Log.i(TAG, "paddle moved");
                }
            }
        }
        drawScene();
        hud.update(scene, requested, active, pose[4], pose[5], diagnostic, !vkProbing);
        if (vkProbing) rect(PROBE_X - 6, PROBE_Y - 6, 12, 12, 0xff00ffff);
        int result = active == VK ? vkDraw(commands, count, BACKGROUND, vulkanFrame) : glDraw(commands, count, BACKGROUND);
        if (result < 0) {
            if (active == VK) {
                glFallback("Vulkan presentation failed", "Сбой вывода кадра в Vulkan");
            } else {
                closeRenderer();
                showError("Не удалось отобразить игру");
            }
        } else if (result > 0 && vkProbing) {
            // Read Vulkan's output directly. Success is not inferred from the
            // window compositor, and this test frame is never shown to the user.
            if ((vulkanFrame.getPixel(PROBE_X, PROBE_Y) & 0xffffff) != 0xff00ff) {
                glFallback("offscreen Vulkan draw returned an unexpected pixel", "Pong не получил кадр Vulkan");
            } else {
                vkProbing = false;
                Log.i(TAG, "Vulkan RGBA frame verified");
            }
        } else if (result > 0) {
            if (active == VK && scene == GAME) hud.setVulkanFrame(vulkanFrame);
            if (redrawLog && fitW > 0 && fitH > 0) {
                redrawLog = false;
                int[] pos = new int[2];
                view.getLocationOnScreen(pos);
                Log.i(TAG, "frame scene=" + scene + " renderer=" + (active == VK ? "Vulkan" : "OpenGL") +
                      " fallback=" + fallback + " viewport=" + (fitX + pos[0]) + "," + (fitY + pos[1]) + "," + fitW + "," + fitH);
            }
        }
        schedule();
    };

    private void fit(int w, int h) {
        fitW = w; fitH = h;
        if ((long)w * H > (long)h * W) fitW = h * W / H;
        else fitH = w * H / W;
        fitX = (w - fitW) / 2;
        fitY = (h - fitH) / 2;
        hud.fit(fitX, fitY, fitW, fitH);
    }
    private void changeScene(int next) {
        scene = next;
        finger = target = NO_TOUCH;
        redrawLog = true;
    }
    private boolean won() { return pose[4] == 9 || pose[5] == 9; }
    private void startGame() {
        advance(pose, NO_TOUCH, 0, true);
        time = 0;
        moved = false;
        changeScene(GAME);
    }
    private static boolean hit(int x, int y, int l, int t, int w, int h) {
        return x >= l && y >= t && x < l + w && y < t + h;
    }
    private boolean touch(MotionEvent event) {
        if (fitW <= 0 || fitH <= 0) return true;
        int action = event.getActionMasked(), i = event.getActionIndex();
        if (action == MotionEvent.ACTION_CANCEL) { target = finger = NO_TOUCH; return true; }
        if (action == MotionEvent.ACTION_MOVE && finger != NO_TOUCH) {
            int index = event.findPointerIndex(finger);
            if (index >= 0) target = Math.max(0, Math.min(H - 1, (int)Math.floor((event.getY(index) - fitY) * H / fitH)));
            return true;
        }
        if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP) {
            if (event.getPointerId(i) == finger) target = finger = NO_TOUCH;
            return true;
        }
        if (action != MotionEvent.ACTION_DOWN) return true;
        if (!hit((int)Math.floor(event.getX(i)), (int)Math.floor(event.getY(i)), fitX, fitY, fitW, fitH)) return true;
        int x = (int)((event.getX(i) - fitX) * W / fitW), y = (int)((event.getY(i) - fitY) * H / fitH);
        if (scene == MENU) {
            if (GEAR.contains(x,y)) changeScene(SETTINGS);
            else if (PLAY.contains(x,y)) startGame();
        } else if (scene == SETTINGS) {
            if (BACK.contains(x,y)) changeScene(MENU);
            else if (OPTIONS[AUTO].contains(x,y)) setRenderer(AUTO);
            else if (OPTIONS[VK].contains(x,y)) setRenderer(VK);
            else if (OPTIONS[GL].contains(x,y)) setRenderer(GL);
        } else {
            if (GAME_BACK.contains(x,y)) changeScene(MENU);
            else if (won()) {
                if (RESTART.contains(x,y)) startGame();
            } else if (x < W / 2) {
                target = y;
                finger = event.getPointerId(i);
            }
        }
        return true;
    }

    private void item(int texture, int x, int y, int w, int h, int sx, int sy, int sw, int sh, int rgba) {
        int p = count++ * 10;
        commands[p] = texture; commands[p+1] = x; commands[p+2] = y; commands[p+3] = w; commands[p+4] = h;
        commands[p+5] = sx; commands[p+6] = sy; commands[p+7] = sw; commands[p+8] = sh; commands[p+9] = rgba;
    }
    private void rect(int x, int y, int w, int h, int tint) { item(0,x,y,w,h,0,0,0,0,tint); }
    private void drawScene() {
        count = 0;
        if (scene != GAME) return;
        for (int y = 8; y < H - 4; y += 12) rect(159,y,2,5,0x4a4059ff);
        rect(10,pose[0],4,32,MINT);
        rect(306,pose[1],4,32,GOLD);
        int cell = (int)((SystemClock.uptimeMillis()/120) % 4);
        item(1,pose[2],pose[3],4,4,(cell%2)*16,(cell/2)*16,16,16,WHITE);
    }
}
