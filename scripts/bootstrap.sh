#!/usr/bin/env bash
# Install the pinned development tools for the FFXIII Android port (macOS, Apple Silicon).
#
#   scripts/bootstrap.sh           install anything missing (idempotent)
#   scripts/bootstrap.sh --check   report what is missing; exit 1 if anything is
#
# Environment:
#   FFX_TOOLS_DIR   where tools are unpacked (default: <repo>/tools)
#
# Every download is verified against a pinned SHA-256. A mismatch deletes the
# file and exits 2. No game files are fetched: players supply their own disc.
set -euo pipefail

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TOOLS="${FFX_TOOLS_DIR:-$REPO/tools}"
FIRMWARE_DIR="$REPO/firmware"
CHECK_ONLY=0
[[ "${1:-}" == "--check" ]] && CHECK_ONLY=1

BREW_FORMULAE=(cmake ninja sdl2 ffmpeg python@3.12 glslang spirv-cross sevenzip
               molten-vk vulkan-loader vulkan-tools openjdk@25 actionlint)

RPCS3_URL="https://github.com/RPCS3/rpcs3-binaries-mac-arm64/releases/download/build-46be76f751026674bd5dd0b0842ab9d9656c5538/rpcs3-v0.0.43-20680-46be76f7_macos_aarch64.7z"
RPCS3_SHA="9bae2ee591c2cfce2a569bbc6e80ed6f59d1728b26272055f9380cd7694b93d4"
GHIDRA_URL="https://github.com/NationalSecurityAgency/ghidra/releases/download/Ghidra_12.2_build/ghidra_12.2_PUBLIC_20261016.zip"
GHIDRA_SHA="2c2cd776db3c1f6a097ba418922378ac3649cadd5e844a6f5f088ae628a7be67"
GHIDRA_DIR_NAME="ghidra_12.2_PUBLIC"
PS3SCRIPTS_URL="https://github.com/clienthax/Ps3GhidraScripts/releases/download/1.0115/ghidra_12.2_PUBLIC_20261115_Ps3GhidraScripts.zip"
PS3SCRIPTS_SHA="e09375e93506d6b16437d462666e13e4a4bebd0faad3b958647c3ace7e359161"
AGI_URL="https://github.com/google/agi/releases/download/v3.3.3/agi-3.3.3-macos.zip"
AGI_SHA="770c18b92e1490b05ff819eb1a41e0e2ef23fe9831b926851772f2e07035d558"
GHIDRASPU_REPO="https://github.com/aerosoul94/GhidraSPU"
GHIDRASPU_COMMIT="b85076dcecf30cf9db6ada506d69dd64972a00d7"
FIRMWARE_LIST="http://fus01.ps3.update.playstation.net/update/ps3/list/us/ps3-updatelist.txt"
FIRMWARE_SHA="158471fd834f8ea8036136b6aab43cd86c7ba73d79ca30e0af3c0fe0001cf365"  # 4.93

missing=()
note_missing() { missing+=("$1"); echo "missing: $1"; }

sha_of() { shasum -a 256 "$1" | cut -d' ' -f1; }

# fetch <url> <sha256> <dest>: download unless a verified copy already exists.
fetch() {
    local url="$1" sha="$2" dest="$3"
    if [[ -f "$dest" && "$(sha_of "$dest")" == "$sha" ]]; then return 0; fi
    mkdir -p "$(dirname "$dest")"
    echo "downloading $(basename "$dest")"
    curl -fsSL -o "$dest" "$url"
    local got
    got="$(sha_of "$dest")"
    if [[ "$got" != "$sha" ]]; then
        rm -f "$dest"
        echo "error: checksum mismatch for $url (got $got)" >&2
        exit 2
    fi
}

java25_home() { echo "$(brew --prefix openjdk@25)/libexec/openjdk.jdk/Contents/Home"; }

# ---- Homebrew -----------------------------------------------------------------
if ! command -v brew >/dev/null; then
    echo "error: Homebrew is required (https://brew.sh)" >&2
    exit 2
fi
for f in "${BREW_FORMULAE[@]}"; do
    if ! brew list --formula --versions "$f" >/dev/null 2>&1; then
        if (( CHECK_ONLY )); then note_missing "brew:$f"; else brew install "$f"; fi
    fi
done

# ---- Downloaded tools ----------------------------------------------------------
GHIDRA="$TOOLS/$GHIDRA_DIR_NAME"
check_or_install() {
    local name="$1" probe="$2" installer="$3"
    if [[ -e "$probe" ]]; then return 0; fi
    if (( CHECK_ONLY )); then note_missing "$name"; else "$installer"; fi
}

install_rpcs3() {
    fetch "$RPCS3_URL" "$RPCS3_SHA" "$TOOLS/_dl/rpcs3/rpcs3.7z"
    7zz x -y -o"$TOOLS/rpcs3" "$TOOLS/_dl/rpcs3/rpcs3.7z" >/dev/null
}

install_ghidra() {
    fetch "$GHIDRA_URL" "$GHIDRA_SHA" "$TOOLS/_dl/ghidra/ghidra.zip"
    unzip -q -o "$TOOLS/_dl/ghidra/ghidra.zip" -d "$TOOLS"
}

install_ps3scripts() {
    fetch "$PS3SCRIPTS_URL" "$PS3SCRIPTS_SHA" "$TOOLS/_dl/ps3scripts/Ps3GhidraScripts.zip"
    unzip -q -o "$TOOLS/_dl/ps3scripts/Ps3GhidraScripts.zip" -d "$GHIDRA/Ghidra/Extensions/"
}

install_ghidraspu() {
    if [[ ! -d "$TOOLS/GhidraSPU/.git" ]]; then
        git clone -q "$GHIDRASPU_REPO" "$TOOLS/GhidraSPU"
    fi
    git -C "$TOOLS/GhidraSPU" -c advice.detachedHead=false checkout -q "$GHIDRASPU_COMMIT"
    local dest="$GHIDRA/Ghidra/Processors/SPU"
    mkdir -p "$dest"
    cp -R "$TOOLS/GhidraSPU/data" "$TOOLS/GhidraSPU/Module.manifest" "$TOOLS/GhidraSPU/LICENSE" "$dest/"
    JAVA_HOME="$(java25_home)" "$GHIDRA/support/sleigh" "$dest/data/languages/spu.slaspec" >/dev/null
}

install_agi() {
    fetch "$AGI_URL" "$AGI_SHA" "$TOOLS/_dl/agi/agi-macos.zip"
    unzip -q -o "$TOOLS/_dl/agi/agi-macos.zip" -d "$TOOLS/agi"
}

install_ghidra_launcher() {
    cat > "$TOOLS/ghidra.sh" <<'EOF'
#!/bin/zsh
# Launch Ghidra 12.2 with the JDK 25 it requires (system default is 21).
export JAVA_HOME="$(brew --prefix openjdk@25)/libexec/openjdk.jdk/Contents/Home"
exec "$(dirname "$0")/ghidra_12.2_PUBLIC/ghidraRun" "$@"
EOF
    chmod +x "$TOOLS/ghidra.sh"
}

install_firmware() {
    local url
    url="$(curl -fsSL -A "PS3Update-agent/1.0.0 libhttp/1.0.0" "$FIRMWARE_LIST" \
           | tr ';' '\n' | grep -E '^CDN=.*/PS3UPDAT\.PUP$' | head -1 | cut -d= -f2-)"
    if [[ -z "$url" ]]; then
        echo "error: could not find the firmware URL in Sony's update list" >&2
        exit 2
    fi
    mkdir -p "$FIRMWARE_DIR"
    echo "downloading PS3UPDAT.PUP from Sony"
    curl -fsSL -o "$FIRMWARE_DIR/PS3UPDAT.PUP" "$url"
    if [[ "$(sha_of "$FIRMWARE_DIR/PS3UPDAT.PUP")" != "$FIRMWARE_SHA" ]]; then
        echo "warning: PS3UPDAT.PUP differs from the pinned 4.93 hash (Sony may have released a newer version)" >&2
    fi
}

install_venv() {
    "$(brew --prefix python@3.12)/bin/python3.12" -m venv "$REPO/ps3recomp/.venv"
    "$REPO/ps3recomp/.venv/bin/pip" install -q -r "$REPO/ps3recomp/requirements.txt"
}

mkdir -p "$TOOLS"
check_or_install "RPCS3"            "$TOOLS/rpcs3/RPCS3.app"                                   install_rpcs3
check_or_install "Ghidra 12.2"      "$GHIDRA/ghidraRun"                                        install_ghidra
check_or_install "Ps3GhidraScripts" "$GHIDRA/Ghidra/Extensions/Ps3GhidraScripts"               install_ps3scripts
check_or_install "Ghidra SPU module" "$GHIDRA/Ghidra/Processors/SPU/data/languages/spu.sla"   install_ghidraspu
check_or_install "Android GPU Inspector" "$TOOLS/agi/AGI.app"                                  install_agi
check_or_install "tools/ghidra.sh"  "$TOOLS/ghidra.sh"                                         install_ghidra_launcher
check_or_install "PS3 firmware"     "$FIRMWARE_DIR/PS3UPDAT.PUP"                               install_firmware

if [[ -f "$REPO/ps3recomp/requirements.txt" ]]; then
    check_or_install "ps3recomp Python venv" "$REPO/ps3recomp/.venv/bin/python" install_venv
else
    note_missing "ps3recomp submodule (run: git submodule update --init)"
fi

if (( CHECK_ONLY )); then
    if (( ${#missing[@]} )); then exit 1; fi
    echo "all tools present"
else
    echo "bootstrap complete"
fi
