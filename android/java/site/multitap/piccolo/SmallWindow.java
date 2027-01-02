package site.multitap.piccolo;

import android.app.Activity;
import android.app.PictureInPictureParams;
import android.content.pm.PackageManager;
import android.os.Build;
import android.util.Log;
import android.util.Rational;

// Android's picture-in-picture, for PiccoloActivity: leaving piccolo on a TV while
// others play from their devices leaves the game's picture in a small window.
// Every Android loads this class, but only `enter` uses what one from before 8
// lacks: ask `supported` first.
final class SmallWindow {
    private static final String TAG = "piccolo";
    // The shapes Android takes, 1:2.39 to 2.39:1, in thousandths of the height.
    private static final int NARROWEST = 419;
    private static final int WIDEST = 2389;

    private SmallWindow() {
    }

    // Only on a TV, and only if the TV says it has it: some older than Android 14
    // do (the SHIELD), though Android's documentation says none does.
    static boolean supported(Activity activity) {
        PackageManager packages = activity.getPackageManager();
        return Build.VERSION.SDK_INT >= 26 && packages.hasSystemFeature(PackageManager.FEATURE_LEANBACK)
            && packages.hasSystemFeature(PackageManager.FEATURE_PICTURE_IN_PICTURE);
    }

    // `shape`: the picture's width, in thousandths of its height. Refused (logged),
    // piccolo goes behind the other apps as always.
    static void enter(Activity activity, int shape) {
        try {
            Rational ratio = new Rational(Math.max(NARROWEST, Math.min(WIDEST, shape)), 1000);
            PictureInPictureParams params = new PictureInPictureParams.Builder().setAspectRatio(ratio).build();
            if (!activity.enterPictureInPictureMode(params)) {
                Log.w(TAG, "small window: Android refused it");
            }
        } catch (Exception e) {
            Log.w(TAG, "small window: " + e);
        }
    }
}
