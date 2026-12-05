# Auto Decorator (Geode mod)

Press **K** in the Geometry Dash editor to auto-decorate selected blocks with 7 styles.

## Get the `.geode` file (no install needed): GitHub Actions
1. Create an empty GitHub repo and upload everything in this folder.
2. Open the **Actions** tab and run **Build Geode Mod** (it also runs on every push).
3. When it finishes, download the **Build Output** artifact. Inside is `autodeco.autodecorator.geode`.
4. Drop it into `%LOCALAPPDATA%\GeometryDash\geode\mods\` (Windows) and restart the game.

## Build locally
1. Install the [Geode CLI](https://docs.geode-sdk.org/getting-started/geode-cli) and set up the SDK (`geode sdk install`).
2. In this folder: `geode build` (Windows needs Visual Studio / clang-cl as described in the Geode docs).
3. The `.geode` appears in `build/`.

## Targets
Set up for Geometry Dash **2.2081** and Geode **v5.11.2** (see `mod.json`). For GD 2.2091 + Geode v6 you would change the `geode` and `gd` lines (and the code may need small API updates).

## Settings
- **Decoration shape object ID** (default `1764`, the soft glow dot used for bloom/embers/sparks).
- **Block object for tiles** (default `0` = auto: uses the most common block in your selection).
- **First colour channel** (default `900`), **Max objects**, **Only decorate solid blocks**.

## Layout
- `src/Deco.hpp` - decoration engine (pure C++; drives both the preview and the placement)
- `src/DecoPopup.*` - the UI
- `src/main.cpp` - editor hook (K key + DECO button)
