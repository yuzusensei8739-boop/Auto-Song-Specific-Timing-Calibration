# Auto Song-Specific Timing Calibration

A DivaModLoader plugin for the Steam edition of Hatsune Miku: Project DIVA Mega Mix+. It measures the timing of successful single-button notes and applies a per-song correction when the song is played again. Slide and chain-slide notes are excluded.

## Build

Use an x86-64 Linux environment or an x86-64 Linux distribution under WSL. The verified toolchain is GCC 14.2.0 and GNU binutils 2.44 with the `i386pep` linker target. Bash and standard shell utilities are also required.

```bash
bash build.sh
```

The installable folder is `dist/DIVA Auto Timing`. Copy it into the game's `mods` directory to load the plugin through DivaModLoader.

The build uses the original DLL basename internally before copying it to the release filename expected by `config.toml`. The files in `imports/` generate the Windows import libraries during the build. The generated stub DLLs stay in `build/`. The release DLL's SHA-256, verified against the distributed v0.6 binary, is `da71342bfb97808ae09dc06b1cc45dd3266e80ec178ccb1e330def2de7ccc75b`.

## Test

```bash
gcc -O2 -Wall -Wextra -Werror -ffunction-sections -Wl,--gc-sections test.c -o build/test
./build/test
```

The test simulates repeated retries, insufficient samples, and switching songs. The plugin uses game-build-specific addresses and checks the expected call instruction at initialization. The build and simulation can run without an installed copy of the game.

## 日本語

Steam版『初音ミク Project DIVA MEGA 39's+』向けの、楽曲別タイミング自動調整MODです。x86-64のLinuxまたはWSLで `bash build.sh` を実行すると、`dist/DIVA Auto Timing` にDLLと設定ファイルが出力されます。このフォルダをゲームの `mods` に入れると、DivaModLoaderで読み込めます。
