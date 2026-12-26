// The window, and behind it the film: the program draws the first (NativeActivity), the video decoder the second (a
// SurfaceView), so a picture goes from the decoder to the display without passing through the program, HDR included.
// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.mortaljinx.mortalfin;

import android.app.NativeActivity;
import android.content.Context;
import android.graphics.Color;
import android.graphics.PixelFormat;
import android.graphics.Region;
import android.graphics.drawable.ColorDrawable;
import android.media.AudioAttributes;
import android.media.AudioDeviceInfo;
import android.media.AudioFormat;
import android.media.AudioManager;
import android.media.AudioTimestamp;
import android.media.AudioTrack;
import android.media.MediaCodecInfo;
import android.media.MediaCodecList;
import android.os.Bundle;
import android.util.Log;
import android.view.Display;
import android.view.Gravity;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowManager;
import android.widget.FrameLayout;
import java.nio.ByteBuffer;

public class MortalfinActivity extends NativeActivity implements SurfaceHolder.Callback {
    static {
        System.loadLibrary("mortalfin");
    }

    // A SurfaceView tells the system that the window has nothing to show where it is, going by the views on top of it: here
    // there are none, the program draws the window itself, and the whole of it would be left out of the picture.
    private static final class Holder extends FrameLayout {
        Holder(Context context) {
            super(context);
        }

        @Override
        public void requestTransparentRegion(View child) {
        }

        @Override
        public boolean gatherTransparentRegion(Region region) {
            if (region != null) {
                region.setEmpty();
            }
            return true;
        }
    }

    private SurfaceView video;
    private FrameLayout root;

    // null: the surface goes, and is not used any more when this returns
    private static native void videoSurface(Surface surface);

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        // Where the program draws nothing, the film shows. A window whose surface is taken loses the format asked for here when
        // it is attached (ViewRootImpl's TakenSurfaceHolder sets UNKNOWN) and falls back on what its background suggests; an
        // opaque window hides the film's layer altogether. So: a clear background, and the format again once attached.
        getWindow().setBackgroundDrawable(new ColorDrawable(Color.TRANSPARENT));
        getWindow().setFormat(PixelFormat.TRANSLUCENT);
        root = new Holder(this);
        video = new SurfaceView(this);
        video.setFocusable(false);
        video.getHolder().addCallback(this);
        root.addView(video, new FrameLayout.LayoutParams(-1, -1, Gravity.CENTER));
        setContentView(root);
    }

    @Override
    public void onAttachedToWindow() {
        super.onAttachedToWindow();
        getWindow().setFormat(PixelFormat.TRANSLUCENT);
        Log.i("Mortalfin", "window format " + getWindow().getAttributes().format + " (-3: see-through)");
    }

    // The film's shape: the largest rectangle of it in the middle of the screen
    public void videoShape(final float aspect) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                int w = root.getWidth(), h = root.getHeight();
                if (w <= 0 || h <= 0 || !(aspect > 0.1f)) {
                    return;
                }
                if (aspect * h > w) {
                    h = Math.round(w / aspect);
                } else {
                    w = Math.round(h * aspect);
                }
                video.setLayoutParams(new FrameLayout.LayoutParams(w, h, Gravity.CENTER));
            }
        });
    }

    private final Runnable modeReset = new Runnable() {
        @Override
        public void run() {
            setMode(0);
        }
    };

    private void setMode(int id) {
        WindowManager.LayoutParams lp = getWindow().getAttributes();
        if (lp.preferredDisplayModeId != id) {
            lp.preferredDisplayModeId = id;
            getWindow().setAttributes(lp);
        }
    }

    // Puts the display on a refresh rate the film's pictures divide evenly into, at the size it has now; 0 gives the usual
    // one back, a moment later in case another film follows. Returns the rate it is changing to, 0 when it stays as it is.
    public float matchRefresh(final float fps) {
        final Display display = getWindowManager().getDefaultDisplay();
        if (fps < 1.0f) {
            runOnUiThread(new Runnable() {
                @Override
                public void run() {
                    root.removeCallbacks(modeReset);
                    root.postDelayed(modeReset, 1500);
                }
            });
            return 0.0f;
        }
        final Display.Mode now = display.getMode();
        Display.Mode best = null;
        float bestScore = 1.0e9f;
        for (Display.Mode m : display.getSupportedModes()) {
            if (m.getPhysicalWidth() != now.getPhysicalWidth() || m.getPhysicalHeight() != now.getPhysicalHeight()) {
                continue;
            }
            float times = Math.round(m.getRefreshRate() / fps);
            if (times < 1.0f) {
                continue;
            }
            float off = Math.abs(m.getRefreshRate() - times * fps) / (times * fps);
            // 24.000 will do for 23.976, but the exact one is better; of two as good, the faster (the menus move better)
            float score = Math.round(off * 4000.0f) * 1000.0f - m.getRefreshRate();
            if (off < 0.002f && score < bestScore) {
                bestScore = score;
                best = m;
            }
        }
        final Display.Mode pick = best;
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                root.removeCallbacks(modeReset);
                if (pick != null) {
                    setMode(pick.getModeId());
                }
            }
        });
        return pick != null && pick.getModeId() != now.getModeId() ? pick.getRefreshRate() : 0.0f;
    }

    public float refreshRate() {
        return getWindowManager().getDefaultDisplay().getRefreshRate();
    }

    // What the display takes: bit 0 HDR10, bit 1 Dolby Vision, bit 2 HLG
    public int displayHdr() {
        int bits = 0;
        Display.HdrCapabilities caps = getWindowManager().getDefaultDisplay().getHdrCapabilities();
        if (caps != null) {
            for (int type : caps.getSupportedHdrTypes()) {
                bits |= type == Display.HdrCapabilities.HDR_TYPE_HDR10 ? 1
                    : type == Display.HdrCapabilities.HDR_TYPE_DOLBY_VISION ? 2
                    : type == Display.HdrCapabilities.HDR_TYPE_HLG ? 4 : 0;
            }
        }
        return bits;
    }

    // ---- which kinds of video a decoder chip here takes ----

    private MediaCodecInfo[] codecs;

    public synchronized String videoDecoder(String mime, int width, int height, int bits) {
        if (codecs == null) {
            codecs = new MediaCodecList(MediaCodecList.REGULAR_CODECS).getCodecInfos();
        }
        String doubtful = "";
        for (MediaCodecInfo info : codecs) {
            if (info.isEncoder() || !info.isHardwareAccelerated() || info.getName().endsWith(".secure")) {
                continue;
            }
            for (String type : info.getSupportedTypes()) {
                if (!type.equalsIgnoreCase(mime)) {
                    continue;
                }
                try {
                    MediaCodecInfo.CodecCapabilities caps = info.getCapabilitiesForType(type);
                    if (caps.isFeatureRequired(MediaCodecInfo.CodecCapabilities.FEATURE_SecurePlayback)) {
                        continue;
                    }
                    MediaCodecInfo.VideoCapabilities v = caps.getVideoCapabilities();
                    boolean size = v == null || v.isSizeSupported((width + 1) & ~1, (height + 1) & ~1);
                    boolean depth = bits <= 8;
                    for (MediaCodecInfo.CodecProfileLevel p : caps.profileLevels) {
                        depth |= tenBit(mime, p.profile);
                    }
                    if (size && depth) {
                        return info.getName();
                    }
                    doubtful = "?" + info.getName();
                } catch (RuntimeException e) {
                    Log.w("Mortalfin", "decoder " + info.getName() + ": " + e);
                }
            }
        }
        return doubtful;
    }

    private static boolean tenBit(String mime, int profile) {
        switch (mime) {
            case "video/avc":
                return profile == MediaCodecInfo.CodecProfileLevel.AVCProfileHigh10;
            case "video/hevc":
                return profile == MediaCodecInfo.CodecProfileLevel.HEVCProfileMain10
                    || profile == MediaCodecInfo.CodecProfileLevel.HEVCProfileMain10HDR10
                    || profile == MediaCodecInfo.CodecProfileLevel.HEVCProfileMain10HDR10Plus;
            case "video/x-vnd.on2.vp9":
                return profile == MediaCodecInfo.CodecProfileLevel.VP9Profile2
                    || profile == MediaCodecInfo.CodecProfileLevel.VP9Profile2HDR
                    || profile == MediaCodecInfo.CodecProfileLevel.VP9Profile2HDR10Plus;
            case "video/av01":
                return profile == MediaCodecInfo.CodecProfileLevel.AV1ProfileMain10
                    || profile == MediaCodecInfo.CodecProfileLevel.AV1ProfileMain10HDR10
                    || profile == MediaCodecInfo.CodecProfileLevel.AV1ProfileMain10HDR10Plus;
            default:
                return false;
        }
    }

    // ---- sound that goes out as it is in the file (sound_pass.cpp) ----

    private static final AudioAttributes FILM = new AudioAttributes.Builder()
        .setUsage(AudioAttributes.USAGE_MEDIA).setContentType(AudioAttributes.CONTENT_TYPE_MOVIE).build();
    private AudioTrack sound;
    private final AudioTimestamp soundAt = new AudioTimestamp();

    private static AudioFormat soundFormat(int encoding, int rate, int mask) {
        return new AudioFormat.Builder().setEncoding(encoding).setSampleRate(rate).setChannelMask(mask).build();
    }

    private static boolean direct(int encoding, int rate, int mask) {
        try {
            return AudioTrack.isDirectPlaybackSupported(soundFormat(encoding, rate, mask), FILM);
        } catch (RuntimeException e) {
            return false;
        }
    }

    private static int soundBit(int encoding) {
        switch (encoding) {
            case AudioFormat.ENCODING_AC3: return 1;
            case AudioFormat.ENCODING_E_AC3: return 2;
            case AudioFormat.ENCODING_E_AC3_JOC: return 4;
            case AudioFormat.ENCODING_DTS: return 8;
            case AudioFormat.ENCODING_DTS_HD: return 16;
            case AudioFormat.ENCODING_DOLBY_TRUEHD: return 32;
            default: return 0;
        }
    }

    // Bits 0-5: what the soundbar or receiver takes; 6-8: the pipes for IEC 61937 bursts (48 kHz x2, 192 kHz x2, 192 kHz x8)
    public int soundFormats() {
        final int five = AudioFormat.CHANNEL_OUT_5POINT1, seven = AudioFormat.CHANNEL_OUT_7POINT1_SURROUND;
        int bits = 0;
        AudioManager manager = (AudioManager) getSystemService(Context.AUDIO_SERVICE);
        for (AudioDeviceInfo d : manager.getDevices(AudioManager.GET_DEVICES_OUTPUTS)) {
            int type = d.getType();
            if (type != AudioDeviceInfo.TYPE_HDMI && type != AudioDeviceInfo.TYPE_HDMI_ARC && type != 29 // TYPE_HDMI_EARC
                && type != AudioDeviceInfo.TYPE_LINE_DIGITAL) {
                continue;
            }
            StringBuilder listed = new StringBuilder();
            for (int e : d.getEncodings()) {
                bits |= soundBit(e);
                listed.append(' ').append(e);
            }
            Log.i("Mortalfin", "SOUND: output " + d.getProductName() + ", type " + type + ", encodings" + listed);
        }
        int[] kinds = { AudioFormat.ENCODING_AC3, AudioFormat.ENCODING_E_AC3, AudioFormat.ENCODING_E_AC3_JOC,
            AudioFormat.ENCODING_DTS, AudioFormat.ENCODING_DTS_HD, AudioFormat.ENCODING_DOLBY_TRUEHD };
        int open = 0;
        for (int e : kinds) {
            boolean eight = e == AudioFormat.ENCODING_DTS_HD || e == AudioFormat.ENCODING_DOLBY_TRUEHD;
            if (direct(e, 48000, eight ? seven : five) || direct(e, 48000, five)) {
                open |= soundBit(e);
            }
        }
        Log.i("Mortalfin", "SOUND: listed " + bits + ", opened directly " + open);
        bits |= open;
        if (direct(AudioFormat.ENCODING_IEC61937, 48000, AudioFormat.CHANNEL_OUT_STEREO)) {
            bits |= 64;
        }
        if (direct(AudioFormat.ENCODING_IEC61937, 192000, AudioFormat.CHANNEL_OUT_STEREO)) {
            bits |= 128;
        }
        if (direct(AudioFormat.ENCODING_IEC61937, 192000, seven)) {
            bits |= 256;
        }
        return bits;
    }

    public boolean soundOpen(int encoding, int rate, int mask, int bytesPerSecond) {
        soundControl(3);
        try {
            int least = AudioTrack.getMinBufferSize(rate, mask, encoding);
            int size = Math.max(least, bytesPerSecond / 4); // a quarter of a second
            if (encoding == AudioFormat.ENCODING_IEC61937) {
                size = (size + 61439) / 61440 * 61440; // whole frames, and whole bursts
            }
            AudioTrack t = new AudioTrack.Builder().setAudioAttributes(FILM).setAudioFormat(soundFormat(encoding, rate, mask))
                .setTransferMode(AudioTrack.MODE_STREAM).setBufferSizeInBytes(size).build();
            if (t.getState() != AudioTrack.STATE_INITIALIZED) {
                t.release();
                Log.i("Mortalfin", "SOUND: encoding " + encoding + " at " + rate + " Hz would not start");
                return false;
            }
            sound = t;
            Log.i("Mortalfin", "SOUND: encoding " + encoding + " at " + rate + " Hz open, buffer " + size + " bytes");
            return true;
        } catch (RuntimeException e) {
            Log.i("Mortalfin", "SOUND: encoding " + encoding + " at " + rate + " Hz: " + e);
            return false;
        }
    }

    public int soundWrite(ByteBuffer data, int size) {
        data.position(0);
        data.limit(size);
        int n = sound.write(data, size, AudioTrack.WRITE_NON_BLOCKING);
        data.clear();
        return n;
    }

    // 0 wait, 1 play, 2 wait and forget what is in it, 3 close
    public void soundControl(int what) {
        if (sound == null) {
            return;
        }
        try {
            if (what == 1) {
                sound.play();
                return;
            }
            sound.pause();
            if (what >= 2) {
                sound.flush();
            }
        } catch (IllegalStateException e) {
            Log.i("Mortalfin", "SOUND: " + e);
        }
        if (what == 3) {
            sound.release();
            sound = null;
        }
    }

    // The frame heard and when (System.nanoTime's clock), if the output says so; then the frame it has got to
    public void soundTime(long[] out) {
        boolean known = sound.getTimestamp(soundAt);
        out[0] = known ? soundAt.framePosition : 0;
        out[1] = known ? soundAt.nanoTime : 0;
        out[2] = sound.getPlaybackHeadPosition() & 0xffffffffL;
    }

    @Override
    public void surfaceCreated(SurfaceHolder holder) {
        if (video != null && holder == video.getHolder()) {
            videoSurface(holder.getSurface());
        } else {
            super.surfaceCreated(holder);
        }
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        if (video == null || holder != video.getHolder()) {
            super.surfaceChanged(holder, format, width, height);
        }
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder holder) {
        if (video != null && holder == video.getHolder()) {
            videoSurface(null);
        } else {
            super.surfaceDestroyed(holder);
        }
    }

    @Override
    public void surfaceRedrawNeeded(SurfaceHolder holder) {
        if (video == null || holder != video.getHolder()) {
            super.surfaceRedrawNeeded(holder);
        }
    }
}
