# Building 4PlayersCoop v2.2.0 for Windows x64

For installation, use the compiled Windows ZIP from [GitHub Releases](https://github.com/vyksav/4PlayersCoop/releases) and the [player guide](README.md). This document covers the **v2.2.0** build targeting **Vodka-Continued 1.1.3** (`x86-64-v3`, fat LTO).

## Choose the source

- **Matching v2.2.0 Corresponding Source ZIP.** Extract `4PlayersCoop-v2.2.0-Corresponding-Source.zip` to a short path (such as `C:\coop`) and follow [Rebuild from Corresponding Source](#rebuild-from-corresponding-source-offline). All patches, vendored Rust crates, FidelityFX shader inputs, and C++ trees are already staged.
- **Current checkout.** Follow [Build from a checkout](#build-from-a-checkout) using the pinned upstream commits below.
- **Historical releases.** For `v2.1.0` (VODKA v0.7.3) or `v1.1.0` (LarpCity 1.2.4), use their respective [GitHub Releases](https://github.com/vyksav/4PlayersCoop/releases) and Corresponding Source archives. For `v1.0.0`, no Corresponding Source archive exists; only `patches/larp-v1.0.0-reconstructed.patch` is available, and exact correspondence to the original `v1.0.0` `larp-coop.exe` remains unverified.

## Toolchain and pinned inputs

Use a fresh x64 Developer PowerShell for VS 2022 with MSVC v143, MASM, Windows SDK `10.0.22621.0`, CMake 3.24+, Git, rustup with **Rust 1.98.1** (`x86_64-pc-windows-msvc`), and [Microsoft standalone DXC](https://github.com/microsoft/DirectXShaderCompiler/releases) (tested with `dxc_2026_11_26.zip`, file version `1.10.2611.19`; keep `dxil.dll` beside `dxc.exe`). Use a **short path** (e.g. `C:\coop`) to avoid DXC include path limits.

| Input | Pin / SHA-256 |
| --- | --- |
| [Vodka-Continued source](https://codefloe.com/ClemEsBot1/vodka-continued) | `main` commit `53ed9997baef85e850350df3c2cb2074ce408785` (identical code to tag `vodka-continued-1.1.3` `b2676aa6`, README only differs) |
| Host co-op patch | `patches/vodka-continued-coop.patch` (`8df9114d27fe921b82db5b6c3837906a1424e86733372c857e8cc6167f2cfe08`) |
| Core & SDK C++ trees (ScriptHook VI ABI 1.8 + idle overlay, MinHook, ImGui, Zycore, Zydis) | `4PlayersCoop-v2.1.0-Corresponding-Source.zip` (`4bd66043054d1ea26b29b0b51188882f9733733757c92af1c1efeb05bbabcf31`) |
| FidelityFX SDK v2.4.0 shader inputs | `GPUOpen-LibrariesAndSDKs/FidelityFX-SDK` commit `7539ae8b6568ad29ed78a753404351daf3b5cca7` (fetched via `scripts/fetch-ffx.ps1`) |

See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for full credits and licenses.

## Rebuild from Corresponding Source (offline)

Extract `4PlayersCoop-v2.2.0-Corresponding-Source.zip` into a short directory (e.g. `C:\coop`), open x64 Developer PowerShell in its root, verify `SHA256SUMS.txt`, and restore the `cc` crate's `src/target` folder name (stored as `target-sources` in the ZIP to keep it distinct from build output):

~~~powershell
$work = $PWD.Path
Get-Content SHA256SUMS.txt | ForEach-Object {
    if ($_ -notmatch '^([0-9a-f]{64})  (.+)$') { throw 'Invalid manifest' }
    if ((Get-FileHash -LiteralPath $Matches[2] -Algorithm SHA256).Hash.ToLowerInvariant() -ne $Matches[1]) { throw $_ }
}
if (Test-Path source/vendor/cc-1.11.3/src/target-sources) {
    Rename-Item -LiteralPath source/vendor/cc-1.11.3/src/target-sources -NewName target -ErrorAction Stop
}
$hostSrc = "$work/source/vodka-continued"
$env:LARP_FFX_DIR = "$work/source/fidelityfx"
$lock = '--frozen'
~~~

Then follow [Compile host, core, and plugin](#compile-host-core-and-plugin).

## Build from a checkout

From a fresh short work directory containing this repository checkout:

~~~powershell
$work = $PWD.Path
$rev = '53ed9997baef85e850350df3c2cb2074ce408785'
New-Item -ItemType Directory -Path source -ErrorAction Stop
git clone https://codefloe.com/ClemEsBot1/vodka-continued.git source/vodka-continued
git -C source/vodka-continued checkout $rev
git -C source/vodka-continued apply --check --whitespace=error-all "$work/patches/vodka-continued-coop.patch"
git -C source/vodka-continued apply "$work/patches/vodka-continued-coop.patch"

curl.exe -fL 'https://github.com/vyksav/4PlayersCoop/releases/download/v2.1.0/4PlayersCoop-v2.1.0-Corresponding-Source.zip' -o core.zip
if ((Get-FileHash core.zip -Algorithm SHA256).Hash.ToLowerInvariant() -ne '4bd66043054d1ea26b29b0b51188882f9733733757c92af1c1efeb05bbabcf31') { throw 'Core source mismatch' }
tar.exe -xf core.zip source/scripthook-vi source/minhook source/imgui source/zycore source/zydis

$hostSrc = "$work/source/vodka-continued"
$env:LARP_FFX_DIR = "$work/source/fidelityfx"
powershell -NoProfile -ExecutionPolicy Bypass -File "$hostSrc/scripts/fetch-ffx.ps1" -Dest $env:LARP_FFX_DIR
$lock = '--locked'
~~~

## Compile host, core, and plugin

~~~powershell
$env:DXC = 'C:\dxc\bin\x64\dxc.exe'  # path to standalone DXC
$env:CARGO_PROFILE_RELEASE_LTO = 'fat'
$env:CARGO_PROFILE_RELEASE_CODEGEN_UNITS = '1'
$env:CARGO_ENCODED_RUSTFLAGS = "--remap-path-prefix=$env:USERPROFILE=/build`x1f-C`x1ftarget-cpu=x86-64-v3`x1f-C`x1flink-arg=/PDBALTPATH:%_PDB%"
$env:VODKA_BUILD_ID = '4playerscoop-v2.2.0'

Push-Location $hostSrc
try {
    cargo +1.98.1 test $lock -p larp-hle --lib gameinput::
    if ($LASTEXITCODE) { throw 'GameInput tests failed' }
    cargo +1.98.1 test $lock -p larp --bin vodka first_person_fov::
    if ($LASTEXITCODE) { throw 'FOV tests failed' }
    cargo +1.98.1 build $lock --release -p larp --bin vodka --target x86_64-pc-windows-msvc
    if ($LASTEXITCODE) { throw 'Host build failed' }
    Copy-Item target/x86_64-pc-windows-msvc/release/vodka.exe "$work/vodka-coop.exe"
} finally { Pop-Location }

$deps = foreach ($lib in 'minhook','imgui','zycore','zydis') {
    "-DFETCHCONTENT_SOURCE_DIR_$($lib.ToUpperInvariant())=$work/source/$lib"
}
cmake -S probe -B plugin -G 'Visual Studio 17 2022' -A x64 -T v143 -DCMAKE_SYSTEM_VERSION=10.0.22621.0 `
    "-DSHVI_SOURCE_DIR=$work/source/scripthook-vi" -DLARP_BUILD_SHVI_CAMERA_CORE=ON `
    -DFETCHCONTENT_FULLY_DISCONNECTED=ON @deps
if ($LASTEXITCODE) { throw 'CMake configure failed' }
cmake --build plugin --config Release --target larp_camera_core story_probe coop_regression
if ($LASTEXITCODE) { throw 'Plugin build failed' }
ctest --test-dir plugin -C Release -R '^coop_regression$' --no-tests=error --output-on-failure
~~~

Outputs are `vodka-coop.exe`, `plugin/shvi/Release/shvi_core.dll`, and `plugin/Release/story_probe.asi`. Copy the C++ outputs into `runtime/shvi/` and `runtime/shvi/plugins/` and regenerate `SHA256SUMS.txt` and `PROVENANCE.json` for local builds.

## Verify correspondence and distribute

Each release ZIP contains `SHA256SUMS.txt` for its shipped files and the matching `PROVENANCE.json`. For network distribution under GPLv3 section 6(d), provide `4PlayersCoop-v2.2.0-Corresponding-Source.zip` alongside `4PlayersCoop-v2.2.0-Windows-x64.zip` at no extra charge for as long as the binaries are offered, preserving [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) and `LICENSE`.
