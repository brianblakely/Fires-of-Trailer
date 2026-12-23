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
- **`elevenlabs`** — Use the ElevenLabs MCP server for **all audio**.
  Follow the audio policy below.

## Audio policy

All audio in the game, prototypes, cinematics, trailers and gameplay captures
must originate from the **ElevenLabs MCP server**. This includes music,
speech, ambience, Foley, engines, weapons, impacts, UI cues, temporary tracks
and fallback layers. Do not synthesize sounds in code, use stock audio,
extract a reference soundtrack or substitute another generator.

Reuse existing ElevenLabs MCP masters when suitable. Check existing job status
before retrying because generation costs credits. If a new sound is needed
and the server is unavailable, follow the connection guide below. Leave the
cue silent and report it until an ElevenLabs master is available.

Keep masters under `assets/audio/ElevenLabs/` and record each source file,
MCP generation ID, model and prompt in its `manifest.json`. Trimming,
filtering, looping, pitch changes, spatialization, mixing and encoding of
those masters are allowed. Document derived cues in `scripts/audio.py`.
Run `./nix-develop -c python scripts/audio.py` to rebuild the bank and
`./nix-develop -c python scripts/audio.py --check` to verify it before
packaging or rendering. These commands use local masters and spend no credits.

## Editor connections

Both ArtCraft servers run headlessly through Nix. All paths they read and
write are relative to `assets/artcraft/`. Import finished exports through
Unreal and verify them in the project.

If a server is missing, follow the [connection guide](README.md#connect-codex).
After starting an editor, reconnect the server or open a fresh Codex session
from the trusted project root. Keep editor listeners on loopback.
