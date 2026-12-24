package com.someoneisworking.bl2;

import android.os.Bundle;

import io.github.someoneisworking.android.AndroidActivity;

import java.io.File;

/** Runs the port. Its settings and saves live in the app's own files. */
public final class GameActivity extends AndroidActivity {
    private static final String INSTALL = "steamapps/common/Borderlands 2";
    /** Debug builds only: a run's environment as NAME=VALUE pairs, one per ';'. */
    private static final String EXTRA_ENVIRONMENT = "environment";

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
        if (environment == null) {
            return;
        }
        setShowWhenLocked(true); // a tool's run on a locked test phone
        for (String pair : environment.split(";")) {
            int equals = pair.indexOf('=');
            if (equals > 0) {
                nativeSetenv(pair.substring(0, equals), pair.substring(equals + 1));
            }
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
