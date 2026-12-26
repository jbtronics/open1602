// SPDX-License-Identifier: GPL-3.0-or-later
package org.open1602.android;

import android.content.Context;
import android.net.wifi.WifiManager;
import android.os.Bundle;
import android.os.Process;

import org.libsdl.app.SDLActivity;

import java.io.File;

/** The game: SDL's activity with the engine (libmain.so). */
public class GameActivity extends SDLActivity {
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
