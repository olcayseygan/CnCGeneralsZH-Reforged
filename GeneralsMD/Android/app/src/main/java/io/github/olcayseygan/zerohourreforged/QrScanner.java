package io.github.olcayseygan.zerohourreforged;

import android.app.Activity;
import android.graphics.Matrix;
import android.graphics.SurfaceTexture;
import android.hardware.Camera;
import android.os.Handler;
import android.os.HandlerThread;
import android.view.Surface;
import android.view.TextureView;

import com.google.zxing.BarcodeFormat;
import com.google.zxing.BinaryBitmap;
import com.google.zxing.DecodeHintType;
import com.google.zxing.PlanarYUVLuminanceSource;
import com.google.zxing.ReaderException;
import com.google.zxing.Result;
import com.google.zxing.common.HybridBinarizer;
import com.google.zxing.qrcode.QRCodeReader;

import java.util.Collections;
import java.util.EnumMap;
import java.util.Map;

/**
 * Reads the launcher's QR code off the PC screen with the back camera. Android has no QR decoder of its own
 * (ML Kit's is a Play Services download, not the platform), so the frames go to ZXing's core jar, the plain
 * Java decoder, and nothing else of ZXing is used.
 *
 * ponytail: the old android.hardware.Camera API, deprecated but on every phone and a third of camera2's code
 * for one preview and one frame callback; move to camera2 if a phone ships without the HAL shim.
 */
final class QrScanner implements TextureView.SurfaceTextureListener {
    interface Listener {
        void onCode(String text);

        void onCameraFailed();
    }

    private final Activity activity;
    private final TextureView view;
    private final Listener listener;
    private final QRCodeReader reader = new QRCodeReader();
    private final Map<DecodeHintType, Object> hints = new EnumMap<>(DecodeHintType.class);
    private HandlerThread thread;
    private Handler handler;
    private Camera camera;
    private int width, height;
    private volatile boolean running;

    QrScanner(Activity activity, TextureView view, Listener listener) {
        this.activity = activity;
        this.view = view;
        this.listener = listener;
        hints.put(DecodeHintType.POSSIBLE_FORMATS, Collections.singletonList(BarcodeFormat.QR_CODE));
        view.setSurfaceTextureListener(this);
    }

    void start() {
        if (running)
            return;
        running = true;
        thread = new HandlerThread("zh-qr");
        thread.start();
        handler = new Handler(thread.getLooper());
        if (view.isAvailable())
            open(view.getSurfaceTexture());
    }

    void stop() {
        running = false;
        if (handler != null) {
            handler.post(new Runnable() {
                @Override
                public void run() {
                    if (camera != null) {
                        camera.setPreviewCallback(null);
                        camera.stopPreview();
                        camera.release();
                        camera = null;
                    }
                }
            });
            thread.quitSafely();
            handler = null;
        }
    }

    private void open(final SurfaceTexture surface) {
        final int rotation = activity.getDisplay() != null ? activity.getDisplay().getRotation() : Surface.ROTATION_90;
        final int viewWidth = view.getWidth(), viewHeight = view.getHeight();
        handler.post(new Runnable() {
            @Override
            public void run() {
                try {
                    int id = 0;
                    Camera.CameraInfo info = new Camera.CameraInfo();
                    for (int i = 0; i < Camera.getNumberOfCameras(); i++) {
                        Camera.getCameraInfo(i, info);
                        if (info.facing == Camera.CameraInfo.CAMERA_FACING_BACK) {
                            id = i;
                            break;
                        }
                    }
                    Camera.getCameraInfo(id, info);
                    camera = Camera.open(id);
                    Camera.Parameters p = camera.getParameters();
                    Camera.Size best = null;
                    for (Camera.Size s : p.getSupportedPreviewSizes())
                        if (s.width <= 1920 && s.height <= 1080 && (best == null || s.width * s.height > best.width * best.height))
                            best = s;
                    if (best != null)
                        p.setPreviewSize(best.width, best.height);
                    if (p.getSupportedFocusModes().contains(Camera.Parameters.FOCUS_MODE_CONTINUOUS_PICTURE))
                        p.setFocusMode(Camera.Parameters.FOCUS_MODE_CONTINUOUS_PICTURE);
                    camera.setParameters(p);
                    Camera.Size size = camera.getParameters().getPreviewSize();
                    width = size.width;
                    height = size.height;
                    int degrees = rotation * 90;
                    final int turn = (info.orientation - degrees + 360) % 360;
                    camera.setDisplayOrientation(turn);
                    camera.setPreviewTexture(surface);
                    camera.startPreview();
                    final boolean sideways = turn % 180 != 0;
                    activity.runOnUiThread(new Runnable() {
                        @Override
                        public void run() {
                            crop(viewWidth, viewHeight, sideways ? height : width, sideways ? width : height);
                        }
                    });
                    next();
                } catch (Exception e) {
                    if (camera != null) {
                        camera.release();
                        camera = null;
                    }
                    activity.runOnUiThread(new Runnable() {
                        @Override
                        public void run() {
                            listener.onCameraFailed();
                        }
                    });
                }
            }
        });
    }

    /** Fills the viewfinder with the middle of the picture rather than stretching it. */
    private void crop(int viewWidth, int viewHeight, int pictureWidth, int pictureHeight) {
        if (viewWidth == 0 || viewHeight == 0 || pictureWidth == 0 || pictureHeight == 0)
            return;
        float sx = viewWidth / (float) pictureWidth, sy = viewHeight / (float) pictureHeight, s = Math.max(sx, sy);
        Matrix m = new Matrix();
        m.setScale(s / sx, s / sy, viewWidth / 2f, viewHeight / 2f);
        view.setTransform(m);
    }

    /** One frame at a time: decode on this thread, then ask for the next. */
    private void next() {
        if (!running || camera == null)
            return;
        camera.setOneShotPreviewCallback(new Camera.PreviewCallback() {
            @Override
            public void onPreviewFrame(byte[] data, Camera c) {
                final String text = decode(data);
                // Any other code in view (a URL on the same screen) is passed over, and the camera keeps looking.
                if (text != null && text.trim().toLowerCase(java.util.Locale.ROOT).startsWith("zhr-transfer://")) {
                    activity.runOnUiThread(new Runnable() {
                        @Override
                        public void run() {
                            if (running)
                                listener.onCode(text);
                        }
                    });
                } else {
                    next();
                }
            }
        });
    }

    private String decode(byte[] nv21) {
        if (nv21 == null || nv21.length < width * height)
            return null;
        try {
            Result r = reader.decode(new BinaryBitmap(new HybridBinarizer(
                new PlanarYUVLuminanceSource(nv21, width, height, 0, 0, width, height, false))), hints);
            return r.getText();
        } catch (ReaderException e) {
            return null;
        } finally {
            reader.reset();
        }
    }

    @Override
    public void onSurfaceTextureAvailable(SurfaceTexture surface, int w, int h) {
        if (running)
            open(surface);
    }

    @Override
    public void onSurfaceTextureSizeChanged(SurfaceTexture surface, int w, int h) {}

    @Override
    public boolean onSurfaceTextureDestroyed(SurfaceTexture surface) {
        stop();
        return true;
    }

    @Override
    public void onSurfaceTextureUpdated(SurfaceTexture surface) {}
}
