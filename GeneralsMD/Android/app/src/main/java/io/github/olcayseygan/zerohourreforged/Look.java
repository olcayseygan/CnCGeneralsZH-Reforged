package io.github.olcayseygan.zerohourreforged;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.ColorFilter;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PixelFormat;
import android.graphics.Typeface;
import android.graphics.drawable.Drawable;
import android.text.TextUtils;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.widget.TextView;

/**
 * The game's blue-line menu drawn with Canvas, sized in the touch unit of docs/plans/ANDROID-TOUCH-MENUS.md:
 * one u is the screen height / 460.8. Colours are the mockups' (experiments/android-touch-mockups/menu.py),
 * which are UIStyle's: FRAME lines, EDGE keys, EDGE_LIT for what is live, ACTIVE for the lime words.
 */
final class Look {
    static final int GROUND = 0xFF06080E;
    static final int FRAME = 0xFF2F37A8;
    static final int EDGE = 0xFF2534FF;
    static final int EDGE_LIT = 0xFF00E3FF;
    static final int ACTIVE = 0xFFBAFF0C;
    static final int MUTED = 0xFFA4AABE;
    static final int SOFT = 0xFFD6DAE4;
    static final int WHITE = 0xFFFFFFFF;

    // The spec's sizes, in u.
    static final float KEY = 48, PRIMARY_KEY = 64, PRIMARY_WIDTH = 200, GAP = 8;
    static final float BODY = 16, SMALL = 13, TITLE = 24, INSET = 36;

    final float u;

    Look(int screenHeight) {
        u = screenHeight / 460.8f;
    }

    int px(float units) {
        return Math.round(units * u);
    }

    TextView text(Context context, CharSequence s, float size, int colour, boolean bold) {
        TextView t = new TextView(context);
        t.setText(s);
        t.setTextColor(colour);
        t.setTextSize(TypedValue.COMPLEX_UNIT_PX, size * u);
        t.setTypeface(Typeface.create("sans-serif", bold ? Typeface.BOLD : Typeface.NORMAL));
        t.setIncludeFontPadding(false);
        // A label that does not fit is shortened, never run into its neighbour.
        t.setSingleLine(true);
        t.setEllipsize(TextUtils.TruncateAt.END);
        return t;
    }

    /** Capitals with the menu's tracking, as the mockups' caps() and key() draw them. */
    TextView caps(Context context, CharSequence s, float size, int colour) {
        TextView t = text(context, s, size, colour, true);
        t.setAllCaps(true);
        t.setLetterSpacing(0.12f);
        return t;
    }

    /** The screen behind the panel: near black and the faint ruler grid. */
    Drawable backdrop() {
        return new Flat() {
            @Override
            public void draw(Canvas c) {
                c.drawColor(GROUND);
                Paint p = new Paint();
                float step = 10 * u;
                int i = 0;
                for (float x = 0; x < getBounds().width(); x += step, i++) {
                    p.setColor(i % 5 == 0 ? 0x222F37A8 : 0x102F37A8);
                    c.drawLine(x, 0, x, getBounds().height(), p);
                }
                i = 0;
                for (float y = 0; y < getBounds().height(); y += step, i++) {
                    p.setColor(i % 5 == 0 ? 0x222F37A8 : 0x102F37A8);
                    c.drawLine(0, y, getBounds().width(), y, p);
                }
            }
        };
    }

    /** Frame A: the dark glass, the double blue line and the lit stroke at its top left. */
    Drawable panel() {
        return panel(0xA8000000);
    }

    /** Frame A over a glass of the given colour: lighter where the footage behind it is meant to be seen. */
    Drawable panel(final int glass) {
        return new Flat() {
            @Override
            public void draw(Canvas c) {
                float w = getBounds().width(), h = getBounds().height();
                Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
                p.setColor(glass);
                c.drawRect(0, 0, w, h, p);
                p.setStyle(Paint.Style.STROKE);
                p.setStrokeWidth(Math.max(2, u));
                p.setColor(FRAME);
                c.drawRect(u, u, w - u, h - u, p);
                p.setColor(0x802534FF);
                c.drawRect(5 * u, 5 * u, w - 5 * u, h - 5 * u, p);
                p.setStyle(Paint.Style.FILL);
                p.setColor(EDGE_LIT);
                c.drawRect(20 * u, 0, 105 * u, 2 * u, p);
            }
        };
    }

    /** The lit line under a header. */
    View rule(Context context) {
        View v = new View(context);
        v.setBackgroundColor(FRAME);
        return v;
    }

    /** An outline key. Primary gets the EDGE wash and a lit edge; a disabled key is a FRAME line and a muted word. */
    Key key(Context context, CharSequence label, boolean primary, boolean chevron) {
        return new Key(context, label, primary, chevron);
    }

    final class Key extends View {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private CharSequence label;
        private boolean primary;
        private final boolean chevron;
        private boolean pressed;

        Key(Context context, CharSequence label, boolean primary, boolean chevron) {
            super(context);
            this.label = label;
            this.primary = primary;
            this.chevron = chevron;
            setClickable(true);
            setFocusable(true);
            setContentDescription(label);
            paint.setTypeface(Typeface.create("sans-serif", Typeface.BOLD));
            paint.setTextSize(BODY * u);
            paint.setLetterSpacing(0.12f);
        }

        void setLabel(CharSequence label) {
            this.label = label;
            setContentDescription(label);
            requestLayout();
            invalidate();
        }

        void setPrimary(boolean primary) {
            this.primary = primary;
            requestLayout();
            invalidate();
        }

        /** Wide enough for its word, never under the spec's 200 u for a primary key or 120 u for any other. */
        @Override
        protected void onMeasure(int widthSpec, int heightSpec) {
            if (MeasureSpec.getMode(widthSpec) == MeasureSpec.EXACTLY) {
                super.onMeasure(widthSpec, heightSpec);
                return;
            }
            float word = paint.measureText(label.toString().toUpperCase(getResources().getConfiguration().getLocales().get(0)));
            int want = (int) Math.ceil(Math.max((primary ? PRIMARY_WIDTH : 120) * u, word + 28 * u + (chevron ? 20 * u : 0)));
            setMeasuredDimension(resolveSize(want, widthSpec), getDefaultSize(getSuggestedMinimumHeight(), heightSpec));
        }

        @Override
        public boolean onTouchEvent(MotionEvent e) {
            boolean was = pressed;
            pressed = isEnabled() && (e.getActionMasked() == MotionEvent.ACTION_DOWN || e.getActionMasked() == MotionEvent.ACTION_MOVE)
                && e.getX() >= 0 && e.getY() >= 0 && e.getX() < getWidth() && e.getY() < getHeight();
            if (was != pressed)
                invalidate();
            return super.onTouchEvent(e);
        }

        @Override
        public void setEnabled(boolean enabled) {
            super.setEnabled(enabled);
            invalidate();
        }

        @Override
        protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight(), line = Math.max(2, u);
            boolean on = isEnabled();
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(0xAA000000);
            c.drawRect(0, 0, w, h, paint);
            if (on && (primary || pressed)) {
                paint.setColor(pressed ? 0x6E2534FF : 0x3C2534FF);
                c.drawRect(0, 0, w, h, paint);
            }
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(line);
            paint.setColor(!on ? FRAME : primary ? EDGE_LIT : EDGE);
            c.drawRect(line / 2, line / 2, w - line / 2, h - line / 2, paint);
            if (on && primary) {
                paint.setStrokeWidth(1);
                paint.setColor(EDGE);
                c.drawRect(3 * line, 3 * line, w - 3 * line, h - 3 * line, paint);
            }
            int colour = on ? WHITE : MUTED;
            float pad = 14 * u, right = w - (chevron ? 34 * u : pad);
            if (chevron) {
                Path p = new Path();
                float cx = w - 18 * u, cy = h / 2, s = 6 * u;
                p.moveTo(cx - s / 2, cy - s);
                p.lineTo(cx + s / 2, cy);
                p.lineTo(cx - s / 2, cy + s);
                paint.setStrokeWidth(2 * line);
                paint.setColor(colour);
                c.drawPath(p, paint);
            }
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(colour);
            String s = TextUtils.ellipsize(label.toString().toUpperCase(getResources().getConfiguration().getLocales().get(0)),
                new android.text.TextPaint(paint), right - pad, TextUtils.TruncateAt.END).toString();
            Paint.FontMetrics m = paint.getFontMetrics();
            c.drawText(s, pad, h / 2 - (m.ascent + m.descent) / 2, paint);
        }
    }

    /** A bar in a channel: a FRAME box and its fill. */
    final class Meter extends View {
        private final Paint paint = new Paint();
        private int fill;
        private float fraction;

        Meter(Context context, int fill) {
            super(context);
            this.fill = fill;
        }

        void setFill(int colour) {
            fill = colour;
            invalidate();
        }

        void set(float fraction) {
            float f = Math.max(0, Math.min(1, fraction));
            if (f != this.fraction) {
                this.fraction = f;
                invalidate();
            }
        }

        @Override
        protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight(), line = Math.max(2, u);
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(line);
            paint.setColor(FRAME);
            c.drawRect(line / 2, line / 2, w - line / 2, h - line / 2, paint);
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(fill);
            float inset = 2 * line;
            if (fraction > 0)
                c.drawRect(inset, inset, inset + (w - 2 * inset) * fraction, h - inset, paint);
        }
    }

    /** The numbered step box of the scan screen; the lit one is the step the player is on, lime as on the PC. */
    TextView step(Context context, int n, boolean lit) {
        TextView t = text(context, Integer.toString(n), 24, lit ? ACTIVE : WHITE, true);
        t.setGravity(Gravity.CENTER);
        t.setBackground(outline(lit ? ACTIVE : EDGE));
        return t;
    }

    /**
     * The progress screen's hero, in the viewfinder's place: a ring filling with the copy around an arrow into the
     * phone, a lime ring and check once every file is in. The PC launcher's QR square is its pair.
     */
    final class Hero extends View {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private float fraction;
        private boolean done, failed;

        Hero(Context context) {
            super(context);
        }

        void set(float fraction, boolean done, boolean failed) {
            this.fraction = Math.max(0, Math.min(1, fraction));
            this.done = done;
            this.failed = failed;
            invalidate();
        }

        @Override
        protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight(), line = Math.max(2, u);
            int lit = done ? ACTIVE : failed ? MUTED : EDGE_LIT;
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(0xFF22242A);
            c.drawRect(0, 0, w, h, paint);
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(line);
            paint.setColor(done ? ACTIVE : FRAME);
            c.drawRect(line / 2, line / 2, w - line / 2, h - line / 2, paint);
            float cx = w / 2, cy = h / 2, r = Math.min(w, h) * 0.34f, ring = 10 * u;
            android.graphics.RectF box = new android.graphics.RectF(cx - r, cy - r, cx + r, cy + r);
            paint.setStrokeWidth(ring);
            paint.setColor(FRAME);
            c.drawOval(box, paint);
            paint.setColor(lit);
            if (done)
                c.drawOval(box, paint);
            else if (fraction > 0)
                c.drawArc(box, -90, 360 * fraction, false, paint);
            paint.setStrokeWidth(8 * u);
            paint.setStrokeCap(Paint.Cap.ROUND);
            paint.setStrokeJoin(Paint.Join.ROUND);
            Path p = new Path();
            float s = r * 0.42f;
            if (done) {
                p.moveTo(cx - s, cy + s * 0.05f);
                p.lineTo(cx - s * 0.3f, cy + s * 0.7f);
                p.lineTo(cx + s, cy - s * 0.6f);
            } else {
                p.moveTo(cx, cy - s);
                p.lineTo(cx, cy + s * 0.8f);
                p.moveTo(cx - s * 0.6f, cy + s * 0.2f);
                p.lineTo(cx, cy + s * 0.8f);
                p.lineTo(cx + s * 0.6f, cy + s * 0.2f);
            }
            c.drawPath(p, paint);
            paint.setStrokeCap(Paint.Cap.BUTT);
        }
    }

    /**
     * The launcher's opening while it asks the channel and checks the data, in the menu's blue-line language: the
     * ruler grid over two slow, dim blue lights, frame A round the whole screen, a radar turning behind the winged
     * shield with blips lighting as the beam passes, the name under it, a sweep for "working" and the step's line.
     * Everything moves on the clock, nothing on progress.
     */
    final class Splash extends View {
        private final int[] lightColours = { 0x2534FF, 0x2F37A8 };
        // per light: radius (of the long side), centre x, y (of the screen), drift x, y, speed x, y, phase
        private final float[][] lights = {
            { 0.50f, 0.25f, 0.35f, 0.10f, 0.10f, 0.08f, 0.11f, 0.0f },
            { 0.45f, 0.78f, 0.65f, 0.10f, 0.12f, 0.09f, 0.07f, 2.1f },
        };
        private final int[] lightAlpha = { 0x30, 0x40 };
        // radar blips: angle in degrees, distance as a share of the radius
        private final float[][] blips = { { 35, 0.72f }, { 118, 0.48f }, { 200, 0.86f }, { 255, 0.35f }, { 320, 0.62f } };
        private static final long SWEEP_PERIOD_MS = 1600, RADAR_PERIOD_MS = 4000;
        private static final float LOGO_HEIGHT = 150, RADAR = 115, NAME = 34, TAG = 15, SWEEP_WIDTH = 220, FRAME_INSET = 10;
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final android.graphics.Shader[] lightShaders = new android.graphics.Shader[lightColours.length];
        private android.graphics.Shader vignette, glow, beam;
        private final android.graphics.Bitmap logo;
        private final android.graphics.Rect logoCrop;
        private final String name, tag, version;
        private String line = "";

        Splash(Context context, android.graphics.Bitmap logo, android.graphics.Rect logoCrop, String name, String tag, String version) {
            super(context);
            this.logo = logo;
            this.logoCrop = logoCrop;
            this.name = name;
            this.tag = tag;
            this.version = version;
        }

        void setLine(String line) {
            this.line = line;
            invalidate();
        }

        @Override
        protected void onSizeChanged(int w, int h, int oldW, int oldH) {
            float side = Math.max(w, h);
            for (int i = 0; i < lightColours.length; i++) {
                int centre = (lightAlpha[i] << 24) | lightColours[i];
                lightShaders[i] = new android.graphics.RadialGradient(0, 0, lights[i][0] * side,
                    new int[] { centre, centre & 0x40FFFFFF, 0 }, new float[] { 0, 0.45f, 1 }, android.graphics.Shader.TileMode.CLAMP);
            }
            vignette = new android.graphics.RadialGradient(w / 2f, h / 2f, side * 0.62f,
                new int[] { 0, 0, 0xD0000000 }, new float[] { 0, 0.55f, 1 }, android.graphics.Shader.TileMode.CLAMP);
            glow = new android.graphics.RadialGradient(0, 0, RADAR * u,
                new int[] { 0x3000E3FF, 0x0C00E3FF, 0 }, new float[] { 0, 0.6f, 1 }, android.graphics.Shader.TileMode.CLAMP);
            // the beam's trail: lit at angle 0, fading back over the last 110 degrees
            beam = new android.graphics.SweepGradient(0, 0, new int[] { 0, 0, 0x7800E3FF }, new float[] { 0, 0.7f, 1 });
        }

        @Override
        protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight(), t = android.os.SystemClock.uptimeMillis() / 1000f;
            c.drawColor(GROUND);
            paint.setStyle(Paint.Style.FILL);
            for (int i = 0; i < lights.length; i++) {
                float[] l = lights[i];
                float x = w * (l[1] + l[3] * (float) Math.sin(t * l[5] * 2 * Math.PI / 4 + l[7]));
                float y = h * (l[2] + l[4] * (float) Math.cos(t * l[6] * 2 * Math.PI / 4 + l[7]));
                paint.setShader(lightShaders[i]);
                c.save();
                c.translate(x, y);
                c.drawCircle(0, 0, l[0] * Math.max(w, h), paint);
                c.restore();
            }
            paint.setShader(null);
            drawGrid(c, w, h);
            paint.setShader(vignette);
            c.drawRect(0, 0, w, h, paint);
            paint.setShader(null);
            drawFrame(c, w, h);

            float logoHeight = LOGO_HEIGHT * u, cx = w / 2, logoTop = h * 0.40f - logoHeight * 0.72f;
            drawRadar(c, cx, logoTop + logoHeight / 2);
            float logoWidth = logoHeight * logoCrop.width() / logoCrop.height();
            paint.setFilterBitmap(true);
            paint.setColor(WHITE); // the bitmap takes the paint's alpha, which the last blip left faint
            c.drawBitmap(logo, logoCrop, new android.graphics.RectF(cx - logoWidth / 2, logoTop, cx + logoWidth / 2, logoTop + logoHeight), paint);

            paint.setTextAlign(Paint.Align.CENTER);
            paint.setTypeface(Typeface.create("sans-serif", Typeface.BOLD));
            paint.setColor(WHITE);
            paint.setTextSize(NAME * u);
            paint.setLetterSpacing(0.14f);
            float nameBase = logoTop + logoHeight + 70 * u;
            c.drawText(name, cx, nameBase, paint);
            paint.setColor(ACTIVE);
            paint.setTextSize(TAG * u);
            paint.setLetterSpacing(0.6f);
            c.drawText(tag, cx, nameBase + 26 * u, paint);

            float sweepTop = nameBase + 52 * u, half = SWEEP_WIDTH * u / 2, bar = Math.max(2, 2 * u);
            paint.setColor(0x802F37A8);
            c.drawRect(cx - half, sweepTop, cx + half, sweepTop + bar, paint);
            float phase = (android.os.SystemClock.uptimeMillis() % SWEEP_PERIOD_MS) / (float) SWEEP_PERIOD_MS;
            float eased = (1 - (float) Math.cos(phase * Math.PI)) / 2, segment = half * 0.6f;
            float from = Math.max(cx - half, cx - half - segment + eased * (2 * half + segment));
            float to = Math.min(cx + half, from + segment);
            paint.setColor(EDGE_LIT);
            c.drawRect(from, sweepTop, Math.max(from, to), sweepTop + bar, paint);

            paint.setTypeface(Typeface.create("sans-serif", Typeface.NORMAL));
            paint.setLetterSpacing(0.04f);
            paint.setColor(SOFT);
            paint.setTextSize(BODY * u);
            c.drawText(line, cx, sweepTop + 32 * u, paint);
            paint.setTextAlign(Paint.Align.LEFT);
            paint.setColor(MUTED);
            paint.setTextSize(SMALL * u);
            c.drawText(version, INSET * u, h - 24 * u, paint);
            paint.setLetterSpacing(0);
            postInvalidateOnAnimation();
        }

        /** The backdrop's ruler grid, every fifth line stronger. */
        private void drawGrid(Canvas c, float w, float h) {
            float step = 10 * u;
            int i = 0;
            for (float x = 0; x < w; x += step, i++) {
                paint.setColor(i % 5 == 0 ? 0x222F37A8 : 0x102F37A8);
                c.drawRect(x, 0, x + 1, h, paint);
            }
            i = 0;
            for (float y = 0; y < h; y += step, i++) {
                paint.setColor(i % 5 == 0 ? 0x222F37A8 : 0x102F37A8);
                c.drawRect(0, y, w, y + 1, paint);
            }
        }

        /** Frame A, as panel() draws it, round the whole screen. */
        private void drawFrame(Canvas c, float w, float h) {
            float m = FRAME_INSET * u;
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(Math.max(2, u));
            paint.setColor(FRAME);
            c.drawRect(m, m, w - m, h - m, paint);
            paint.setColor(0x802534FF);
            c.drawRect(m + 4 * u, m + 4 * u, w - m - 4 * u, h - m - 4 * u, paint);
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(EDGE_LIT);
            c.drawRect(m + 20 * u, m - u, m + 105 * u, m + u, paint);
            c.drawRect(w - m - 105 * u, h - m - u, w - m - 20 * u, h - m + u, paint);
        }

        /** Rings and a cross on a faint cyan glow, the beam turning clockwise, each blip lit as it passes. */
        private void drawRadar(Canvas c, float x, float y) {
            float r = RADAR * u, line = Math.max(2, u);
            float turn = (android.os.SystemClock.uptimeMillis() % RADAR_PERIOD_MS) * 360f / RADAR_PERIOD_MS;
            c.save();
            c.translate(x, y);
            paint.setStyle(Paint.Style.FILL);
            paint.setShader(glow);
            c.drawCircle(0, 0, r, paint);
            paint.setShader(null);
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(line);
            for (int ring = 1; ring <= 3; ring++) {
                paint.setColor(ring == 3 ? 0xA02F37A8 : 0x602F37A8);
                c.drawCircle(0, 0, r * ring / 3, paint);
            }
            paint.setColor(0x402F37A8);
            c.drawLine(-r, 0, r, 0, paint);
            c.drawLine(0, -r, 0, r, paint);
            c.save();
            c.rotate(turn);
            paint.setStyle(Paint.Style.FILL);
            paint.setShader(beam);
            c.drawCircle(0, 0, r, paint);
            paint.setShader(null);
            paint.setStyle(Paint.Style.STROKE);
            paint.setColor(0xC000E3FF);
            c.drawLine(0, 0, r, 0, paint);
            c.restore();
            paint.setStyle(Paint.Style.FILL);
            for (float[] blip : blips) {
                float since = (turn - blip[0] + 360) % 360;
                int alpha = since < 240 ? (int) (255 * (1 - since / 240)) : 0;
                double angle = Math.toRadians(blip[0]);
                paint.setColor((alpha << 24) | (EDGE_LIT & 0xFFFFFF));
                c.drawCircle((float) Math.cos(angle) * blip[1] * r, (float) Math.sin(angle) * blip[1] * r, 3 * u, paint);
            }
            c.restore();
        }
    }

    Drawable outline(final int colour) {
        return new Flat() {
            @Override
            public void draw(Canvas c) {
                Paint p = new Paint();
                float line = Math.max(2, u);
                p.setStyle(Paint.Style.STROKE);
                p.setStrokeWidth(line);
                p.setColor(colour);
                c.drawRect(line / 2, line / 2, getBounds().width() - line / 2, getBounds().height() - line / 2, p);
            }
        };
    }

    /** The viewfinder's lit corners, drawn over the camera picture. */
    View corners(Context context) {
        return new View(context) {
            @Override
            protected void onDraw(Canvas c) {
                Paint p = new Paint();
                p.setStyle(Paint.Style.STROKE);
                p.setStrokeWidth(Math.max(2, u));
                p.setColor(EDGE_LIT);
                float s = Math.min(getWidth(), getHeight()) * 0.36f, arm = 28 * u;
                float cx = getWidth() / 2f, cy = getHeight() / 2f;
                for (int sx = -1; sx <= 1; sx += 2)
                    for (int sy = -1; sy <= 1; sy += 2) {
                        float x = cx + sx * s, y = cy + sy * s;
                        c.drawLine(x, y, x - sx * arm, y, p);
                        c.drawLine(x, y, x, y - sy * arm, p);
                    }
            }
        };
    }

    private abstract static class Flat extends Drawable {
        @Override
        public void setAlpha(int alpha) {}

        @Override
        public void setColorFilter(ColorFilter filter) {}

        @Override
        public int getOpacity() {
            return PixelFormat.TRANSLUCENT;
        }
    }
}
