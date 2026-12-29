package com.someoneisworking.bl2;

import android.hardware.input.InputManager;
import android.os.Bundle;
import android.system.Os;
import android.view.InputDevice;
import android.widget.RelativeLayout;

import io.github.someoneisworking.android.AndroidActivity;

import java.io.File;

/** Runs the port. Its settings and saves live in the app's own files. */
public final class GameActivity extends AndroidActivity {
    private static final String INSTALL = "steamapps/common/Borderlands 2";
    /** Debug builds only: a run's environment as NAME=VALUE pairs, one per ';'. */
    private static final String EXTRA_ENVIRONMENT = "environment";
    private static final String SPLASH = "WillowGame/Splash/PC/Splash.bmp";
    /** main.cpp sends it once the game shows something. */
    private static final int COMMAND_GAME_SHOWS = COMMAND_USER + 1;
    /** The start screen never hides the game for longer, whatever the game shows. */
    private static final long START_SCREEN_LIMIT_MS = 180_000;

    private StartScreen startScreen;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        if (mBrokenLibraries) {
            return;
        }
        // The native main starts later, from onResume.
        nativeSetenv("HOME", getFilesDir().getAbsolutePath());
        nativeSetenv("TMPDIR", getCacheDir().getAbsolutePath());
        File files = gameFiles();
        nativeSetenv("GAME_PC_DIR", new File(files, INSTALL).getAbsolutePath());
        nativeSetenv("BL2_GUEST_SYSTEM32", new File(files, "system32").getAbsolutePath());
        String environment = BuildConfig.DEBUG ? getIntent().getStringExtra(EXTRA_ENVIRONMENT) : null;
        if (environment != null) {
            takeEnvironment(environment);
        }
        startScreen = new StartScreen(this, new File(Os.getenv("GAME_PC_DIR"), SPLASH));
        mLayout.addView(startScreen, new RelativeLayout.LayoutParams(
                RelativeLayout.LayoutParams.MATCH_PARENT, RelativeLayout.LayoutParams.MATCH_PARENT));
        startScreen.postDelayed(this::endStartScreen, START_SCREEN_LIMIT_MS);
        watchKeyboards();
    }

    /** SDL's Android side reports no keyboard that comes or goes; the touch buttons return with the last one. */
    private void watchKeyboards() {
        getSystemService(InputManager.class).registerInputDeviceListener(new InputManager.InputDeviceListener() {
            private boolean attached = keyboardAttached();

            @Override
            public void onInputDeviceAdded(int device) {
                attached = keyboardAttached();
            }

            @Override
            public void onInputDeviceChanged(int device) {
                onInputDeviceRemoved(device);
            }

            @Override
            public void onInputDeviceRemoved(int device) {
                boolean still = keyboardAttached();
                if (attached && !still) {
                    nativeKeyboardGone();
                }
                attached = still;
            }
        }, null);
    }

    private static boolean keyboardAttached() {
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice device = InputDevice.getDevice(id);
            if (device != null && !device.isVirtual()
                    && device.getKeyboardType() == InputDevice.KEYBOARD_TYPE_ALPHABETIC) {
                return true;
            }
        }
        return false;
    }

    private static native void nativeKeyboardGone();

    private void takeEnvironment(String environment) {
        setShowWhenLocked(true); // a tool's run on a locked test phone
        for (String pair : environment.split(";")) {
            int equals = pair.indexOf('=');
            if (equals > 0) {
                nativeSetenv(pair.substring(0, equals), pair.substring(equals + 1));
            }
        }
    }

    @Override
    protected boolean onUnhandledMessage(int command, Object parameter) {
        if (command != COMMAND_GAME_SHOWS) {
            return super.onUnhandledMessage(command, parameter);
        }
        endStartScreen();
        return true;
    }

    private void endStartScreen() {
        if (startScreen != null) {
            startScreen.leave();
            startScreen = null;
        }
    }

    /** Where the player's copy lies: the app's external files, or its own when those hold none. */
    private File gameFiles() {
        File external = getExternalFilesDir(null);
        boolean there = external != null && new File(external, INSTALL).isDirectory();
        return there ? external : new File(getFilesDir(), "game");
    }

    @Override
    protected String[] getLibraries() {
        return new String[] {"SDL3", "main"};
    }

    @Override
    protected String[] getArguments() {
        return new String[] {"--", "-nosplash"};
    }

    @Override
    protected String getMainFunction() {
        return "main";
    }
}
