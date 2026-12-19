from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
from subprocess import run
import os, sys

root = Path(__file__).resolve().parent
os.chdir(root)
sdk = Path(os.environ["LOCALAPPDATA"]) / "Android/Sdk"
tools = sdk / "build-tools/35.0.0"
android = sdk / "platforms/android-35/android.jar"
llvm = sdk / "ndk/28.2.13676358/toolchains/llvm/prebuilt/windows-x86_64"
out = Path("build/apk")
out.mkdir(parents=True, exist_ok=True)
classes = out / "classes"
classes.mkdir(exist_ok=True)
def call(*args):
    run([str(a) for a in args], check=True)

abis = {"arm64-v8a":"aarch64-linux-android", "x86_64":"x86_64-linux-android"}
if "--prepare" in sys.argv:
    call("javac", "-encoding", "UTF-8", "-source", "8", "-target", "8", "-bootclasspath", str(android)+os.pathsep+str(tools/"core-lambda-stubs.jar"), "-d", classes,
         *Path("deps/SDL/android-project/app/src/main/java").rglob("*.java"), "android/GameActivity.java")
    call("jar", "cf", out/"app.jar", "-C", classes, ".")
    call("java", "-cp", tools/"lib/d8.jar", "com.android.tools.r8.D8", "--min-api", 24,
         "--lib", android, "--output", out, out/"app.jar")
    with ZipFile(out/"game.zip", "w", ZIP_DEFLATED, compresslevel=9) as z:
        for folder in ("config", "packages", "bot", "mods", "docs"):
            for f in Path(folder).rglob("*"):
                if f.match("docs/mobile-*.png") or f == Path("packages/audio/weapon/r4_reload.ogg"):
                    continue
                if f.is_file():
                    z.write(f)
        for f in ("README.md","README.html","source/README.txt","source/README_CUBEENGINE.txt","source/enet/LICENSE",
                  "deps/SDL/LICENSE.txt","deps/SDL_image/LICENSE.txt","deps/gl4es/LICENSE"):
            z.write(f)
        for f in Path("deps/audio").glob("*/COPYING"):
            z.write(f)
        assert len([n for n in z.namelist() if n.startswith("packages/maps/official/") and n.endswith(".cgz")]) == 44
    print("Game data and DEX ready")
    sys.exit(0)

apk = out/"base.apk"
v12bots = "--v12-bots" in sys.argv
if v12bots:
    from hashlib import sha256
    with ZipFile(out/"game.zip") as data:
        for weapon in ("knife", "tanto", "bowie", "kukri", "pistol", "deagle", "m1911", "ppk", "shorty"):
            folder = "packages/models/weapons/" + weapon + "/"
            for asset in ("menu/tris_high.md3", "tris_high.md3", "md3.cfg"):
                assert data.read(folder + asset) == Path(folder + asset).read_bytes(), "Run --prepare"
        assert b"newmenu Knives" in data.read("config/menus_settings.cfg"), "Run --prepare"
    original = Path("AssaultCube-Mobile.apk")
    if sha256(original.read_bytes()).hexdigest() != "2d7163ae33f40c1f703dc2cd7967196fbea9948f0154d55e8905906773c845df":
        raise SystemExit("Expected the original v12 APK")
    build = Path("build/v12-bots/arm64-v8a")
    if "AC_V12_BOTS:BOOL=ON" not in (build/"CMakeCache.txt").read_text():
        raise SystemExit("Run native.ps1 -V12Bots first")
    main = "lib/arm64-v8a/libmain.so"
    call(llvm/"bin/llvm-strip.exe", "--strip-unneeded", "-o", out/"libmain.so", build/"libs/libmain.so")
    manifest = out/"AndroidManifest.xml"
    text = Path("android/AndroidManifest.xml").read_text()
    manifest.write_text(text.replace('versionCode="14"', 'versionCode="20"').replace('mobile.14"', 'mobile.12-loadout.2"'))
    call(tools/"aapt.exe", "package", "-f", "-M", manifest, "-S", "android/res", "-I", android, "-F", apk)
    with ZipFile(original) as base, ZipFile(apk, "a") as z:
        for entry in base.infolist():
            if entry.filename.startswith("META-INF/") or entry.filename in z.namelist():
                continue
            if entry.filename in ("classes.dex", "assets/game.zip"):
                z.write(out/Path(entry.filename).name, entry.filename, entry.compress_type)
            elif entry.filename == main:
                z.write(out/"libmain.so", main, ZIP_DEFLATED, compresslevel=9)
            else:
                z.writestr(entry, base.read(entry))
else:
    call(tools/"aapt.exe", "package", "-f", "-M", "android/AndroidManifest.xml", "-S", "android/res", "-I", android, "-F", apk)
    with ZipFile(apk, "a") as z:
        z.write(out/"classes.dex", "classes.dex", ZIP_DEFLATED)
        z.write(out/"game.zip", "assets/game.zip")
        for abi,triple in abis.items():
            if (abi == "x86_64") != ("--emulator" in sys.argv):
                continue
            libs = Path("build") / abi / "libs"
            native = "AC_GLES3:BOOL=ON" in (libs.parent/"CMakeCache.txt").read_text()
            for name in ("SDL2","SDL2_image","main","openal","c++_shared","GL"):
                if native and name=="GL": continue
                file = "lib"+name+".so"
                src = libs/file if name != "c++_shared" else llvm/"sysroot/usr/lib"/triple/file
                call(llvm/"bin/llvm-strip.exe", "--strip-unneeded", "-o", out/file, src)
                z.write(out/file, "lib/"+abi+"/"+file, ZIP_DEFLATED, compresslevel=9)
aligned = out/"aligned.apk"
call(tools/"zipalign.exe", "-P", 16, "-f", 4, apk, aligned)
signed = out/"emulator.apk" if "--emulator" in sys.argv else Path("AssaultCube-Mobile-v14-pathfinding.apk" if "--test" in sys.argv else "AssaultCube-Mobile.apk")
if v12bots:
    signed = Path("AssaultCube-Mobile-v12-loadout-2.apk")
signer = ["java","-jar",tools/"lib/apksigner.jar"]
call(*signer, "sign", "--ks", Path.home()/".android/debug.keystore", "--ks-key-alias", "androiddebugkey",
     "--ks-pass", "pass:android", "--v4-signing-enabled", "false", "--out", signed, aligned)
call(*signer, "verify", "--verbose", signed)
call(tools/"zipalign.exe", "-c", "-P", 16, 4, signed)
with ZipFile(signed) as z:
    assert z.testzip() is None
    if v12bots:
        with ZipFile(original) as base:
            assert set(z.namelist()) == set(base.namelist())
            changed = {f for f in z.namelist() if not f.startswith("META-INF/") and z.read(f) != base.read(f)}
            assert changed == {"AndroidManifest.xml", main, "classes.dex", "assets/game.zip"}, changed
            assert b"ac_lotus" in z.read(main) and b"AC paths" not in z.read(main)
print(signed.resolve(), signed.stat().st_size)
