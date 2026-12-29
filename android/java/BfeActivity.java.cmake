package @ANDROID_PACKAGE@;

import android.content.pm.ActivityInfo;
import android.content.res.AssetManager;
import android.os.Build;
import android.os.Bundle;
import android.system.Os;
import android.util.Log;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

import org.libsdl.app.SDLActivity;

/**
 * Minimal BlueFountainEngine Activity for Android smoke testing.
 *
 * The APK bundles the engine runtime, BEAL libraries, and a BFE project under
 * assets/bfe.  On launch we extract that tree into app-private storage, point
 * the engine at the runtime image and writable user-data directory, and pass
 * the bundled smoke project to the normal C/BEAL startup path.
 */
public class BfeActivity extends SDLActivity {
    private static final String TAG = "BFEAndroid";
    private static final String BFE_SCREEN_ORIENTATION = "@ANDROID_SCREEN_ORIENTATION@";
    private String[] mArguments = new String[0];

    private static void copyAssetFile(AssetManager assets, String assetPath,
                                      File destination) throws IOException {
        File parent = destination.getParentFile();
        if (parent != null && !parent.exists() && !parent.mkdirs()) {
            throw new IOException("Could not create directory: " + parent);
        }
        try (InputStream in = assets.open(assetPath);
             OutputStream out = new FileOutputStream(destination)) {
            byte[] buffer = new byte[16 * 1024];
            int count;
            while ((count = in.read(buffer)) > 0) {
                out.write(buffer, 0, count);
            }
        }
    }

    private static void copyAssetTree(AssetManager assets, String assetPath,
                                      File destination) throws IOException {
        String[] names = assets.list(assetPath);
        if (names == null || names.length == 0) {
            copyAssetFile(assets, assetPath, destination);
            return;
        }
        if (!destination.exists() && !destination.mkdirs()) {
            throw new IOException("Could not create directory: " + destination);
        }
        for (String name : names) {
            String childPath = assetPath + "/" + name;
            File childDest = new File(destination, name);
            String[] childNames = assets.list(childPath);
            if (childNames != null && childNames.length > 0) {
                copyAssetTree(assets, childPath, childDest);
            } else {
                copyAssetFile(assets, childPath, childDest);
            }
        }
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        try {
            File filesDir = getFilesDir();
            File root = new File(filesDir, "bfe");
            File userDir = new File(filesDir, "userdata");
            if (!userDir.exists() && !userDir.mkdirs()) {
                throw new IOException("Could not create user data directory: " + userDir);
            }
            copyAssetTree(getAssets(), "bfe", root);

            Os.setenv("BFE_ANDROID_ROOT", root.getAbsolutePath(), true);
            Os.setenv("BFE_NATIVE_RUNTIME",
                      new File(root, "runtime/bluestone-runtime-native").getAbsolutePath(), true);
            Os.setenv("BFE_USER_DIR", userDir.getAbsolutePath(), true);
            Os.setenv("HOME", filesDir.getAbsolutePath(), true);
            Os.setenv("TMPDIR", getCacheDir().getAbsolutePath(), true);
            String visualProfiler = getIntent() != null
                    ? getIntent().getStringExtra("bfe_visual_profiler") : null;
            if (visualProfiler != null) {
                Os.setenv("BFE_VISUAL_PROFILER", visualProfiler, true);
            }

            File logDir = new File(root, "logs");
            if (!logDir.exists()) logDir.mkdirs();
            Log.i(TAG, "bundle root: " + root.getAbsolutePath());
        } catch (Exception error) {
            Log.e(TAG, "Android bootstrap failed", error);
        }

        String[] extraArgs = getIntent() != null
                ? getIntent().getStringArrayExtra("bfe_args") : null;
        if (extraArgs != null && extraArgs.length > 0) {
            mArguments = extraArgs;
        } else {
            mArguments = new String[] { "--project", "@BFE_ANDROID_PROJECT_ARG@" };
        }
        super.onCreate(savedInstanceState);
        applyImmersiveFullscreen();
    }

    private void applyImmersiveFullscreen() {
        Window window = getWindow();
        if (window == null) return;
        if (Build.VERSION.SDK_INT >= 30) {
            window.setDecorFitsSystemWindows(false);
            WindowInsetsController controller = window.getInsetsController();
            if (controller != null) {
                controller.hide(WindowInsets.Type.statusBars()
                        | WindowInsets.Type.navigationBars());
                controller.setSystemBarsBehavior(
                        WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        } else {
            window.getDecorView().setSystemUiVisibility(
                    View.SYSTEM_UI_FLAG_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                    | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                    | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                    | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
        }
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) applyImmersiveFullscreen();
    }

    @Override
    public void setOrientationBis(int w, int h, boolean resizable, String hint) {
        // Keep the Activity's configured Android screenOrientation instead of
        // letting SDL's resizable-window default (full user) override it.
        int orientation;
        switch (BFE_SCREEN_ORIENTATION) {
            case "sensorLandscape":
                orientation = ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE;
                break;
            case "landscape":
                orientation = ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE;
                break;
            case "portrait":
                orientation = ActivityInfo.SCREEN_ORIENTATION_PORTRAIT;
                break;
            case "sensorPortrait":
                orientation = ActivityInfo.SCREEN_ORIENTATION_SENSOR_PORTRAIT;
                break;
            case "fullSensor":
                orientation = ActivityInfo.SCREEN_ORIENTATION_FULL_SENSOR;
                break;
            default:
                orientation = ActivityInfo.SCREEN_ORIENTATION_UNSPECIFIED;
                break;
        }
        if (orientation != ActivityInfo.SCREEN_ORIENTATION_UNSPECIFIED) {
            setRequestedOrientation(orientation);
        }
    }

    @Override
    protected String[] getArguments() {
        return mArguments;
    }

    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL3", "main" };
    }
}
