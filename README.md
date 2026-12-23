# Fires of Trailer

A blank Unreal Engine 5.9 project for x86_64 Linux. Run commands from the repository root. [The Nix flake](flake.nix) pins the asset tools and provides the Unreal installer and launcher. The editors use the host graphics driver.

## Start the editors

```sh
./nix-develop -c unreal-editor
./nix-develop -c blender
```

Run each command in its own terminal. For an interactive shell, run `./nix-develop` and use `unreal-editor` and `blender` directly. The Unreal project opens the engine's empty Entry map. Save new levels under `Content/`.

### First install on another machine

Install Nix and sign in to [Epic's Linux downloads](https://www.unrealengine.com/en-US/linux) for the Unreal Engine 5.9.0 Linux ZIP. Pass the downloaded file to the installer.

```sh
./nix-develop -c unreal-editor --install ~/Downloads/Linux_Unreal_Engine_5.9.0.zip
```

The installer checks the engine version and refuses to overwrite an existing install. The licensed editor stays in the ignored `.unreal/UE_5.9/` directory, outside the Nix store. To reuse an existing 5.9 install, set `UE_ROOT` to the directory containing `Engine/` before launching.

## Connect Codex

Open a fresh Codex session from the trusted repository root after the editors start. Check `/mcp` for the five [project servers](.codex/config.toml). Use `codex mcp list` to inspect registration from a terminal.

| Server | Connection and use |
| --- | --- |
| `unreal` | Epic's [Unreal MCP](https://dev.epicgames.com/documentation/unreal-engine/unreal-mcp-in-unreal-editor) and All Toolsets run in the editor at `http://127.0.0.1:8000/mcp`. Check the project name before modifying a scene. |
| `blender` | The launcher enables the matching MCP for Blender add-on on `127.0.0.1:9877`. The Nix server runs in safe mode. Save editable scenes in `assets/blender/`. |
| `materialcraft` | Author material graphs and export materials or baked maps. |
| `texturecraft` | Paint meshes, bake textures and export maps. |
| `elevenlabs` | Use the hosted creative server for audio. Sign in with `codex mcp login elevenlabs` if needed. Generation can spend credits. Save masters in `assets/audio/`. |

Unreal 5.9 exposes four discovery and execution tools by default. Start with `list_toolsets` to find editor operations. Keep the unauthenticated editor listeners on loopback.

Both ArtCraft servers start headlessly through Nix. Their read and write roots are `assets/artcraft/`. Import finished assets into Unreal through the editor.

If Unreal is missing from `/mcp`, check that this project owns port 8000 and that **Auto Start Server** is enabled in **Editor Preferences → Model Context Protocol**. Run `ModelContextProtocol.StartServer 8000` in the Unreal console if needed, then reconnect Codex.

Run `nix --extra-experimental-features 'nix-command flakes' flake check` to check the asset CLIs and Blender add-on without opening the desktop editors.
