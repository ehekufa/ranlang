package dev.ran.neonvault;

import android.app.NativeActivity;
import android.graphics.Color;
import android.graphics.Point;
import android.graphics.Rect;
import android.graphics.drawable.ColorDrawable;
import android.os.Build;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.PopupWindow;

/** The game owns the NativeActivity surface. The Java HUD has its own window. */
public final class VaultActivity extends NativeActivity {
    static { System.loadLibrary("cloudline"); }
    static native void nativeViewport(int width, int height);
    static native int nativeFrame();
    static native void nativeStick(int x, int y);
    static native void nativeAction(int action);

    private PopupWindow overlay;
    private CloudlineHud hud;
    private boolean resumed;

    @Override public void onCreate(Bundle state) {
        // Use the display aspect ratio rather than stretching a 16:9 game buffer.
        Point size = new Point();
        if (Build.VERSION.SDK_INT >= 30) {
            Rect bounds = getWindowManager().getCurrentWindowMetrics().getBounds();
            size.set(bounds.width(), bounds.height());
        } else {
            getWindowManager().getDefaultDisplay().getRealSize(size);
        }
        if (size.x < size.y) size.set(size.y, size.x);
        nativeViewport(size.x, size.y);
        super.onCreate(state);
        fullscreen();
    }

    private void fullscreen() {
        getWindow().getDecorView().setSystemUiVisibility(
            View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_FULLSCREEN
            | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
            | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
    }

    private void showHud() {
        View decor = getWindow().getDecorView();
        if (!resumed || overlay != null || !decor.isAttachedToWindow()) return;
        hud = new CloudlineHud(this);
        // A NativeActivity takes over the parent's drawing surface; an ordinary
        // addContentView won't composite reliably on top of it. Keep the HUD in
        // a separate transparent, touchable window which does not take focus.
        overlay = new PopupWindow(hud, ViewGroup.LayoutParams.MATCH_PARENT,
                                       ViewGroup.LayoutParams.MATCH_PARENT, false);
        overlay.setBackgroundDrawable(new ColorDrawable(Color.TRANSPARENT));
        overlay.setTouchable(true);
        overlay.setClippingEnabled(false);
        overlay.setInputMethodMode(PopupWindow.INPUT_METHOD_NOT_NEEDED);
        if (Build.VERSION.SDK_INT >= 29) overlay.setIsLaidOutInScreen(true);
        overlay.showAtLocation(decor, Gravity.TOP | Gravity.LEFT, 0, 0);
    }

    @Override protected void onResume() {
        super.onResume();
        resumed = true;
        fullscreen();
        getWindow().getDecorView().post(this::showHud);
    }

    @Override protected void onPause() {
        resumed = false;
        if (overlay != null) overlay.dismiss();
        overlay = null;
        hud = null;
        nativeStick(0, 0);
        super.onPause();
    }

    @Override public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        if (focused) {
            fullscreen();
            showHud();
        }
    }
}
