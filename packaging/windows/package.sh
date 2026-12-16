#!/usr/bin/env bash
# Builds the Windows Rush release: PS4Port.exe (the launcher,
# frozen with PyInstaller so players need no Python), Play PS4Port.exe, bb-probe.exe with the
# MSYS2 CLANG64 DLLs it needs, the preparation scripts and run.py. Run from an MSYS2 CLANG64
# shell after `bash build.sh`. Freezing uses a Windows Python 3.11+ (python.org; WINPYTHON
# overrides) and a private venv in out/pyenv with PyInstaller and Pillow.
set -euo pipefail
cd -- "$(dirname -- "$0")/../.."
source ./msys2-env.sh
[[ -f out/bb-probe.exe && -f out/bb-gpu-capabilities.exe && -f out/bb-play.exe ]] || { echo 'Build first: bash build.sh' >&2; exit 1; }

# A Windows Python (not MSYS2's) for PyInstaller.
python=${WINPYTHON:-}
if [[ -z $python && ! -x out/pyenv/Scripts/python.exe ]]; then
    for candidate in /c/Python3*/python.exe "${LOCALAPPDATA:-/c/Users/$(id -un)/AppData/Local}"/Programs/Python/Python3*/python.exe; do
        [[ -x $candidate ]] && python=$candidate
    done
fi
[[ -n $python || -x out/pyenv/Scripts/python.exe ]] || { echo 'Need a Windows Python 3 (python.org) or WINPYTHON=path\to\python.exe' >&2; exit 1; }
# Windows Python needs USERPROFILE (some MSYS2 shells start without it).
export USERPROFILE=${USERPROFILE:-$(cygpath -w "/c/Users/$(id -un)")}
if [[ ! -x out/pyenv/Scripts/python.exe ]]; then
    "$python" -m venv out/pyenv
fi
[[ -n ${RUSH_OFFLINE:-} ]] || out/pyenv/Scripts/python.exe -m pip install -q --disable-pip-version-check pyinstaller pillow iced-x86 pynacl==1.6.2 iroh==1.2.0
# The scripts run inside PS4Port.exe (--script): the standard modules they import come along.
hidden=()
for module in _cffi_backend argparse base64 collections hashlib json re shutil struct tempfile zlib ctypes.wintypes \
              port_i18n port_i18n_texts port_widgets bbport_steam PIL.ImageTk iced_x86 xml.etree.ElementTree; do
    hidden+=(--hidden-import "$module")
done
out/pyenv/Scripts/python.exe -m PyInstaller --noconfirm --clean --log-level WARN --windowed \
    --collect-binaries iroh --name PS4Port --icon "$(cygpath -w "$PWD/launcher/port.ico")" --distpath out/rush-dist \
    --workpath out/rush-work --specpath out/rush-work --paths "$(cygpath -w "$PWD/scripts")" \
    --paths "$(cygpath -w "$PWD/launcher")" \
    "${hidden[@]}" \
    "$(cygpath -w "$PWD/launcher/port_launcher.py")"


# Start from the launcher's fresh PyInstaller output. Never package a playable installation.
dest=out/rush-dist/PS4Port
mkdir -p "$dest"/{bin,launcher,scripts,notes,licenses}
cp launcher/port.ico launcher/port.png launcher/rush.png "$dest/launcher/"
llvm-strip --strip-debug -o "$dest/bin/bb-probe.exe" "${RUSH_PROBE:-out/bb-probe.exe}"
llvm-strip --strip-debug -o "$dest/bin/bb-gpu-capabilities.exe" out/bb-gpu-capabilities.exe
clang++ -std=c++20 -O3 tools/odyssey_palette.cpp -o "$dest/bin/odyssey-palette.exe"
ldd "$dest/bin/"*.exe | awk '/\/clang64\/bin\// {print $3}' | sort -u | while read -r dll; do
    cp -u "$dll" "$dest/bin/"
done
cp scripts/{prepare,link_modules,link_libc,content_profile,trophies,isa_rewrite,rush_prepare,rush_anime,rush_english}.py "$dest/scripts/"
cp scripts/english_phrases.tsv "$dest/scripts/"
cp tools/{heaven_fast,rush_archive,odyssey_art,odyssey_palette_index,odyssey_skins}.py "$dest/scripts/"
cp src/rotation.hpp src/rotation_skins.inc "$dest/scripts/"
cp run.py README.md LICENSE "$dest/"
cp docs/jojo/coop-lab.md "$dest/PARTY.md"
cp out/pyenv/Lib/site-packages/pynacl-*.dist-info/licenses/LICENSE "$dest/licenses/PyNaCl.txt"
cp out/pyenv/Lib/site-packages/pynacl-*.dist-info/licenses/licenses/LICENSE.libsodium.txt "$dest/licenses/libsodium.txt"
cp out/pyenv/Lib/site-packages/iroh-*.dist-info/licenses/LICENSE-MIT "$dest/licenses/iroh-MIT.txt"
cp out/pyenv/Lib/site-packages/iroh-*.dist-info/licenses/LICENSE-APACHE "$dest/licenses/iroh-APACHE.txt"
cp out/pyenv/Lib/site-packages/cffi-*.dist-info/licenses/LICENSE "$dest/licenses/cffi.txt"
cp docs/releases/v*.md "$dest/notes/"
printf 'Eyes of Heaven Rush\n' > "$dest/rush.txt"
git rev-parse --short "${RUSH_REF:-HEAD}" > "$dest/commit.txt"
cp packaging/windows/licenses/*.txt "$dest/licenses/"
for license in gpu/third_party/wepoll/LICENSE:wepoll gpu/third_party/httplib/LICENSE:cpp-httplib; do
    if [[ -f ${license%%:*} ]]; then cp "${license%%:*}" "$dest/licenses/${license##*:}-LICENSE.txt"; fi
done
for package in protobuf abseil-cpp openssl miniupnpc zlib; do
    license=/clang64/share/licenses/$package/LICENSE
    if [[ -f $license ]]; then cp "$license" "$dest/licenses/$package-LICENSE.txt"; fi
done
out/pyenv/Scripts/python.exe packaging/windows/rush_zip.py
