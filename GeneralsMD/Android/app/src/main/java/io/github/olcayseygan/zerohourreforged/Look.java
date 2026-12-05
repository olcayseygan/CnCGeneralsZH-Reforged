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
        return new Flat() {
            @Override
            public void draw(Canvas c) {
                float w = getBounds().width(), h = getBounds().height();
                Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
                p.setColor(0xA8000000);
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
        private boolean done, failed, spinning;
        private static final long SPIN_PERIOD_MS = 1200;

        Hero(Context context) {
            super(context);
        }

        void set(float fraction, boolean done, boolean failed) {
            this.fraction = Math.max(0, Math.min(1, fraction));
            this.done = done;
            this.failed = failed;
            this.spinning = false;
            invalidate();
        }

        /** Waiting on an answer of unknown length (the update check): a quarter ring turning, no glyph. */
        void spin() {
            spinning = true;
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
            if (spinning) {
                float turn = (android.os.SystemClock.uptimeMillis() % SPIN_PERIOD_MS) * 360f / SPIN_PERIOD_MS;
                c.drawArc(box, turn - 90, 90, false, paint);
                postInvalidateOnAnimation();
                return;
            }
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
