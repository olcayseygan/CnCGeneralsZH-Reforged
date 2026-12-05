package io.github.olcayseygan.zerohourreforged;

import android.content.Context;
import android.graphics.Matrix;
import android.graphics.RenderEffect;
import android.graphics.Shader;
import android.graphics.SurfaceTexture;
import android.media.MediaPlayer;
import android.net.Uri;
import android.view.Surface;
import android.view.TextureView;

import java.io.IOException;

import org.libsdl.app.R;

/**
 * The battle footage the desktop launcher plays behind its menu (launcher/ui/media/battle.webm), here behind the
 * home screen: muted, looped, cropped to fill the screen. Clear behind home, blurred behind every other panel, as the
 * launcher blurs it behind its own panels.
 */
final class Battle extends TextureView implements TextureView.SurfaceTextureListener {
    private final float blurRadius;
    private MediaPlayer player;
    private Surface surface;

    Battle(Context context, float blurRadius) {
        super(context);
        this.blurRadius = blurRadius;
        setSurfaceTextureListener(this);
    }

    void setBlurred(boolean blurred) {
        setRenderEffect(blurred ? RenderEffect.createBlurEffect(blurRadius, blurRadius, Shader.TileMode.CLAMP) : null);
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
    public void onSurfaceTextureUpdated(SurfaceTexture texture) {}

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
}
