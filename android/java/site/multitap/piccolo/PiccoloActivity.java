package site.multitap.piccolo;

import android.content.Context;
import android.content.Intent;
import android.content.res.Configuration;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.Settings;
import android.util.DisplayMetrics;
import android.util.Log;
import android.view.Display;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.View;

import java.io.File;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.atomic.AtomicInteger;

import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

// piccolo's activity: SDL's activity with SDL3 linked statically into
// libmain.so, so only "main" is loaded. The display mode selection for
// Android TV (resolution + refresh rate) will live here too.
//
// Storage access was settled by StartActivity before this one started. With
// access, piccolo's folder is /sdcard/piccolo (it survives uninstalling): this
// class tells the native side through the environment variable
// MULTITAP_DATA_DIR (read by frontends-common app_paths), set before SDL_main
// runs. Without access it's the app's Android/media folder.
public class PiccoloActivity extends SDLActivity {
    private static final String TAG = "piccolo";

    // From piccolo (piccolo_window_gamepad_back): a menu or a window is up (1) or not (0).
    private static final int COMMAND_GAMEPAD_BACK = 0x8001;
    private boolean menus_up = false;
    private boolean back_taken = false;   // the BACK held now went to the app as the system's
    // From piccolo (piccolo_window_apply): SETTINGS > VIDEO > DISPLAY > FULLSCREEN TYPE is NATIVE PANEL (1) or STANDARD (0).
    private static final int COMMAND_NATIVE_PANEL = 0x8002;
    private boolean native_panel = false;
    // What applyNativePanel did last (it runs again only when this would change).
    private boolean native_applied = false;
    private int native_width = 0;          // the fixed buffer size; 0: the layout's
    private int native_height = 0;
    private int native_layout_width = 0;   // the layout's size it was based on
    private int native_layout_height = 0;

    @Override
    protected boolean onUnhandledMessage(int command, Object param) {
        if (command == COMMAND_GAMEPAD_BACK && param instanceof Integer) {
            menus_up = (Integer) param != 0;
            return true;
        }
        if (command == COMMAND_NATIVE_PANEL && param instanceof Integer) {
            native_panel = (Integer) param != 0;
            applyNativePanel();
            return true;
        }
        return super.onUnhandledMessage(command, param);
    }

    // Our surface: touches stay right with a fixed buffer size (PiccoloSurface).
    @Override
    protected SDLSurface createSDLSurface(Context context) {
        return new PiccoloSurface(context);
    }

    // FULLSCREEN TYPE > NATIVE PANEL (Andrés, 2026-12-04): with Android's size
    // overridden (`wm size 1920x1080` on the SHIELD Portable, whose panel is
    // 1440x810), Android lays everything out at that size and the compositor
    // scales it to the panel: piccolo would draw at 1080p and be scaled down,
    // which spoils scanline shaders. With NATIVE PANEL, the surface's buffer
    // is the panel's size (SurfaceHolder.setFixedSize, the view's shape kept)
    // while Android stays at its override; SDL reports the buffer's size, so
    // piccolo's swapchain and UI scale follow. Off by default.
    //
    // The panel's size in the display's current orientation and the size
    // Android lays out at: {panel w, panel h, display w, display h}; null when
    // it can't be known (before Android 6, Display.Mode).
    private int[] panelAndDisplaySize() {
        if (Build.VERSION.SDK_INT < 23) {
            return null;
        }
        try {
            Display display = getWindowManager().getDefaultDisplay();
            Display.Mode mode = display.getMode();
            DisplayMetrics real = new DisplayMetrics();
            display.getRealMetrics(real);
            int longSide = Math.max(mode.getPhysicalWidth(), mode.getPhysicalHeight());
            int shortSide = Math.min(mode.getPhysicalWidth(), mode.getPhysicalHeight());
            boolean wide = real.widthPixels >= real.heightPixels;
            return new int[] { wide ? longSide : shortSide, wide ? shortSide : longSide, real.widthPixels, real.heightPixels };
        } catch (Exception e) {
            Log.w(TAG, "native panel: can't read the display's mode: " + e);
            return null;
        }
    }

    // From piccolo (piccolo_window_panel_differs, SDL's thread): Android lays
    // out at another size than the panel's, so NATIVE PANEL can do
    // something (DISPLAY is on the menu only then).
    public boolean panelDiffers() {
        int[] size = panelAndDisplaySize();
        return size != null && (size[0] != size[2] || size[1] != size[3]);
    }

    // The surface's buffer at the panel's size (NATIVE PANEL and the sizes
    // differ) or the view's (otherwise). On the UI thread: when piccolo says
    // FULLSCREEN TYPE changed, and when the view turns or is resized.
    void applyNativePanel() {
        // The base is the layout's size (the surface's parent), never the
        // surface's: a SurfaceView measures itself to a fixed size, so
        // basing on it shrank it again each time (X1, 2026-12-04: 109x62 ...
        // 2x2, black). PiccoloSurface also asks to fill its parent.
        View parent = mSurface != null && mSurface.getParent() instanceof View ? (View) mSurface.getParent() : null;
        int layoutWidth = parent != null ? parent.getWidth() : 0;
        int layoutHeight = parent != null ? parent.getHeight() : 0;
        if (layoutWidth <= 0 || layoutHeight <= 0) {
            return;   // not laid out yet: onSizeChanged comes later
        }
        int[] size = panelAndDisplaySize();
        boolean differs = size != null && (size[0] != size[2] || size[1] != size[3]);
        int width = 0;    // 0: the layout's size (setSizeFromLayout)
        int height = 0;
        String why = native_panel ? "the sizes match" : "FULLSCREEN TYPE is STANDARD";
        if (native_panel && differs) {
            // The panel's pixels per Android's, on the short side (the layout keeps its shape).
            float factor = (float) Math.min(size[0], size[1]) / (float) Math.min(size[2], size[3]);
            width = Math.max(1, Math.round(layoutWidth * factor));
            height = Math.max(1, Math.round(layoutHeight * factor));
            // Never below half the layout's size: a wrong size would leave a
            // blank screen, and no real override goes that far.
            if (width * 2 < layoutWidth || height * 2 < layoutHeight) {
                why = "refused: " + width + "x" + height + " is under half the layout's size";
                width = 0;
                height = 0;
            }
        }
        // Only when something changes (every layout pass may come here).
        if (native_applied && width == native_width && height == native_height && layoutWidth == native_layout_width
            && layoutHeight == native_layout_height) {
            return;
        }
        native_applied = true;
        native_width = width;
        native_height = height;
        native_layout_width = layoutWidth;
        native_layout_height = layoutHeight;
        String sizes = size == null ? "panel unknown" : ("panel " + size[0] + "x" + size[1] + ", Android at " + size[2] + "x" + size[3]);
        if (width == 0) {
            mSurface.getHolder().setSizeFromLayout();
            Log.i(TAG, "native panel: " + sizes + ", layout " + layoutWidth + "x" + layoutHeight + ": not applied (" + why + ")");
            return;
        }
        mSurface.getHolder().setFixedSize(width, height);
        Log.i(TAG, "native panel: " + sizes + ", layout " + layoutWidth + "x" + layoutHeight + " drawn at " + width + "x" + height
                   + ": applied");
    }

    // BACK on a gamepad (the SHIELD's) is Android's back: with a menu or a window
    // up it closes it at once, whatever it is bound to (Andrés, 2026-12-02), as
    // the system's does. SDL would make it the gamepad's SELECT; a gamepad's real
    // SELECT (KEYCODE_BUTTON_SELECT) stays that. In the game it's the button.
    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        int source = event.getSource();
        boolean gamepad = (source & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
                          || (source & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK;
        if (event.getKeyCode() == KeyEvent.KEYCODE_BACK && gamepad && !mBrokenLibraries) {
            if (event.getAction() == KeyEvent.ACTION_DOWN) {
                if (event.getRepeatCount() == 0) {
                    back_taken = menus_up;
                    if (back_taken) {
                        onNativeKeyDown(KeyEvent.KEYCODE_BACK);
                    }
                }
                if (back_taken) {
                    return true;
                }
            } else if (event.getAction() == KeyEvent.ACTION_UP && back_taken) {
                back_taken = false;
                onNativeKeyUp(KeyEvent.KEYCODE_BACK);
                return true;
            }
        }
        return super.dispatchKeyEvent(event);
    }

    // --- The notification, and behind the other apps (piccolo's app_background.h) ---

    private static volatile boolean ending = false;   // a quit is on its way to piccolo (SDL's thread reads it)
    // What the notification says, while piccolo wants one. With a game it shows
    // at once. Without one (a device is connected) only behind the other apps:
    // SDL pauses for the notification shade or a dialog too, with piccolo still
    // on the screen, so it waits for the activity to be paused as well (onPause).
    private Runnable notice = null;
    private boolean resumed = false;

    // From piccolo (android_activity_keep_alive, SDL's thread): the notification
    // and its service (KeepAliveService), or what they say now. UTF-8 bytes: a
    // game's name may have characters JNI's own strings can't carry.
    public boolean keepAlive(byte[] title, byte[] text, byte[] show, byte[] pause, byte[] quit, boolean resumes, boolean awake,
                             final boolean at_once) {
        final KeepAliveService.Notice shown = new KeepAliveService.Notice();
        shown.title = new String(title, StandardCharsets.UTF_8);
        shown.text = new String(text, StandardCharsets.UTF_8);
        shown.show = new String(show, StandardCharsets.UTF_8);
        shown.pause = new String(pause, StandardCharsets.UTF_8);
        shown.quit = new String(quit, StandardCharsets.UTF_8);
        shown.resumes = resumes;
        shown.awake = awake;
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (shown.pause.isEmpty()) {
                    pause_asked.set(ASKED_NOTHING);
                }
                notice = new Runnable() {
                    @Override
                    public void run() {
                        KeepAliveService.keep(PiccoloActivity.this, shown);
                    }
                };
                if ((at_once || !resumed) && !isDestroyed()) {
                    notice.run();
                }
            }
        });
        return true;
    }

    // From piccolo (android_activity_let_go).
    public boolean letGo() {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                notice = null;
                pause_asked.set(ASKED_NOTHING);   // pressed as piccolo came back: not for the next time
                KeepAliveService.letGo();
            }
        });
        return true;
    }

    // The notification's PAUSE or RESUME, until piccolo's loop takes it (SDL's
    // thread): the last one pressed counts.
    private static final int ASKED_NOTHING = 0;
    private static final int ASKED_PAUSE = 1;
    private static final int ASKED_RESUME = 2;
    private static final AtomicInteger pause_asked = new AtomicInteger(ASKED_NOTHING);

    static void pauseFromNotification(boolean resume) {
        pause_asked.set(resume ? ASKED_RESUME : ASKED_PAUSE);
    }

    public boolean takePauseAsked() {
        return pause_asked.compareAndSet(ASKED_PAUSE, ASKED_NOTHING);
    }

    public boolean takeResumeAsked() {
        return pause_asked.compareAndSet(ASKED_RESUME, ASKED_NOTHING);
    }

    // The small window on a TV (SmallWindow): the picture's shape while leaving
    // piccolo should leave one, 0 while it shouldn't.
    private volatile int small_shape = 0;
    private volatile boolean small_shown = false;

    // From piccolo (android_activity_small_window_wanted). False: this device has none.
    public boolean smallWindowWanted(int shape) {
        small_shape = shape;
        return SmallWindow.supported(this);
    }

    // From piccolo (android_activity_small_window_shown).
    public boolean smallWindowShown() {
        return small_shown;
    }

    // The user leaves (HOME, another app's card): Android asks here, just before.
    @Override
    protected void onUserLeaveHint() {
        super.onUserLeaveHint();
        int shape = small_shape;
        if (shape > 0 && SmallWindow.supported(this)) {
            SmallWindow.enter(this, shape);
        }
    }

    @Override
    public void onPictureInPictureModeChanged(boolean shown, Configuration configuration) {
        super.onPictureInPictureModeChanged(shown, configuration);
        small_shown = shown;
    }

    @Override
    protected void onResume() {
        resumed = true;
        super.onResume();
    }

    @Override
    protected void onPause() {
        resumed = false;
        super.onPause();
        if (notice != null) {
            notice.run();
        }
    }

    // From piccolo (android_activity_asleep): SDL was told of the pause and there
    // is nothing newer for it, so its events bring nothing.
    public boolean asleep() {
        return !ending && mCurrentNativeState == NativeState.PAUSED;
    }

    // From piccolo (android_activity_to_front).
    public boolean toFront() {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                try {
                    Intent front = new Intent(PiccoloActivity.this, PiccoloActivity.class);
                    front.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
                    getApplicationContext().startActivity(front);
                } catch (Exception e) {
                    Log.w(TAG, "background: can't come back by itself: " + e);
                }
            }
        });
        return true;
    }

    // The notification's QUIT: piccolo ends as with its own QUIT (the game's
    // state saved), and SDL then finishes the activity.
    static void quitFromNotification() {
        if (mSingleton == null || mSDLThread == null) {
            KeepAliveService.letGo();
            return;
        }
        ending = true;
        nativeSendQuit();
    }

    @Override
    protected void onDestroy() {
        ending = true;
        notice = null;
        super.onDestroy();   // waits for piccolo to end
        KeepAliveService.letGo();
    }

    @Override
    protected String[] getLibraries() {
        return new String[] { "main" };
    }

    // A piccolo:// link that opened the app (StartActivity passes it on):
    // the native side finds it among the arguments (app_links_from_args).
    @Override
    protected String[] getArguments() {
        String link = link(getIntent());
        return link != null ? new String[] { link } : new String[0];
    }

    // Already running (singleInstance): the link comes as a dropped file
    // (SDL_EVENT_DROP_FILE; main.cpp hands it to app_links).
    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
        String link = link(intent);
        if (link != null) {
            SDLActivity.onNativeDropFile(link);
        }
    }

    // From piccolo (piccolo_window_can_share): some app takes a shared text.
    // Android TV usually has none, and its share sheet then opens empty or not at all.
    public boolean canShareText() {
        try {
            Intent send = new Intent(Intent.ACTION_SEND);
            send.setType("text/plain");
            return !getPackageManager().queryIntentActivities(send, 0).isEmpty();
        } catch (Exception e) {
            Log.w(TAG, "share check: " + e);
            return false;
        }
    }

    // From piccolo (piccolo_window_share_text): Android's share sheet with a
    // text (REMOTE PLAY > INVITE's link). SDL has no way to it. Called from
    // SDL's thread: the sheet opens on the UI thread. False when nothing takes
    // the text (canShareText): piccolo copies it instead.
    public boolean shareText(final String text) {
        if (!canShareText()) {
            return false;
        }
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                try {
                    Intent send = new Intent(Intent.ACTION_SEND);
                    send.setType("text/plain");
                    send.putExtra(Intent.EXTRA_TEXT, text);
                    startActivity(Intent.createChooser(send, null));
                } catch (Exception e) {
                    Log.w(TAG, "share sheet: " + e);
                }
            }
        });
        return true;
    }

    // From piccolo (piccolo_window_has_keyboard): a real keyboard, with letters. Not
    // Android's own virtual one, a gamepad that says it has keys, nor the power and volume keys.
    public boolean hasKeyboard() {
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice device = InputDevice.getDevice(id);
            if (device == null || device.isVirtual() || device.supportsSource(InputDevice.SOURCE_GAMEPAD)) {
                continue;
            }
            if (device.supportsSource(InputDevice.SOURCE_KEYBOARD)
                && device.getKeyboardType() == InputDevice.KEYBOARD_TYPE_ALPHABETIC) {
                return true;
            }
        }
        return false;
    }

    // The device's name as Settings > About shows it (Settings.Global
    // DEVICE_NAME, API 25; read by its key, "device_name", which builds
    // before 25 may have too), else the model ("SHIELD Portable").
    private String deviceName() {
        String name = null;
        try {
            name = Settings.Global.getString(getContentResolver(), "device_name");
        } catch (Exception e) {
            Log.w(TAG, "can't read the device name: the model is used");
        }
        if (name == null || name.trim().isEmpty()) {
            name = Build.MODEL;
        }
        return name != null ? name.trim() : "";
    }

    // A gamepad that is part of the device (a handheld's). Android says so since
    // 10 (API 29); before that, no answer.
    private static boolean hasBuiltInGamepad() {
        if (Build.VERSION.SDK_INT < 29) {
            return false;
        }
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice device = InputDevice.getDevice(id);
            if (device == null || device.isVirtual() || device.isExternal()) {
                continue;
            }
            // Sticks and an A button: some phones' own sensors claim to be gamepads.
            boolean gamepad = device.supportsSource(InputDevice.SOURCE_GAMEPAD)
                              && device.supportsSource(InputDevice.SOURCE_JOYSTICK);
            if (gamepad && device.hasKeys(KeyEvent.KEYCODE_BUTTON_A)[0]) {
                Log.i(TAG, "built-in gamepad: " + device.getName());
                return true;
            }
        }
        return false;
    }

    // The intent's piccolo:// link, or null.
    private static String link(Intent intent) {
        if (intent == null || !Intent.ACTION_VIEW.equals(intent.getAction())) {
            return null;
        }
        Uri data = intent.getData();
        if (data == null || !"piccolo".equalsIgnoreCase(data.getScheme())) {
            return null;
        }
        return data.toString();
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);   // loads libmain.so: nativeSetenv works from here on
        ending = false;
        if (mBrokenLibraries) {
            return;
        }
        KeepAliveService.createChannel(this);
        // Where browsing for games starts (app_paths_home_folder): SDL has no
        // user folders on Android.
        String sdcard = Environment.getExternalStorageDirectory().getAbsolutePath();
        nativeSetenv("MULTITAP_HOME_DIR", sdcard);
        // Each package keeps its own folder (their cores are in their own
        // private storage, and they install side by side; see build-apk.sh):
        // site.multitap.piccolo -> piccolo, .debug -> piccolo-debug,
        // .legacy -> piccolo-legacy, .legacy.debug -> piccolo-legacy-debug.
        String folder = getPackageName().replaceFirst("^site\\.multitap\\.", "").replace('.', '-');
        nativeSetenv("PICCOLO_FOLDER_NAME", folder);
        // Whether it's a console (platform_is_console): these facts don't change.
        nativeSetenv("PICCOLO_DEVICE_MAKER", Build.MANUFACTURER);
        nativeSetenv("PICCOLO_DEVICE_MODEL", Build.MODEL);
        nativeSetenv("PICCOLO_DEVICE_GAMEPAD", hasBuiltInGamepad() ? "1" : "0");
        // NAME's default (hosts-common's host_name_get): the name the
        // user gave the device, as the desktop uses the host name.
        nativeSetenv("MULTITAP_DEVICE_NAME", deviceName());
        // When this APK was installed: the files it ships are copied out of
        // it again only when this changes (frontends-common's app_assets).
        try {
            long installed = getPackageManager().getPackageInfo(getPackageName(), 0).lastUpdateTime;
            nativeSetenv("MULTITAP_APK_STAMP", Long.toString(installed));
        } catch (PackageManager.NameNotFoundException e) {
            Log.w(TAG, "can't read the package's update time: bundled files copied at every start");
        }
        // Android/media/<package>: no permission needed, and unlike
        // Android/data, file managers can still open it (Android 11+). The
        // files this APK ships are copied there (app_assets), and everything
        // goes there without storage access. Deleted on uninstall.
        // getExternalMediaDirs is deprecated since API 30 but works.
        File[] media = getExternalMediaDirs();
        String mediaDir = media.length > 0 && media[0] != null ? media[0].getAbsolutePath() : null;
        if (mediaDir != null) {
            nativeSetenv("MULTITAP_MEDIA_DIR", mediaDir);
        }
        if (StartActivity.hasSharedStorageAccess(this)) {
            nativeSetenv("MULTITAP_DATA_DIR", sdcard);
            Log.i(TAG, "data folder: " + sdcard + "/" + folder);
        } else {
            if (mediaDir != null) {
                nativeSetenv("MULTITAP_DATA_DIR", mediaDir);
                Log.w(TAG, "no storage access: data folder " + mediaDir + "/" + folder + " (deleted on uninstall)");
            } else {
                Log.w(TAG, "no storage access: using the app's private folder (deleted on uninstall)");
            }
        }
    }
}
