# AssaultCube Mobile

An unofficial Android port of [AssaultCube](https://github.com/assaultcube/AC), a first-person shooter based on the Cube engine. This repository contains the modified game source, Android launcher, build scripts and game data.

**[Download AssaultCube Mobile v12 Loadout 2](https://github.com/pg-thirion/ac-mobile/releases/download/v12-loadout-2/AssaultCube-Mobile-v12-loadout-2.apk)** · [Release notes and SHA-256](https://github.com/pg-thirion/ac-mobile/releases/tag/v12-loadout-2)

Requires Android 7.0 or later, a 64-bit ARM Android system (`arm64-v8a`) and OpenGL ES 2.0. The APK is signed with an Android debug certificate.

## Screenshots

| Touch controls and weapon wheel | R4 gameplay |
| --- | --- |
| [![Weapon wheel open over the touch controls](docs/mobile-controls.png)](docs/mobile-controls.png) | [![First-person view with the R4 rifle](docs/mobile-r4-v10.png)](docs/mobile-r4-v10.png) |
| **Bot map selection** | **Weapon selection** |
| [![Map list with a preview of ac_africa](docs/mobile-maps.png)](docs/mobile-maps.png) | [![Weapons menu with the R4 selected](docs/mobile-weapons-v10.png)](docs/mobile-weapons-v10.png) |

Select a screenshot to view it full size. These development builds show earlier versions of some menus.

## Install and play

Open the APK on your device and follow the Android installer prompts. On first launch, the game unpacks its data, including 44 maps.

- Choose **Singleplayer** to play against bots.
- Open **Mobile controls → Edit button layout** to move the on-screen buttons. Adjust hip-fire and scoped sensitivity separately, or enable gyro aiming under **Motion and movement**.
- Open **Recoil range → Weapon loadout** to choose a primary weapon, secondary weapon and knife. Hold the swap button in play to open the weapon wheel.

Use this modified client for solo play or on servers you own. See the [upstream fair-play guidance](source/README.txt).

## Build on Windows

Install Python 3 and a JDK with `java`, `javac` and `jar` on your PATH. The scripts expect the Android SDK in `%LOCALAPPDATA%\Android\Sdk` with platform 35, Build Tools 35.0.0, NDK 28.2.13676358 and CMake 3.22.1. Signing uses your local Android debug keystore at `%USERPROFILE%\.android\debug.keystore`.

To build the default ARM64 APK from a fresh checkout, run these commands in PowerShell from the repository root.

```powershell
.\native.ps1
python package.py --prepare
python package.py
```

This writes `AssaultCube-Mobile.apk`. The default build uses the mobile.14 manifest.

<details>
<summary>Packaging the v12 Loadout 2 variant</summary>

This variant reuses libraries from the original v12 base APK. It requires that file as `AssaultCube-Mobile.apk` in the repository root, with SHA-256 `2d7163ae33f40c1f703dc2cd7967196fbea9948f0154d55e8905906773c845df`. The base APK is separate from the published Loadout 2 APK. Use a fresh checkout to avoid overwriting the base with the default build.

```powershell
.\native.ps1 -V12Bots
python package.py --prepare
python package.py --v12-bots
```

</details>

## Credits and licensing

[AssaultCube](https://assault.cubers.net/) and the Cube engine are the work of their original authors. This port is an independent modification.

- The [Zlib licence](LICENSE) applies to original mobile code contributed by pg-thirion.
- The [AssaultCube source](source/README.txt) and [Cube engine](source/README_CUBEENGINE.txt) retain their original terms, including Cube’s restriction on relicensing. Third-party libraries retain their own licences.
- Maps, models, textures, audio and other game assets have separate terms. See the [package credits](docs/package_copyrights.txt), notices in [packages](packages/) and [upstream licensing information](https://assault.cubers.net/docs/license.html).
