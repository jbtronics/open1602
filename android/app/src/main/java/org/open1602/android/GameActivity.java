// SPDX-License-Identifier: GPL-3.0-or-later
package org.open1602.android;

import android.content.Context;
import android.net.wifi.WifiManager;
import android.os.Bundle;
import android.os.Process;
import android.view.HapticFeedbackConstants;
import android.view.DisplayCutout;
import android.view.View;
import android.view.WindowInsets;

import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

import java.io.File;

/** The game: SDL's activity with the engine (libmain.so). */
public class GameActivity extends SDLActivity {
    /** The engine's message that a finger counts as held (kHoldMessage in touch_input.cpp). */
    private static final int HOLD = 0x8000;

    private WifiManager.MulticastLock networkGames;

    @Override
    protected String[] getLibraries() {
        return new String[] {"SDL3", "main"};
    }

    @Override
    protected String[] getArguments() {
        File game = GameFiles.folder(this);
        return game == null ? new String[0] : new String[] {"--game-dir", game.getPath()};
    }

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        // Without it many devices drop the broadcasts by which games in the local network are found.
        WifiManager wifi = (WifiManager) getApplicationContext().getSystemService(Context.WIFI_SERVICE);
        if (wifi != null) {
            networkGames = wifi.createMulticastLock("open1602");
            networkGames.setReferenceCounted(false);
        }
    }

    @Override
    protected SDLSurface createSDLSurface(Context context) {
        return new GameSurface(context);
    }

    /**
     * SDL's safe area leaves out the edges where the system's gestures begin as well, a finger's
     * width on both sides; the game only has to keep off the camera.
     */
    private static final class GameSurface extends SDLSurface {
        GameSurface(Context context) {
            super(context);
        }

        @Override
        public WindowInsets onApplyWindowInsets(View view, WindowInsets insets) {
            WindowInsets rest = super.onApplyWindowInsets(view, insets);
            DisplayCutout cutout = insets.getDisplayCutout();
            if (cutout == null) {
                onNativeInsetsChanged(0, 0, 0, 0);
            } else {
                onNativeInsetsChanged(cutout.getSafeInsetLeft(), cutout.getSafeInsetRight(),
                        cutout.getSafeInsetTop(), cutout.getSafeInsetBottom());
            }
            return rest;
        }
    }

    @Override
    protected boolean onUnhandledMessage(int command, Object param) {
        if (command != HOLD) {
            return super.onUnhandledMessage(command, param);
        }
        // The short buzz of a long press; the phone's own setting for it applies.
        View view = getWindow().getDecorView();
        view.performHapticFeedback(HapticFeedbackConstants.LONG_PRESS);
        return true;
    }

    @Override
    protected void onStart() {
        super.onStart();
        if (networkGames != null) {
            networkGames.acquire();
        }
    }

    @Override
    protected void onStop() {
        if (networkGames != null) {
            networkGames.release();
        }
        super.onStop();
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();  // waits for the engine to end
        // SDL refuses to start twice in a process; the next game gets a new one.
        Process.killProcess(Process.myPid());
    }
}
