package org.assaultcube.mobile.local;

import android.util.Log;
import android.os.Build;
import android.view.DisplayCutout;
import android.view.RoundedCorner;
import android.view.View;
import android.view.WindowInsets;
import android.widget.Toast;
import java.io.*;
import java.util.zip.*;
import java.util.regex.Pattern;
import org.libsdl.app.SDLActivity;

public final class GameActivity extends SDLActivity {
    @Override public void onWindowFocusChanged(boolean focused) {
        if (focused) {
            View view = getWindow().getDecorView();
            WindowInsets insets = view.getRootWindowInsets();
            int horizontal = 0, vertical = 0;
            if (insets != null && Build.VERSION.SDK_INT >= 28) {
                DisplayCutout cutout = insets.getDisplayCutout();
                if (cutout != null) {
                    horizontal = Math.max(cutout.getSafeInsetLeft(), cutout.getSafeInsetRight());
                    vertical = Math.max(cutout.getSafeInsetTop(), cutout.getSafeInsetBottom());
                }
                if (Build.VERSION.SDK_INT >= 31) {
                    for (int i = 0; i < 4; i++) {
                        RoundedCorner corner = insets.getRoundedCorner(i);
                        if (corner == null) continue;
                        // A square inset of one third of the radius clears the corner arc.
                        int pad = (corner.getRadius()+2)/3;
                        horizontal = Math.max(horizontal, pad);
                        vertical = Math.max(vertical, pad);
                    }
                }
            }
            nativeSetenv("AC_SAFE_X", Integer.toString(horizontal));
            nativeSetenv("AC_SAFE_Y", Integer.toString(vertical));
        }
        super.onWindowFocusChanged(focused);
    }

    // SDL calls this on its game thread before entering SDL_main.
    @Override protected String[] getArguments() {
        File root = getFilesDir();
        boolean upgrade = new File(root, ".installed-20").isFile() || new File(root, ".installed-10").isFile() || new File(root, ".installed-19-loadout").isFile();
        boolean hasLoadout = new File(root, ".installed-20-loadout").isFile()
                || new File(root, ".installed-21-loadout").isFile() || new File(root, ".installed-22-loadout").isFile()
                || new File(root, ".installed-23-loadout").isFile() || new File(root, ".installed-24-loadout").isFile();
        boolean hasPrevious = new File(root, ".installed-25-loadout").isFile();
        File ready = new File(root, ".installed-26-loadout");
        if (!ready.isFile()) {
            try (ZipInputStream data = new ZipInputStream(new BufferedInputStream(getAssets().open("game.zip")))) {
                byte[] buffer = new byte[65536];
                String prefix = root.getCanonicalPath() + File.separator;
                Pattern newSounds = Pattern.compile("packages/audio/weapon/(tanto|bowie|kukri|deagle|m1911|ppk)\\.ogg");
                Pattern newModels = Pattern.compile("packages/models/weapons/(pistol|deagle|m1911|ppk|knife|bowie|tanto|kukri)/"
                        + "((menu/)?tris_high\\.md3|skin_weapon\\.jpg)");
                Pattern knifeConfigs = Pattern.compile("packages/models/weapons/(knife|bowie|tanto|kukri)/md3\\.cfg");
                ZipEntry entry;
                while ((entry = data.getNextEntry()) != null) {
                    if (entry.isDirectory()) continue;
                    String path = entry.getName();
                    if (hasPrevious) {
                        if (!path.startsWith("packages/models/weapons/kukri/") || !newModels.matcher(path).matches()) continue;
                    } else if (hasLoadout || upgrade) {
                        boolean updated = newSounds.matcher(path).matches() || newModels.matcher(path).matches()
                                || knifeConfigs.matcher(path).matches() || path.equals("packages/models/weapons/knife/skin_grip.jpg")
                                || path.equals("packages/models/weapons/pistol/menu/md3.cfg");
                        if (!updated && hasLoadout) continue;
                        if (!updated && !path.equals("config/menus.cfg") && !path.equals("config/menus_bot.cfg")
                                && !path.equals("config/menus_settings.cfg")
                                && !path.matches("packages/models/weapons/(knife/menu|bowie|tanto|kukri|pistol/menu|deagle|m1911|ppk|shorty)/.*")) continue;
                    }
                    File file = new File(root, path);
                    if (!file.getCanonicalPath().startsWith(prefix)) throw new IOException("Invalid asset path");
                    File parent = file.getParentFile();
                    if (!parent.isDirectory() && !parent.mkdirs()) throw new IOException("Cannot create " + parent);
                    try (FileOutputStream out = new FileOutputStream(file)) {
                        int n;
                        while ((n = data.read(buffer)) != -1) out.write(buffer, 0, n);
                    }
                }
                if (!new File(root, "config/font.cfg").isFile() || !ready.createNewFile())
                    throw new IOException("Incomplete installation");
            } catch (IOException e) {
                Log.e("ACMobile", "Game data installation failed", e);
                runOnUiThread(() -> Toast.makeText(this, "Cannot install game data. Check free space.", Toast.LENGTH_LONG).show());
                return new String[] {"--version"};
            }
        }
        return new String[] {"--init", "-t1", "-a0", "-s0", "-v1"};
    }
}
