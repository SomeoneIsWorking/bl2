package com.someoneisworking.bl2;

import android.os.Bundle;

import io.github.someoneisworking.android.AndroidActivity;

import java.io.File;

/** Runs the port. Its settings and saves live in the app's own files, and the game in its external files. */
public final class GameActivity extends AndroidActivity {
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
        File external = getExternalFilesDir(null);
        if (external != null) {
            nativeSetenv("GAME_PC_DIR", new File(external, "steamapps/common/Borderlands 2").getAbsolutePath());
            nativeSetenv("BL2_GUEST_SYSTEM32", new File(external, "system32").getAbsolutePath());
        }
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
