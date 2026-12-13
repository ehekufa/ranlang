package dev.ran.pong;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.view.View;

/** Density-independent overlay inspired by Cloudline's Android HUD. */
final class PongHud extends View {
    static final int MENU = 0, GAME = 1, SETTINGS = 2;
    static final int AUTO = 0, GL = 1, VK = 2;
    static final int W = 320, H = 180;
    static final RectF GEAR = new RectF(276, 10, 310, 40), PLAY = new RectF(12, 101, 150, 133);
    static final RectF BACK = new RectF(10, 10, 42, 35), GAME_BACK = new RectF(10, 8, 42, 31);
    static final RectF RESTART = new RectF(105, 110, 215, 135);
    static final RectF[] OPTIONS = {new RectF(56, 92, 120, 116), new RectF(200, 92, 264, 116), new RectF(128, 92, 192, 116)};
    private static final int SURFACE = 0xff211f2b, TONAL = 0xff4a4059;
    private static final int TEXT = 0xfff1ecfa, MUTED = 0xffd4cddd, PRIMARY = 0xffd0bcff;
    private static final int ON_PRIMARY = 0xff381e72, GOLD = 0xffffd490, MINT = 0xffa5ecd4;
    private static final Typeface REGULAR = Typeface.create("sans-serif", Typeface.NORMAL);
    private static final Typeface MEDIUM = Typeface.create("sans-serif-medium", Typeface.NORMAL);
    private static final Shader SHADE = new LinearGradient(0, 0, 245, 0, 0xf0181625, 0x30181625, Shader.TileMode.CLAMP);
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.SUBPIXEL_TEXT_FLAG | Paint.FILTER_BITMAP_FLAG);
    private final RectF card = new RectF();
    private final Path path = new Path();
    private final Bitmap cover;
    private final Rect crop;
    private final RectF court = new RectF(0, 0, W, H);
    private Bitmap vulkanFrame;
    private int fitX, fitY, fitW, fitH, scene, requested, active, leftScore, rightScore;
    private String diagnostic = "";
    private boolean ready;

    PongHud(Context context, Bitmap cover) {
        super(context);
        this.cover = cover;
        if (cover == null) crop = null;
        else {
            int w = Math.min(cover.getWidth(), cover.getHeight() * W / H);
            int h = Math.min(cover.getHeight(), cover.getWidth() * H / W);
            int left = (cover.getWidth() - w) / 2, top = (cover.getHeight() - h) / 2;
            crop = new Rect(left, top, left + w, top + h);
        }
        setContentDescription("Ran Pong");
    }

    void fit(int x, int y, int w, int h) {
        fitX = x; fitY = y; fitW = w; fitH = h;
        invalidate();
    }

    void setVulkanFrame(Bitmap frame) {
        vulkanFrame = frame;
        invalidate();
    }

    void update(int scene, int requested, int active, int left, int right, String diagnostic, boolean ready) {
        if (this.scene == scene && this.requested == requested && this.active == active && leftScore == left &&
            rightScore == right && this.diagnostic.equals(diagnostic) && this.ready == ready) return;
        this.scene = scene; this.requested = requested; this.active = active;
        this.leftScore = left; this.rightScore = right;
        this.diagnostic = diagnostic; this.ready = ready;
        invalidate();
    }

    @Override protected void onDraw(Canvas c) {
        if (fitW <= 0 || fitH <= 0) return;
        c.save();
        c.translate(fitX, fitY);
        c.scale(fitW / (float)W, fitH / (float)H);
        c.clipRect(0, 0, W, H);
        if (!ready || scene != GAME) {
            card.set(0, 0, W, H);
            if (cover == null) round(c, card, 0, SURFACE);
            else {
                paint.setColor(0xffffffff);
                c.drawBitmap(cover, crop, card, paint);
            }
            paint.setColor(0xffffffff); paint.setShader(SHADE);
            c.drawRect(card, paint); paint.setShader(null);
        }
        if (ready && scene == GAME && vulkanFrame != null) {
            paint.setColor(0xffffffff);
            paint.setFilterBitmap(false);
            c.drawBitmap(vulkanFrame, null, court, paint);
            paint.setFilterBitmap(true);
        }
        if (!ready) label(c, "Подготовка графики…", 160, 93, 12, TEXT, true, true);
        else if (scene == MENU) menu(c);
        else if (scene == SETTINGS) settings(c);
        else game(c);
        c.restore();
    }

    private void menu(Canvas c) {
        label(c, "АРКАДНАЯ ИГРА", 13, 33, 7, PRIMARY, true, false);
        label(c, "Ran Pong", 12, 61, 30, TEXT, true, false);
        label(c, "Одна ракетка. Девять очков.", 13, 77, 9, MUTED, false, false);
        round(c, PLAY, 10, 0xff322d41);
        paint.setColor(PRIMARY); c.drawCircle(27, 117, 9, paint);
        label(c, "01", 27, 120, 7, ON_PRIMARY, true, true);
        label(c, "Играть", 42, 114, 11, TEXT, true, false);
        label(c, "Матч против бота", 42, 125, 7, MUTED, false, false);
        chevron(c, 137, 117, false, TEXT);
        round(c, GEAR, 13, TONAL);
        c.save(); c.translate(GEAR.centerX(), GEAR.centerY());
        paint.setColor(TEXT);
        for (int i = 0; i < 8; i++) {
            c.drawRoundRect(-1.15f, -7.6f, 1.15f, -4, 0.65f, 0.65f, paint);
            c.rotate(45);
        }
        paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(1.7f);
        c.drawCircle(0, 0, 4.9f, paint);
        paint.setStyle(Paint.Style.FILL); c.restore();
    }

    private void settings(Canvas c) {
        panel(c, 42, 29, 278, 154, 15, SURFACE);
        round(c, BACK, 10, TONAL); chevron(c, BACK.centerX(), BACK.centerY(), true, TEXT);
        label(c, "Графика", 160, 55, 18, TEXT, true, true);
        label(c, "Активный режим: " + (active == VK ? "Vulkan" : "OpenGL ES"), 160, 75, 10, MINT, true, true);
        option(c, AUTO, "Авто"); option(c, VK, "Vulkan"); option(c, GL, "OpenGL ES");
        if (!diagnostic.isEmpty()) label(c, diagnostic, 160, 137, 8, GOLD, false, true);
    }

    private void option(Canvas c, int id, String name) {
        RectF r = OPTIONS[id];
        boolean selected = requested == id;
        round(c, r, 9, selected ? PRIMARY : TONAL);
        label(c, name, r.centerX(), r.centerY()+3, 8, selected ? ON_PRIMARY : TEXT, true, true);
    }

    private void game(Canvas c) {
        round(c, GAME_BACK, 10, TONAL); chevron(c, GAME_BACK.centerX(), GAME_BACK.centerY(), true, TEXT);
        panel(c, 126, 7, 194, 34, 13, SURFACE);
        label(c, Integer.toString(leftScore), 141, 25, 13, MINT, true, true);
        label(c, "–", 160, 25, 10, MUTED, false, true);
        label(c, Integer.toString(rightScore), 179, 25, 13, GOLD, true, true);
        if (leftScore == 9 || rightScore == 9) {
            c.drawColor(0x8d15131d);
            panel(c, 72, 60, 248, 146, 14, SURFACE);
            label(c, leftScore == 9 ? "Ты победил" : "Бот победил", 160, 94, 18, TEXT, true, true);
            round(c, RESTART, 12, PRIMARY);
            label(c, "Играть снова", 160, 126, 9, ON_PRIMARY, true, true);
            round(c, GAME_BACK, 10, TONAL); chevron(c, GAME_BACK.centerX(), GAME_BACK.centerY(), true, TEXT);
        }
    }

    private void panel(Canvas c, int l, int t, int r, int b, float radius, int color) {
        card.set(l, t, r, b); round(c, card, radius, color);
    }
    private void round(Canvas c, RectF rect, float radius, int color) {
        paint.setColor(color); c.drawRoundRect(rect, radius, radius, paint);
    }
    private void chevron(Canvas c, float x, float y, boolean left, int color) {
        float d = left ? -1 : 1;
        path.reset(); path.moveTo(x - 2*d, y - 4); path.lineTo(x + 2*d, y); path.lineTo(x - 2*d, y + 4);
        paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(1.2f); paint.setStrokeCap(Paint.Cap.ROUND);
        paint.setColor(color); c.drawPath(path, paint); paint.setStyle(Paint.Style.FILL);
    }
    private void label(Canvas c, String text, float x, float y, float size, int color, boolean strong, boolean centered) {
        paint.setColor(color); paint.setTypeface(strong ? MEDIUM : REGULAR); paint.setTextSize(size);
        paint.setTextAlign(centered ? Paint.Align.CENTER : Paint.Align.LEFT); c.drawText(text, x, y, paint);
    }
}
