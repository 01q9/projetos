package com.lizi.rickroot;

import android.app.Activity;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.os.Bundle;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;

/**
 * Harmless prank: a silent, looping, self-drawn rickroll animation.
 * No exploit, no root code, no network, no permissions.
 */
public class MainActivity extends Activity {
    @Override protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        requestWindowFeature(Window.FEATURE_NO_TITLE);
        getWindow().setFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN,
                WindowManager.LayoutParams.FLAG_FULLSCREEN);
        setContentView(new RickView(this));
    }

    static class RickView extends View {
        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final long start = System.currentTimeMillis();
        private static final String[] LINES = {
            "NEVER GONNA", "GIVE YOU UP", "NEVER GONNA", "LET YOU DOWN",
            "NEVER GONNA", "RUN AROUND", "AND DESERT YOU"
        };
        RickView(Context c) { super(c); }

        @Override protected void onDraw(Canvas canvas) {
            float t = (System.currentTimeMillis() - start) / 1000f;
            int w = getWidth(), h = getHeight();
            // cycling disco background
            int hue = (int) (t * 60) % 360;
            canvas.drawColor(Color.HSVToColor(new float[]{hue, 0.55f, 0.35f}));
            // disco dots
            p.setStyle(Paint.Style.FILL);
            for (int i = 0; i < 40; i++) {
                float x = (i * 137 % 100) / 100f * w;
                float y = ((i * 89 % 100) / 100f * h + t * 60) % h;
                p.setColor(Color.HSVToColor(160, new float[]{(hue + i * 40) % 360, 0.7f, 1f}));
                canvas.drawCircle(x, y, 8 + (i % 4) * 4, p);
            }
            float cx = w / 2f;
            float bounce = (float) Math.abs(Math.sin(t * 4)) * h * 0.03f;
            float headY = h * 0.30f - bounce;
            float r = Math.min(w, h) * 0.09f;
            p.setColor(Color.WHITE);
            p.setStyle(Paint.Style.STROKE);
            p.setStrokeWidth(r * 0.22f);
            p.setStrokeCap(Paint.Cap.ROUND);
            // head + smile
            canvas.drawCircle(cx, headY, r, p);
            p.setStyle(Paint.Style.FILL);
            canvas.drawCircle(cx - r * 0.35f, headY - r * 0.2f, r * 0.12f, p);
            canvas.drawCircle(cx + r * 0.35f, headY - r * 0.2f, r * 0.12f, p);
            p.setStyle(Paint.Style.STROKE);
            canvas.drawArc(cx - r * 0.5f, headY - r * 0.1f, cx + r * 0.5f, headY + r * 0.7f, 20, 140, false, p);
            // body, dancing arms and legs
            float neckY = headY + r, hipY = neckY + r * 2.2f;
            float swing = (float) Math.sin(t * 4) * r;
            canvas.drawLine(cx, neckY, cx, hipY, p);
            canvas.drawLine(cx, neckY + r * 0.4f, cx - r * 1.6f, neckY + r * 0.4f - swing, p);
            canvas.drawLine(cx, neckY + r * 0.4f, cx + r * 1.6f, neckY + r * 0.4f + swing, p);
            canvas.drawLine(cx, hipY, cx - r * 1.1f, hipY + r * 1.8f + swing * 0.5f, p);
            canvas.drawLine(cx, hipY, cx + r * 1.1f, hipY + r * 1.8f - swing * 0.5f, p);
            // looping lyric line, changes every 1.2s
            String line = LINES[(int) (t / 1.2f) % LINES.length];
            p.setStyle(Paint.Style.FILL);
            p.setTextAlign(Paint.Align.CENTER);
            p.setFakeBoldText(true);
            p.setTextSize(Math.min(w, h) * 0.085f);
            p.setColor(Color.BLACK);
            canvas.drawText(line, cx + 4, h * 0.78f + 4, p);
            p.setColor(Color.WHITE);
            canvas.drawText(line, cx, h * 0.78f, p);
            p.setTextSize(Math.min(w, h) * 0.04f);
            canvas.drawText("you just got rickrolled", cx, h * 0.86f, p);
            postInvalidateDelayed(16);
        }
    }
}
