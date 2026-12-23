{
  description = "Fires of Trailer Unreal Engine and asset tools";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";

  outputs = { nixpkgs, ... }:
    let
      system = "x86_64-linux";
      pkgs = nixpkgs.legacyPackages.${system};
      blenderPort = "9877";
      blenderMcp = pkgs.python3Packages.buildPythonApplication rec {
        pname = "mcp-for-blender";
        version = "2.7.0";
        format = "wheel";
        src = pkgs.fetchurl {
          url = "https://files.pythonhosted.org/packages/0b/27/6890b1690b32ff6bfc3625133df16d4f84a03c2965463a48ff2b5524dc26/mcp_for_blender-${version}-py3-none-any.whl";
          sha256 = "be4f62f6ac6a513e88a431b00662cb808f570f23545edb03bd5342185270236c";
        };
        dependencies = with pkgs.python3Packages; [ mcp httpx ];
        # Use the add-on shipped with this exact server release.
        postInstall = ''
          install -Dm644 "$out/${pkgs.python3.sitePackages}/blender_mcp/bundled/addon.py" \
            "$out/share/scripts/addons/blender_mcp.py"
        '';
        makeWrapperArgs = [
          "--set BLENDER_HOST 127.0.0.1"
          "--set BLENDER_PORT ${blenderPort}"
          "--set BLENDER_MCP_SAFE_MODE 1"
          "--set BLENDER_MCP_DISABLE_TELEMETRY 1"
          "--set BLENDERMCP_ADDONS_DIR $out/share/scripts/addons"
        ];
        meta.mainProgram = pname;
      };
      blenderEditor = pkgs.writeShellApplication {
        name = "blender";
        runtimeInputs = [ pkgs.coreutils ];
        text = ''
          # Blender embeds its own Python, separate from the MCP server.
          unset PYTHONPATH
          export BLENDER_USER_CONFIG="$PWD/.blender/config"
          export BLENDER_USER_DATAFILES="$PWD/.blender/datafiles"
          export BLENDER_USER_SCRIPTS="${blenderMcp}/share/scripts"
          export BLENDERMCP_NO_UPDATE_CHECK=1
          mkdir -p "$BLENDER_USER_CONFIG" "$BLENDER_USER_DATAFILES"

          # On Arch, expose the host NVIDIA driver without putting all of
          # /usr/lib ahead of Blender's Nix dependencies.
          vendor=/usr/share/glvnd/egl_vendor.d/10_nvidia.json
          if [[ ! -d /run/opengl-driver && -f $vendor && -f /usr/lib/libEGL_nvidia.so.0 ]]; then
            gpu="$PWD/.blender/gpu"
            mkdir -p "$gpu"
            ln -sfn /usr/lib/{libEGL_nvidia,libGLX_nvidia,libnvidia-*,libcuda}.so* "$gpu/"
            export LD_LIBRARY_PATH="$gpu''${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
            export __EGL_VENDOR_LIBRARY_FILENAMES="$vendor"
            export GBM_BACKENDS_PATH=/usr/lib/gbm
          fi

          exec ${pkgs.blender}/bin/blender --python-exit-code 1 --python-expr '
          import addon_utils, bpy
          addon_utils.enable("blender_mcp", default_set=True, persistent=True)
          prefs = bpy.context.preferences.addons["blender_mcp"].preferences
          prefs.bind_address = "127.0.0.1"
          prefs.port = ${blenderPort}
          ' "$@"
        '';
      };
      unreal = pkgs.writeShellApplication {
        name = "unreal-editor";
        runtimeInputs = [ pkgs.libarchive pkgs.jq pkgs.coreutils ];
        text = builtins.readFile ./scripts/unreal-editor.sh;
      };
      artcraftCli = app: version: sha256: pkgs.stdenv.mkDerivation {
        pname = "${app}-cli";
        inherit version;
        src = pkgs.fetchurl {
          url = "https://github.com/storytold/${app}/releases/download/v${version}/${app}-${version}-linux-x86_64.tar.gz";
          inherit sha256;
        };
        nativeBuildInputs = [ pkgs.autoPatchelfHook ];
        buildInputs = [ pkgs.stdenv.cc.cc.lib ];
        dontBuild = true;
        installPhase = ''
          install -Dm755 bin/${app}-cli "$out/bin/${app}-cli"
        '';
        meta.mainProgram = "${app}-cli";
      };
      artcraft = {
        texturecraft = artcraftCli "texturecraft" "0.7.3"
          "f60e0afed85e8a9a8eac5d8f880f1e0762c04ea36733cc2bd65ff2beac1e2d4e";
        materialcraft = artcraftCli "materialcraft" "0.5.0"
          "f7a3edc749fb650e0504d7256019d9f54fb9f626b420f29c94b8f8225ff03f39";
      };
    in {
      packages.${system} = artcraft // {
        inherit unreal;
        blender = blenderEditor;
        blender-mcp = blenderMcp;
      };

      checks.${system}.asset-tools = pkgs.runCommand "check-asset-tools" {
        nativeBuildInputs = [ blenderEditor blenderMcp artcraft.materialcraft artcraft.texturecraft ];
      } ''
        export HOME="$TMPDIR"
        blender -b --python-expr '
        import bpy
        prefs = bpy.context.preferences.addons["blender_mcp"].preferences
        assert (prefs.bind_address, prefs.port) == ("127.0.0.1", ${blenderPort})
        '
        mcp-for-blender --help >/dev/null
        materialcraft-cli --version
        texturecraft-cli --version
        touch "$out"
      '';

      devShells.${system}.default = pkgs.mkShell {
        packages = [
          pkgs.git
          pkgs.ffmpeg
          pkgs.python3
          unreal
          blenderEditor
          (pkgs.writeShellScriptBin "mcp-for-blender" ''exec ${pkgs.lib.getExe blenderMcp} "$@"'')
          artcraft.texturecraft
          artcraft.materialcraft
        ];
      };
    };
}
