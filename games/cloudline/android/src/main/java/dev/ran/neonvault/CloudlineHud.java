package dev.ran.neonvault;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.util.Log;
import android.view.DisplayCutout;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowInsets;

/** Material 3-inspired Android interface, drawn as pixel-density Canvas paths. */
final class CloudlineHud extends View {
    private static final int SURFACE = 0xff211f2b;
    private static final int ON_SURFACE = 0xfff1ecfa, MUTED = 0xffd4cddd;
    private static final int PRIMARY = 0xffd0bcff, ON_PRIMARY = 0xff381e72;
    private static final int TONAL = 0xff4a4059, GOLD = 0xffffd490, MINT = 0xffa5ecd4;
    private static final Typeface REGULAR = Typeface.create("sans-serif", Typeface.NORMAL);
    private static final Typeface MEDIUM = Typeface.create("sans-serif-medium", Typeface.NORMAL);
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.SUBPIXEL_TEXT_FLAG);
    private final Path path = new Path();
    private final RectF sky = new RectF(), lantern = new RectF(), worlds = new RectF();
    private final RectF title = new RectF(), count = new RectF(), dialog = new RectF(), next = new RectF();
    private final int[] location = new int[2];
    private Shader shade;
    private int left, top, right, bottom, state, drawnScene = -1;
    private int joystickId = -1, jumpId = -1, buttonId = -1, pressed;
    private float scale, joyX, joyY, joyRadius, jumpX, jumpY, jumpRadius, stickX, stickY;
    private boolean reported;

    CloudlineHud(Context context) { super(context); }

    @Override protected void onAttachedToWindow() {
        super.onAttachedToWindow();
        requestApplyInsets();
        postOnAnimation(tick);
    }

    @Override protected void onDetachedFromWindow() {
        removeCallbacks(tick);
        clearInput();
        super.onDetachedFromWindow();
    }

    private final Runnable tick = new Runnable() {
        @Override public void run() {
            int frame = VaultActivity.nativeFrame();
            if (frame != state) {
                if ((frame & 3) != (state & 3) || ((frame ^ state) & 16) != 0) clearInput();
                state = frame;
                invalidate();
            }
            if (isAttachedToWindow()) postOnAnimation(this);
        }
    };

    @Override public WindowInsets onApplyWindowInsets(WindowInsets insets) {
        DisplayCutout cutout = android.os.Build.VERSION.SDK_INT >= 28 ? insets.getDisplayCutout() : null;
        left = cutout == null ? 0 : cutout.getSafeInsetLeft();
        top = cutout == null ? 0 : cutout.getSafeInsetTop();
        right = cutout == null ? 0 : cutout.getSafeInsetRight();
        bottom = cutout == null ? 0 : cutout.getSafeInsetBottom();
        layoutHud();
        return super.onApplyWindowInsets(insets);
    }

    @Override protected void onSizeChanged(int w, int h, int oldW, int oldH) { layoutHud(); }

    private void layoutHud() {
        float w = getWidth() - left - right, h = getHeight() - top - bottom;
        if (w <= 0 || h <= 0) return;
        // Fit landscape phones and tablets. Text still rasterizes at the actual
        // window's scale; this is layout, not a low-resolution texture.
        scale = Math.min(w / 675f, h / 360f);
        float end = getWidth() - right, floor = getHeight() - bottom, mid = left + w / 2;
        float margin = 18 * scale, cardW = Math.min(w * .46f, 315 * scale), cardH = 60 * scale;
        lantern.set(left + margin, floor - margin - cardH, left + margin + cardW, floor - margin);
        sky.set(lantern); sky.offset(0, -cardH - 9 * scale);
        worlds.set(left + margin, top + 12 * scale, left + margin + 91 * scale, top + 54 * scale);
        count.set(end - margin - 89 * scale, top + 12 * scale, end - margin, top + 54 * scale);
        title.set(mid - 115 * scale, top + 12 * scale, mid + 115 * scale, top + 63 * scale);
        dialog.set(mid - 164 * scale, top + h / 2 - 79 * scale,
                   mid + 164 * scale, top + h / 2 + 79 * scale);
        next.set(mid - 104 * scale, dialog.bottom - 56 * scale, mid + 104 * scale, dialog.bottom - 12 * scale);
        joyRadius = 40 * scale; joyX = left + 63 * scale; joyY = floor - 63 * scale;
        jumpRadius = 34 * scale; jumpX = end - 61 * scale; jumpY = floor - 61 * scale;
        shade = new LinearGradient(left, 0, left + w * .76f, 0, 0xeb181625, 0x00181625, Shader.TileMode.CLAMP);
        reported = false;
        invalidate();
    }

    private void fill(Canvas c, RectF r, float radius, int color) {
        paint.setColor(color);
        c.drawRoundRect(r, radius * scale, radius * scale, paint);
    }
    private void circle(Canvas c, float x, float y, float r, int color) {
        paint.setColor(color); c.drawCircle(x, y, r, paint);
    }
    private void label(Canvas c, String s, float x, float y, float size, int color, boolean strong, boolean center) {
        paint.setColor(color); paint.setTypeface(strong ? MEDIUM : REGULAR);
        paint.setTextSize(size * scale); paint.setTextAlign(center ? Paint.Align.CENTER : Paint.Align.LEFT);
        c.drawText(s, x, y, paint);
    }
    private void arrow(Canvas c, float x, float y, int color, boolean up) {
        paint.setColor(color); paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(2.1f * scale); paint.setStrokeCap(Paint.Cap.ROUND); paint.setStrokeJoin(Paint.Join.ROUND);
        path.reset();
        if (up) { path.moveTo(x - 6*scale, y + 3*scale); path.lineTo(x, y - 3*scale); path.lineTo(x + 6*scale, y + 3*scale); }
        else { path.moveTo(x - 3*scale, y - 6*scale); path.lineTo(x + 3*scale, y); path.lineTo(x - 3*scale, y + 6*scale); }
        c.drawPath(path, paint); paint.setStyle(Paint.Style.FILL);
    }
    private static int scene(int status) { return status & 3; }

    @Override protected void onDraw(Canvas c) {
        if (scale <= 0 || (state & 32) == 0) return;
        int game = scene(state);
        if (game == 0) {
            paint.setColor(Color.WHITE); paint.setShader(shade);
            c.drawRect(0, 0, getWidth(), getHeight(), paint); paint.setShader(null);
            float x = sky.left, y = top + 51 * scale;
            label(c, "THE FLOATING ISLES", x, y, 12, PRIMARY, true, false);
            label(c, "Cloudline", x, y + 48*scale, 47, ON_SURFACE, true, false);
            label(c, "Two small worlds. One big sky.", x, y + 73*scale, 15, MUTED, false, false);
            card(c, sky, "01", "Skybound", "3D  /  Floating gardens", 1);
            card(c, lantern, "02", "Lantern Run", "2D  /  Twilight ridge", 2);
        } else {
            fill(c, title, 20, 0xe1211f2b);
            label(c, game == 1 ? "Skybound" : "Lantern Run", title.centerX(), title.top + 21*scale, 17, ON_SURFACE, true, true);
            label(c, "Collect 3 lights · Find the portal", title.centerX(), title.top + 39*scale, 12, MUTED, false, true);
            fill(c, count, 21, 0xef211f2b);
            int lights = (state >> 2) & 3;
            for (int i=0;i<3;++i) {
                float x = count.left + (16+i*15)*scale, y = count.centerY(), d = 4.5f*scale;
                path.reset(); path.moveTo(x,y-d); path.lineTo(x+d,y); path.lineTo(x,y+d); path.lineTo(x-d,y); path.close();
                paint.setColor(i < lights ? GOLD : TONAL); c.drawPath(path, paint);
            }
            label(c, lights + "/3", count.right - 17*scale, count.centerY() + 4*scale, 13, ON_SURFACE, true, true);
            if ((state & 16) == 0) {
                circle(c, joyX, joyY, joyRadius, 0xd6211f2b);
                circle(c, joyX, joyY, joyRadius*.74f, TONAL);
                circle(c, joyX + stickX*joyRadius*.75f, joyY + stickY*joyRadius*.75f, joyRadius*.43f, game == 1 ? PRIMARY : MINT);
                circle(c, jumpX, jumpY, jumpRadius, jumpId >= 0 ? 0xffefe2ff : PRIMARY);
                arrow(c, jumpX, jumpY-9*scale, ON_PRIMARY, true);
                label(c, "Jump", jumpX, jumpY+13*scale, 13, ON_PRIMARY, true, true);
            } else {
                c.drawColor(0x8d15131d);
                fill(c, dialog, 28, SURFACE);
                label(c, "Three lights restored", dialog.centerX(), dialog.top+28*scale, 13, PRIMARY, true, true);
                label(c, "Trail complete", dialog.centerX(), dialog.top+63*scale, 30, ON_SURFACE, true, true);
                fill(c, next, 22, pressed == 5 ? 0xffefe2ff : PRIMARY);
                label(c, game == 1 ? "Play Lantern Run" : "Play Skybound", next.centerX(), next.centerY()+5*scale, 15, ON_PRIMARY, true, true);
            }
            fill(c, worlds, 21, pressed == 3 ? 0xff62547a : TONAL);
            label(c, "Worlds", worlds.centerX(), worlds.centerY()+5*scale, 15, ON_SURFACE, true, true);
        }
        if (drawnScene != game) {
            Log.i("CloudlineUI", "CLOUDLINE: HUD scene=" + game + " from=" + drawnScene);
            drawnScene = game;
        }
        if (!reported && game == 0) {
            reported = true;
            getLocationOnScreen(location);
            Log.i("CloudlineUI", "CLOUDLINE: vector HUD " + getWidth() + "x" + getHeight()
                + " sky=" + coords(sky.centerX(),sky.centerY()) + " lantern=" + coords(lantern.centerX(),lantern.centerY())
                + " menu=" + coords(worlds.centerX(),worlds.centerY()) + " move=" + coords(joyX,joyY-joyRadius*.82f)
                + " jump=" + coords(jumpX,jumpY));
        }
    }

    private String coords(float x, float y) { return Math.round(x+location[0]) + "," + Math.round(y+location[1]); }
    private void card(Canvas c, RectF r, String number, String name, String desc, int action) {
        fill(c, r, 20, pressed == action ? 0xff504564 : 0xf3322d41);
        int accent = action == 1 ? PRIMARY : MINT;
        circle(c, r.left+27*scale, r.centerY(), 16*scale, accent);
        label(c, number, r.left+27*scale, r.centerY()+4*scale, 12, ON_PRIMARY, true, true);
        label(c, name, r.left+53*scale, r.top+25*scale, 19, ON_SURFACE, true, false);
        label(c, desc, r.left+54*scale, r.top+44*scale, 12, MUTED, false, false);
        arrow(c, r.right-21*scale, r.centerY(), accent, false);
    }

    private int button(float x, float y) {
        if (scene(state) == 0) return sky.contains(x,y) ? 1 : lantern.contains(x,y) ? 2 : 0;
        if (worlds.contains(x,y)) return 3;
        return ((state & 16) != 0 && next.contains(x,y)) ? 5 : 0;
    }
    private void clearInput() {
        joystickId = jumpId = buttonId = -1;
        pressed = 0;
        stickX = stickY = 0;
        VaultActivity.nativeStick(0,0);
    }
    private void move(float x, float y) {
        float dx = (x-joyX)/joyRadius, dy = scene(state) == 2 ? 0 : (y-joyY)/joyRadius;
        float mag = (float)Math.hypot(dx,dy);
        float clip = Math.max(1,mag);
        stickX = dx/clip; stickY = dy/clip;
        float gain = mag < .13f ? 0 : Math.min(1,(mag-.13f)/.87f)/mag;
        VaultActivity.nativeStick(Math.round(100*dx*gain), Math.round(100*dy*gain));
    }
    @Override public boolean onTouchEvent(MotionEvent e) {
        if ((state & 32) == 0 || scale <= 0) return true;
        int event = e.getActionMasked(), i = e.getActionIndex(), id = e.getPointerId(i);
        float x = e.getX(i), y = e.getY(i);
        if (event == MotionEvent.ACTION_DOWN || event == MotionEvent.ACTION_POINTER_DOWN) {
            int b = button(x,y);
            if (b != 0 && buttonId == -1) { pressed = b; buttonId = id; }
            else if (scene(state) != 0 && (state & 16) == 0) {
                if (jumpId == -1 && Math.hypot(x-jumpX,y-jumpY) <= jumpRadius*1.22f) {
                    jumpId = id; VaultActivity.nativeAction(6);
                } else if (joystickId == -1 && Math.hypot(x-joyX,y-joyY) <= joyRadius*1.30f) {
                    joystickId = id; move(x,y);
                }
            }
        } else if (event == MotionEvent.ACTION_MOVE) {
            int j = e.findPointerIndex(joystickId);
            if (j >= 0) move(e.getX(j),e.getY(j));
        } else if (event == MotionEvent.ACTION_UP || event == MotionEvent.ACTION_POINTER_UP) {
            if (id == joystickId) { joystickId = -1; stickX = stickY = 0; VaultActivity.nativeStick(0,0); }
            if (id == jumpId) jumpId = -1;
            if (id == buttonId) {
                if (pressed == button(x,y)) VaultActivity.nativeAction(pressed == 5 ? (scene(state) == 1 ? 2 : 1) : pressed);
                buttonId = -1; pressed = 0;
            }
        } else if (event == MotionEvent.ACTION_CANCEL) clearInput();
        invalidate();
        return true;
    }
}
