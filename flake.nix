{
  description = "ImFlatBuffers C++20 development environment";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixpkgs-unstable";

  # Nixpkgs 26.11 dropped Intel macOS support.
  inputs.intelDarwin.url = "github:NixOS/nixpkgs/nixpkgs-26.05-darwin";

  outputs = { nixpkgs, intelDarwin, ... }: {
    devShells = nixpkgs.lib.genAttrs [
      "aarch64-darwin"
      "x86_64-darwin"
      "aarch64-linux"
      "x86_64-linux"
    ] (system:
      let
        source = if system == "x86_64-darwin" then intelDarwin else nixpkgs;
        pkgs = source.legacyPackages.${system};
      in {
        default = pkgs.mkShell {
          # Applies to the entire default shell, including Release. The original reason
          # is unknown. Reassess the need and scope with Linux build results.
          hardeningDisable = [ "fortify" ];
          nativeBuildInputs = with pkgs; [
            cmake
            ninja
            pkg-config
            git
            flatbuffers
            sdl3
            gitleaks
          ] ++ pkgs.lib.optionals pkgs.stdenv.hostPlatform.isLinux [
            wayland-scanner
          ];
          buildInputs = pkgs.lib.optionals pkgs.stdenv.hostPlatform.isLinux (with pkgs; [
            libx11
            libxcb
            libxext
            libxrandr
            libxcursor
            libxi
            libxfixes
            libxscrnsaver
            libxtst
            libxkbcommon
            wayland
            wayland-protocols
            libGL
          ]);
        };
        web = pkgs.mkShell {
          nativeBuildInputs = with pkgs; [
            emscripten
            cmake
            ninja
            git
            python3
            flatbuffers
          ];
        };
      });
  };
}
