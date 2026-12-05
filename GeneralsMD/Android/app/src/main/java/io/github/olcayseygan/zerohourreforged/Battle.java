package io.github.olcayseygan.zerohourreforged;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Matrix;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.RenderEffect;
import android.graphics.Shader;
import android.graphics.SurfaceTexture;
import android.media.MediaPlayer;
import android.net.Uri;
import android.view.Surface;
import android.view.TextureView;
import android.view.View;

import java.io.IOException;

import org.libsdl.app.R;

/**
 * The battle footage the desktop launcher plays behind its menu (launcher/ui/media/battle.webm), here behind every
 * launcher panel: muted, looped, cropped to fill the screen. Each frame is also copied small, which a Frost behind
 * the panel draws blurred, as the launcher's glass blurs what is under its one panel. One decoder feeds both, so the
 * blurred part never drifts from the clear one.
 */
final class Battle extends TextureView implements TextureView.SurfaceTextureListener {
    // the small copy's width; its height follows the screen's shape
    private static final int SAMPLE_WIDTH = 240;
    private MediaPlayer player;
    private Surface surface;
    private Bitmap sample;
    private Frost frost;

    Battle(Context context) {
        super(context);
        setSurfaceTextureListener(this);
    }

    /** The view drawn under a panel: this footage, blurred, over the panel's own bounds. */
    Frost frost(float blurRadius) {
        if (frost == null)
            frost = new Frost(getContext(), blurRadius);
        return frost;
    }

    void pause() {
        if (player != null && player.isPlaying())
            player.pause();
    }

    void resume() {
        if (player != null && !player.isPlaying())
            player.start();
    }

    @Override
    public void onSurfaceTextureAvailable(SurfaceTexture texture, int width, int height) {
        surface = new Surface(texture);
        player = new MediaPlayer();
        try {
            player.setDataSource(getContext(), Uri.parse("android.resource://" + getContext().getPackageName() + "/" + R.raw.battle));
        } catch (IOException e) {
            // the footage is decoration: without it the panel stands on the plain ground
            release();
            return;
        }
        player.setSurface(surface);
        player.setLooping(true);
        player.setVolume(0, 0);
        player.setOnPreparedListener(MediaPlayer::start);
        player.setOnVideoSizeChangedListener((mp, videoWidth, videoHeight) -> cover(videoWidth, videoHeight));
        player.setOnErrorListener((mp, what, extra) -> {
            release();
            return true;
        });
        player.prepareAsync();
    }

    @Override
    public void onSurfaceTextureSizeChanged(SurfaceTexture texture, int width, int height) {
        if (player != null)
            cover(player.getVideoWidth(), player.getVideoHeight());
    }

    @Override
    public boolean onSurfaceTextureDestroyed(SurfaceTexture texture) {
        release();
        return true;
    }

    @Override
    public void onSurfaceTextureUpdated(SurfaceTexture texture) {
        if (frost == null || frost.getParent() == null || getWidth() <= 0)
            return;
        if (sample == null)
            sample = Bitmap.createBitmap(SAMPLE_WIDTH, Math.max(1, SAMPLE_WIDTH * getHeight() / getWidth()), Bitmap.Config.ARGB_8888);
        getBitmap(sample);
        frost.invalidate();
    }

    /** object-fit: cover, as the launcher's CSS has it: the frame scaled to fill the view, the overflow cut evenly. */
    private void cover(int videoWidth, int videoHeight) {
        float w = getWidth(), h = getHeight();
        if (videoWidth <= 0 || videoHeight <= 0 || w <= 0 || h <= 0)
            return;
        float scale = Math.max(w / videoWidth, h / videoHeight);
        Matrix m = new Matrix();
        m.setScale(videoWidth * scale / w, videoHeight * scale / h, w / 2, h / 2);
        setTransform(m);
    }

    private void release() {
        if (player != null) {
            player.release();
            player = null;
        }
        if (surface != null) {
            surface.release();
            surface = null;
        }
    }

    /** The footage under a panel's bounds, blurred; a sibling of the Battle, laid out where the panel is. */
    final class Frost extends View {
        private final Paint paint = new Paint(Paint.FILTER_BITMAP_FLAG);
        private final Rect from = new Rect();
        private final RectF to = new RectF();

        Frost(Context context, float blurRadius) {
            super(context);
            setRenderEffect(RenderEffect.createBlurEffect(blurRadius, blurRadius, Shader.TileMode.CLAMP));
        }

        @Override
        protected void onDraw(Canvas c) {
            Bitmap s = sample;
            if (s == null || Battle.this.getWidth() <= 0)
                return;
            float sx = s.getWidth() / (float) Battle.this.getWidth(), sy = s.getHeight() / (float) Battle.this.getHeight();
            from.set(Math.round(getLeft() * sx), Math.round(getTop() * sy), Math.round(getRight() * sx), Math.round(getBottom() * sy));
            to.set(0, 0, getWidth(), getHeight());
            c.drawBitmap(s, from, to, paint);
        }
    }
}
