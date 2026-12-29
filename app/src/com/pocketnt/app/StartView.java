package com.pocketnt.app;

import android.animation.ValueAnimator;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.os.SystemClock;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;

/**
 * Modern black-background boot animation for Windows pocket NT+,
 * with an animated '+' symbol appearing at the end of the phrase.
 */
final class StartView extends View {
    private static final float FADE = 0.35f;
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint textPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint plusPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint versionPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final String versionLabel;
    private final boolean moves = ValueAnimator.areAnimatorsEnabled();
    private long since;
    private boolean ready;
    private float leaving = -1;

    StartView(Context c) {
        super(c);
        setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
        textPaint.setColor(0xFFFFFFFF);
        textPaint.setTypeface(Typeface.create("sans-serif-light", Typeface.NORMAL));
        plusPaint.setColor(0xFF3BB6FD);
        plusPaint.setTypeface(Typeface.create("sans-serif-medium", Typeface.BOLD));
        versionPaint.setColor(0xAAFFFFFF);
        versionPaint.setTypeface(Typeface.create("sans-serif-light", Typeface.NORMAL));
        String v = "";
        try {
            String name = c.getPackageManager().getPackageInfo(c.getPackageName(), 0).versionName;
            if (name != null && !name.isEmpty()) v = "v" + name;
        } catch (Exception ignored) {
        }
        versionLabel = v;
    }

    void ready() {
        post(() -> ready = true);
    }

    private static float clamp01(float v) {
        return Math.max(0f, Math.min(1f, v));
    }

    private static float easeOut(float t) {
        t = clamp01(t);
        return 1f - (1f - t) * (1f - t) * (1f - t);
    }

    @Override
    protected void onDraw(Canvas canvas) {
        long now = SystemClock.uptimeMillis();
        if (since == 0) since = now;
        float t = moves ? (now - since) / 1000f : 3.0f;

        if (ready && leaving < 0 && t >= 2.6f) leaving = t;
        float out = leaving >= 0 ? clamp01((t - leaving) / FADE) : 0f;
        if (leaving >= 0 && out >= 1f) {
            ViewGroup parent = (ViewGroup) getParent();
            if (parent != null) parent.removeView(this);
            return;
        }

        canvas.drawColor(0xFF000000);

        float w = getWidth(), h = getHeight();
        float cx = w / 2f, cy = h / 2f;
        float dp = getResources().getDisplayMetrics().density;
        float alpha = 1f - out;

        // 1. Modern 4-pane Windows logo above the text
        float logoAppear = easeOut(t / 0.7f);
        float paneSize = 26f * dp;
        float gap = 5f * dp;
        float logoCy = cy - 42f * dp;
        float scale = 0.85f + 0.15f * logoAppear;

        canvas.save();
        canvas.translate(cx, logoCy);
        canvas.scale(scale, scale);
        paint.setShader(new LinearGradient(-paneSize, -paneSize, paneSize, paneSize,
                0xFF6FDCFF, 0xFF0A5FD6, Shader.TileMode.CLAMP));
        paint.setAlpha(Math.round(255 * logoAppear * alpha));
        float r = 4f * dp;
        canvas.drawRoundRect(-paneSize - gap / 2, -paneSize - gap / 2, -gap / 2, -gap / 2, r, r, paint);
        canvas.drawRoundRect(gap / 2, -paneSize - gap / 2, paneSize + gap / 2, -gap / 2, r, r, paint);
        canvas.drawRoundRect(-paneSize - gap / 2, gap / 2, -gap / 2, paneSize + gap / 2, r, r, paint);
        canvas.drawRoundRect(gap / 2, gap / 2, paneSize + gap / 2, paneSize + gap / 2, r, r, paint);
        canvas.restore();

        // 2. "Windows pocket NT" text
        float textAppear = easeOut((t - 0.45f) / 0.7f);
        float textSize = Math.min(28f * dp, w / 14f);
        textPaint.setTextSize(textSize);
        plusPaint.setTextSize(textSize * 1.15f);
        versionPaint.setTextSize(textSize * 0.55f);

        String title = "Windows pocket NT";
        float titleW = textPaint.measureText(title);
        float plusW = plusPaint.measureText(" +");
        float versionGap = versionLabel.isEmpty() ? 0f : textSize * 0.25f;
        float versionW = versionLabel.isEmpty() ? 0f : versionPaint.measureText(versionLabel);
        float totalW = titleW + plusW + versionGap + versionW;
        float startX = cx - totalW / 2f;
        float textY = cy + 36f * dp + (1f - textAppear) * 10f * dp;

        textPaint.setAlpha(Math.round(255 * textAppear * alpha));
        canvas.drawText(title, startX, textY, textPaint);

        // 3. Animated '+' symbol at the end of the phrase
        float plusAppear = easeOut((t - 1.15f) / 0.55f);
        if (plusAppear > 0f) {
            float plusX = startX + titleW + plusPaint.measureText(" ");
            float plusCx = plusX + plusPaint.measureText("+") / 2f;
            float plusCy = textY - textSize * 0.35f;
            float plusScale = 0.3f + 0.7f * plusAppear;
            float pulse = t > 1.7f ? 1f + 0.08f * (float) Math.sin((t - 1.7f) * 4.5f) : 1f;

            canvas.save();
            canvas.translate(plusCx, plusCy);
            canvas.scale(plusScale * pulse, plusScale * pulse);
            canvas.rotate((1f - plusAppear) * -90f);
            plusPaint.setAlpha(Math.round(255 * plusAppear * alpha));
            canvas.drawText("+", -plusPaint.measureText("+") / 2f, textSize * 0.35f, plusPaint);
            canvas.restore();

            if (!versionLabel.isEmpty()) {
                versionPaint.setAlpha(Math.round(170 * plusAppear * alpha));
                canvas.drawText(versionLabel, startX + titleW + plusW + versionGap, textY - textSize * 0.05f, versionPaint);
            }
        }

        // 4. Windows 11-style spinning progress ring
        float ringAppear = easeOut((t - 0.8f) / 0.5f);
        if (ringAppear > 0f) {
            float ringR = 12f * dp;
            float ringY = textY + 42f * dp;
            paint.setShader(null);
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(2.6f * dp);
            paint.setStrokeCap(Paint.Cap.ROUND);
            paint.setColor(0xFF3BB6FD);
            paint.setAlpha(Math.round(255 * ringAppear * alpha));
            float startAngle = (t * 260f) % 360f;
            float sweep = 75f + 55f * (float) Math.sin(t * 3.2f);
            canvas.drawArc(cx - ringR, ringY - ringR, cx + ringR, ringY + ringR, startAngle, sweep, false, paint);
            paint.setStyle(Paint.Style.FILL);
        }

        if (moves) postInvalidateOnAnimation();
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        if (e.getAction() == MotionEvent.ACTION_DOWN && ready && leaving < 0) {
            leaving = (SystemClock.uptimeMillis() - since) / 1000f;
            if (moves) postInvalidateOnAnimation();
            else {
                ViewGroup parent = (ViewGroup) getParent();
                if (parent != null) parent.removeView(this);
            }
        }
        return true;
    }
}
