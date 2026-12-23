# Fires of Trailer

Use the [Nix toolchain](flake.nix) from the repository root. Run commands with
`./nix-develop -c <command>` or enter the shell with `./nix-develop`.

## Project MCP servers

Check the relevant [MCP servers](.codex/config.toml) before starting editor or
asset work. Use `codex mcp list` to check registration and `/mcp` in Codex to
check the current session. The editors may need to be started separately.

- **`unreal`** — Use Unreal Engine 5.9 for levels, Sequencer, cameras, lighting,
  asset imports and editor inspection. Launch with `./nix-develop -c unreal-editor`.
  Confirm the editor on port 8000 has `FiresOfTrailer.uproject` open before
  editing. Start with `list_toolsets` to discover operations. Save project
  assets under `Content/`. The startup Entry map belongs to the engine.
- **`blender`** — Model, rig, unwrap and animate. Launch with
  `./nix-develop -c blender` to load the matching add-on on port 9877.
  Inspect the live scene with `get_scene_info` before editing and protect
  unrelated work. Save editable scenes in `assets/blender/`.
- **`materialcraft`** — Author procedural materials. Save editable
  `.mcraft` graphs and export `.mcmat` materials or baked maps.
- **`texturecraft`** — Apply materials to meshes, paint, bake and inspect
  textures. Save layered `.tcraft` projects and export the required maps.
- **`elevenlabs`** — Generate music, ambience, sound effects and voices.
  Save masters in `assets/audio/`. Generation costs credits, so check an
  existing job's status before retrying.

Both ArtCraft servers run headlessly through Nix. All paths they read and
write are relative to `assets/artcraft/`. Import finished exports through
Unreal and verify them in the project.

If a server is missing, follow the [connection guide](README.md#connect-codex).
After starting an editor, reconnect the server or open a fresh Codex session
from the trusted project root. Keep editor listeners on loopback.
