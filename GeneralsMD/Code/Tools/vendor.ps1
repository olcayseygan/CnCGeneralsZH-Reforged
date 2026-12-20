# Fetches the third-party sources the build needs and this repository does not carry.
#
# EA stripped them from the source release and they are not ours to commit, so every fresh clone
# has to get them once. build.bat runs this before it configures; running it again when everything
# is in place costs one directory check per library and nothing else.
#
#   -Force      re-fetch even what is already there
#   -NoAddons   leave the art add-ons (rebuilt models, HD textures) out; ZHR_NO_ADDONS=1 does the
#               same for build.bat, which passes no switch
#
# What it cannot get is the game itself: the .big files from a Zero Hour install go next to
# generals.exe in GeneralsMD\Run, and the base game's in Run\ZH_Generals. The game says so on
# startup when they are missing.
[CmdletBinding()]
param([switch] $Force, [switch] $NoAddons)
if ($env:ZHR_NO_ADDONS -eq '1') { $NoAddons = $true }

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'

$codeRoot = Split-Path -Parent $PSScriptRoot
$libraries = Join-Path $codeRoot 'Libraries'
$runFolder = Join-Path (Split-Path -Parent $codeRoot) 'Run'
$work = Join-Path $env:TEMP 'zhr-vendor'

function Step($message) { Write-Host "[vendor] $message" }

function Get-File($url, $destination) {
  if (Test-Path $destination) { return $destination }
  New-Item -ItemType Directory -Force -Path (Split-Path -Parent $destination) | Out-Null
  Step "downloading $(Split-Path -Leaf $destination)"
  Invoke-WebRequest -Uri $url -OutFile $destination -UseBasicParsing
  return $destination
}

# Unpacks into a folder of its own and hands back whatever single directory the archive contained,
# which for a GitHub source zip is the repository at that commit.
function Expand-Source($archive, $name) {
  $target = Join-Path $work $name
  if (Test-Path $target) { Remove-Item -Recurse -Force $target }
  New-Item -ItemType Directory -Force -Path $target | Out-Null
  Step "unpacking $name"
  if ($archive -match '\.tar\.(gz|bz2)$') {
    tar -xf $archive -C $target
  } else {
    Expand-Archive -Path $archive -DestinationPath $target -Force
  }
  $entries = @(Get-ChildItem $target)
  if ($entries.Count -eq 1 -and $entries[0].PSIsContainer) { return $entries[0].FullName }
  return $target
}

function Copy-Files($sourceFiles, $destination) {
  New-Item -ItemType Directory -Force -Path $destination | Out-Null
  foreach ($file in $sourceFiles) { Copy-Item $file.FullName (Join-Path $destination $file.Name) -Force }
}

# The files directly in a folder with one of these extensions. Get-ChildItem -Include is not that:
# without -Recurse it silently matches nothing, which is how the first run of this copied no zlib.
function Get-TopLevel($folder, [string[]] $extensions) {
  Get-ChildItem $folder -File | Where-Object { $extensions -contains $_.Extension }
}

# --- zlib 1.1.4, flat. maketree.c is a generator with its own main() and does not belong in the lib.
function Install-Zlib {
  $destination = Join-Path $libraries 'Source\Compression\ZLib'
  if ((Test-Path (Join-Path $destination 'deflate.c')) -and -not $Force) { return }
  $archive = Get-File 'https://zlib.net/fossils/zlib-1.1.4.tar.gz' (Join-Path $work 'zlib-1.1.4.tar.gz')
  $source = Expand-Source $archive 'zlib'
  Copy-Files (Get-TopLevel $source @('.c', '.h') | Where-Object { $_.Name -ne 'maketree.c' }) $destination
  Step "zlib 1.1.4 -> Libraries\Source\Compression\ZLib"
}

# --- LZH-Light 1.0. Lzhl_tcp.cpp is a socket layer nothing calls; Test.c has its own main().
function Install-Lzhl {
  $header = Join-Path $libraries 'Source\Compression\LZHCompress\CompLibHeader'
  $sourceFolder = Join-Path $libraries 'Source\Compression\LZHCompress\CompLibSource'
  if ((Test-Path (Join-Path $sourceFolder 'Lzhl.cpp')) -and -not $Force) { return }
  $archive = Get-File 'https://github.com/TheSuperHackers/lzhl-1.0/archive/dfd96e2.zip' (Join-Path $work 'lzhl.zip')
  $source = Expand-Source $archive 'lzhl'
  Copy-Files (Get-ChildItem $source -File -Filter *.h) $header
  Copy-Files (Get-TopLevel $source @('.cpp', '.tbl') |
    Where-Object { $_.Name -notin @('Lzhl_tcp.cpp', 'Test.c') }) $sourceFolder
  Step "LZH-Light 1.0 -> Libraries\Source\Compression\LZHCompress"
}

# --- The fork's one change to LZH-Light, Libraries\Source\lzhl-clear-history.patch: LZBuffer's history
# starts cleared (vendor.sh says why).  Windows compiles LZH-Light too, so it gets the same patch, and a
# copy fetched before the patch existed gets it on the next build.
function Install-LzhlPatch {
  $destination = Join-Path $libraries 'Source\Compression\LZHCompress\CompLibHeader'
  $header = Join-Path $destination '_lz.h'
  if (Select-String -LiteralPath $header -Pattern 'Zero Hour Reforged: altered' -SimpleMatch -Quiet) { return }
  # The patch with the header's own line endings: the fetched header is LF, and a checkout made before
  # .gitattributes pinned the patch to LF holds a CRLF copy of it (core.autocrlf), which matches no line.
  $text = [IO.File]::ReadAllText((Join-Path $libraries 'Source\lzhl-clear-history.patch')) -replace "`r`n", "`n"
  if ([IO.File]::ReadAllText($header).Contains("`r`n")) { $text = $text -replace "`n", "`r`n" }
  $patch = Join-Path $work 'lzhl-clear-history.patch'
  [IO.File]::WriteAllText($patch, $text)
  # without the ceiling git finds this checkout around the folder and skips the patch as outside it
  $env:GIT_CEILING_DIRECTORIES = Join-Path $libraries 'Source'
  try { git -C $destination -c core.autocrlf=false apply $patch }
  finally { Remove-Item Env:GIT_CEILING_DIRECTORIES }
  if (-not (Select-String -LiteralPath $header -Pattern 'Zero Hour Reforged: altered' -SimpleMatch -Quiet)) {
    throw "lzhl-clear-history.patch did not apply to Libraries\Source\Compression\LZHCompress"
  }
  Step "lzhl-clear-history.patch -> Libraries\Source\Compression\LZHCompress"
}

# --- DirectX 8 headers and import libraries. extra\ is not wholesale-copyable: basetsd.h, d3d.h,
# ddraw.h and dsound.h there shadow the modern Windows SDK and break winnt.h. Three files from it
# are needed, because ww3d2\pointgr.cpp includes D3DXMath.h.
function Install-DirectX {
  $include = Join-Path $libraries 'DirectX\Include'
  $lib = Join-Path $libraries 'DirectX\Lib'
  if ((Test-Path (Join-Path $include 'd3d8.h')) -and -not $Force) { return }
  $archive = Get-File 'https://github.com/TheSuperHackers/min-dx8-sdk/archive/7bddff8.zip' (Join-Path $work 'dx8.zip')
  $source = Expand-Source $archive 'dx8'
  Copy-Files (Get-TopLevel $source @('.h', '.inl')) $include
  Copy-Files (Get-ChildItem $source -File -Filter *.lib) $lib
  Copy-Files (Get-ChildItem (Join-Path $source 'extra') -File |
    Where-Object { $_.Name -in @('d3dxmath.h', 'd3dxmath.inl', 'd3dxerr.h') }) $include
  Step "min-dx8-sdk -> Libraries\DirectX"
}

# --- GameSpy SDK, whole repository. It brings its own CMakeLists, which CMakeLists.txt adds.
function Install-GameSpy {
  $destination = Join-Path $libraries 'Source\GameSpy'
  if ((Test-Path (Join-Path $destination 'CMakeLists.txt')) -and -not $Force) { return }
  $archive = Get-File 'https://github.com/TheSuperHackers/GamespySDK/archive/b1b77d8.zip' (Join-Path $work 'gamespy.zip')
  $source = Expand-Source $archive 'gamespy'
  # Every one of these folders holds a committed .gitignore that keeps the code out of the
  # repository. Emptying the folder first takes that with it, and then the whole SDK shows up as
  # untracked - which is how 780 files of third-party source nearly went into a commit.
  $keep = Join-Path $destination '.gitignore'
  $kept = if (Test-Path $keep) { Get-Content $keep -Raw } else { $null }
  if (Test-Path $destination) { Remove-Item -Recurse -Force $destination }
  New-Item -ItemType Directory -Force -Path $destination | Out-Null
  Copy-Item (Join-Path $source '*') $destination -Recurse -Force
  if ($null -ne $kept) { Set-Content -Path $keep -Value $kept -NoNewline }
  Step "GamespySDK -> Libraries\Source\GameSpy"
}

# --- miniaudio 0.11.25, the one header and its one implementation file, the same pin as vendor.sh.
# Windows plays through XAudio2 but records -wav through miniaudio's mix (miles_dispatch.cpp), the
# one the logic clock can move. Copied file by file so the committed .gitignore is left alone.
function Install-Miniaudio {
  $destination = Join-Path $libraries 'Source\miniaudio'
  if ((Test-Path (Join-Path $destination 'miniaudio.c')) -and -not $Force) { return }
  $archive = Get-File 'https://github.com/mackron/miniaudio/archive/9634bedb5b5a2ca38c1ee7108a9358a4e233f14d.zip' (Join-Path $work 'miniaudio-0.11.25.zip')
  $source = Expand-Source $archive 'miniaudio'
  foreach ($name in @('miniaudio.h', 'miniaudio.c', 'LICENSE')) {
    Copy-Item (Join-Path $source $name) (Join-Path $destination $name) -Force
  }
  Step "miniaudio 0.11.25 -> Libraries\Source\miniaudio"
}

# --- mbedTLS 3.6.7 (Apache-2.0), the long-term-support line: the TLS under the online service's lobby
# connection (GameNetwork\Online), the same pin as vendor.sh. The tarball is checked against the sha256
# the release publishes beside it. Only include\, library\ and the licence are copied; CMakeLists.txt
# compiles library\*.c itself, so upstream's build, programs and tests stay out.
function Install-Mbedtls {
  $destination = Join-Path $libraries 'Source\mbedtls'
  $versionHeader = Join-Path $destination 'include\mbedtls\build_info.h'
  if ((Test-Path $versionHeader) -and -not $Force -and
      (Select-String -LiteralPath $versionHeader -Pattern 'MBEDTLS_VERSION_STRING         "3.6.7"' -SimpleMatch -Quiet)) { return }
  $sha = 'A7E8BCBEC0E6F761B4AF24F25677626B35F762F68EEF79C08677A363212D11F6'
  $archive = Get-File 'https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.7/mbedtls-3.6.7.tar.bz2' (Join-Path $work 'mbedtls-3.6.7.tar.bz2')
  $hash = (Get-FileHash $archive -Algorithm SHA256).Hash
  if ($hash -ne $sha) {
    Remove-Item $archive -ErrorAction SilentlyContinue
    throw "mbedtls-3.6.7.tar.bz2 downloaded with hash $hash, and the release was published as $sha"
  }
  $source = Expand-Source $archive 'mbedtls'
  # folder by folder, so the committed .gitignore stays
  foreach ($name in @('include', 'library')) {
    $target = Join-Path $destination $name
    if (Test-Path $target) { Remove-Item -Recurse -Force $target }
    Copy-Item (Join-Path $source $name) $target -Recurse -Force
  }
  Copy-Item (Join-Path $source 'LICENSE') (Join-Path $destination 'LICENSE') -Force
  Step "mbedTLS 3.6.7 -> Libraries\Source\mbedtls"
}

# --- NVIDIA's NGX SDK for DLSS Super Resolution, out of the Streamline SDK's public release, checked
# against the sha256 of the archive as it was first taken. Only the headers, the x64 import libraries,
# nvngx_dlss.dll (the model, NVIDIA's to redistribute with the game under its licence) and the licences
# are kept; CMakeLists.txt builds zhr_dlss.dll on them. The archive is 276 MB, so it is fetched once.
function Install-Ngx {
  $destination = Join-Path $libraries 'Source\NGX'
  $stamp = Join-Path $destination 'streamline-2.14.16'
  if ((Test-Path $stamp) -and -not $Force) { return }
  $sha = '32041E51DB0CAB709A271B72A352281B690C2ABBD669A827809401A5DD23956B'
  $archive = Get-File 'https://github.com/NVIDIA-RTX/Streamline/releases/download/v2.14.16/streamline-sdk-v2.14.16.zip' (Join-Path $work 'streamline-sdk-v2.14.16.zip')
  $hash = (Get-FileHash $archive -Algorithm SHA256).Hash
  if ($hash -ne $sha) {
    Remove-Item $archive -ErrorAction SilentlyContinue
    throw "streamline-sdk-v2.14.16.zip downloaded with hash $hash, and it was taken as $sha"
  }
  $target = Join-Path $work 'ngx'
  if (Test-Path $target) { Remove-Item -Recurse -Force $target }
  New-Item -ItemType Directory -Force -Path $target | Out-Null
  Step 'unpacking the NGX SDK'
  tar -xf $archive -C $target external/ngx-sdk bin/x64/nvngx_dlss.dll bin/x64/nvngx_dlss.license.txt
  # folder by folder, so the committed .gitignore stays
  foreach ($name in @('include', 'lib')) {
    $folder = Join-Path $destination $name
    if (Test-Path $folder) { Remove-Item -Recurse -Force $folder }
    Copy-Item (Join-Path $target "external\ngx-sdk\$name") $folder -Recurse -Force
  }
  New-Item -ItemType Directory -Force -Path (Join-Path $destination 'bin') | Out-Null
  Copy-Item (Join-Path $target 'bin\x64\nvngx_dlss.dll') (Join-Path $destination 'bin') -Force
  Copy-Item (Join-Path $target 'bin\x64\nvngx_dlss.license.txt') (Join-Path $destination 'bin') -Force
  Copy-Item (Join-Path $target 'external\ngx-sdk\license.txt') (Join-Path $destination 'license.txt') -Force
  Set-Content -Path $stamp -Value $sha
  Step "NGX SDK (Streamline 2.14.16) -> Libraries\Source\NGX"
}

# --- The fork's own upscaled art: every 3D texture at twice its size, and the ground, and the
# rebuilt models, one Reforged<Side>.big per side that Tools\artpack.py packs, and the structures'
# fracture sets in ReforgedFracture.big, cut from retail models and so never in git either. Not in git -
# ReforgedTextures.big alone is a gigabyte, ten times
# what GitHub takes in a file, and LFS in a fork is billed to the parent repository.
#
# It comes from the release channel, the same place a player's launcher takes it from, and the
# channel's own _versions.json carries the sha256 of every file in the newest release. Reading the
# hash from there rather than pinning it here means regenerating the art does not leave this script
# lying.
#
# Two places it can come from, in this order:
#
#   1. the release channel, if this checkout knows one. This repository is public and does not name
#      it: the address comes from ZHR_CHANNEL_URL, or from the launcher checkout beside this one.
#   2. this repository's own art release on GitHub, which is where anyone who just cloned the
#      public repository gets it. art.json there lists each file with its sha256, so the hashes are
#      not pinned in this script and regenerating the art does not leave it lying.
#
# With neither, the step is skipped: the game plays at the textures it shipped with, and
# experiments/doku-upscale is where the art is made.
#
# ReforgedNormals.big, the generated normal maps, is left out: the game stopped reading them on
# 2026-10-06, and a channel release from before that still lists the archive.
$artPattern = 'Reforged(?!Normals).*\.big$'
$artRelease = 'https://github.com/olcayseygan/CnCGeneralsZH-Reforged/releases/download/art-latest'

function Get-ChannelUrl {
  if ($env:ZHR_CHANNEL_URL) { return $env:ZHR_CHANNEL_URL.TrimEnd('/') + '/' }
  $launcher = Join-Path (Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $codeRoot))) 'launcher\update.js'
  if (Test-Path $launcher) {
    $match = [regex]::Match((Get-Content $launcher -Raw), "CHANNEL_URL\s*=\s*'([^']+)'")
    if ($match.Success) { return $match.Groups[1].Value.TrimEnd('/') + '/' }
  }
  return $null
}

# Each source hands back the same shape: name, url, size and sha256 per file.
function Get-ArtFromChannel {
  $channelUrl = Get-ChannelUrl
  if (-not $channelUrl) { return @() }
  try {
    $versions = Invoke-RestMethod -Uri "${channelUrl}_versions.json" -UseBasicParsing
  } catch {
    Step 'the release channel is not reachable'
    return @()
  }
  $release = $versions.game | Select-Object -First 1
  # Every art archive is an add-on a player picks in the launcher (addons[].files; optional.models in
  # the first release that split them out), none of them in the mandatory files any more. A developer
  # gets them all unless -NoAddons, so a clone draws what the release draws. The game plays without
  # any of them and they are out of the multiplayer checksum.
  $files = @($release.files)
  if (-not $NoAddons) {
    $files += @($release.addons | Where-Object { $_ } | ForEach-Object { $_.files })
    if ($release.optional) { $files += @($release.optional.PSObject.Properties | ForEach-Object { $_.Value }) }
  }
  @($files | Where-Object { $_ -and $_.path -match $artPattern } | ForEach-Object {
    [pscustomobject]@{
      name   = Split-Path -Leaf $_.path
      url    = "$channelUrl$($release.folder)/$($_.path -replace '\\', '/')"
      size   = $_.size
      sha256 = $_.sha256
      date   = $release.date
    }
  })
}

function Get-ArtFromRelease {
  try {
    $manifest = Invoke-RestMethod -Uri "$artRelease/art.json" -UseBasicParsing
  } catch {
    return @()
  }
  @($manifest.files | Where-Object { $_.name -match $artPattern } | ForEach-Object {
    [pscustomobject]@{
      name   = $_.name
      url    = "$artRelease/$($_.name)"
      size   = $_.size
      sha256 = $_.sha256
    }
  })
}

function Install-Art {
  if ($NoAddons) { Step 'skipping the art add-ons (-NoAddons or ZHR_NO_ADDONS): the game draws what it shipped with' }
  $wanted = @(Get-ArtFromChannel)
  if ($wanted.Count -eq 0 -and -not $NoAddons) { $wanted = @(Get-ArtFromRelease) }
  if ($wanted.Count -eq 0) {
    Step 'no upscaled art is published yet, so the game will use the textures it shipped with'
    return
  }

  New-Item -ItemType Directory -Force -Path $runFolder | Out-Null
  foreach ($file in $wanted) {
    $target = Join-Path $runFolder $file.name
    if ((Test-Path $target) -and -not $Force) {
      if ((Get-FileHash $target -Algorithm SHA256).Hash -eq $file.sha256.ToUpper()) { continue }
      # A copy written after the release went out is one built here (ReforgedSkins.big before
      # v4.3.1 carried it was overwritten by the channel's older one on every build). An older copy
      # is a stale download and is replaced. The channel dates a release by its day only, so a copy
      # built on the day a release went out counts as newer too (ReforgedOptionPreviews.big, repacked
      # the afternoon v4.5.0 shipped, was put back to the channel's by the next build). The GitHub
      # release lists no date, so it always replaces.
      if ($file.date -and (Get-Item $target).LastWriteTime.Date -ge [datetime]$file.date) {
        Step "keeping local $($file.name), newer than the channel's; -Force replaces it"
        continue
      }
    }
    $partial = "$target.part"
    Step "downloading $($file.name) ($([Math]::Round($file.size / 1MB)) MB)"
    Invoke-WebRequest -Uri $file.url -OutFile $partial -UseBasicParsing
    $hash = (Get-FileHash $partial -Algorithm SHA256).Hash
    if ($hash -ne $file.sha256.ToUpper()) {
      Remove-Item $partial -ErrorAction SilentlyContinue
      throw "$($file.name) downloaded with hash $hash, and it was published as $($file.sha256)"
    }
    Move-Item $partial $target -Force
    Step "$($file.name) -> Run"
  }
}

New-Item -ItemType Directory -Force -Path $work | Out-Null
Install-Zlib
Install-Lzhl
Install-LzhlPatch
Install-DirectX
Install-GameSpy
Install-Miniaudio
Install-Mbedtls
Install-Ngx
# SDL3 is the platform layer for everything that is not Windows (decision 3 in PORTING.md). Windows
# keeps Win32Device, so it is not fetched here; vendor.sh fetches it, and says it skips DirectX the
# same way. The same holds for SDL3's Metal patch, Libraries\Source\sdl3-metal-windowless.patch:
# vendor.sh applies it, and there is nothing here to apply.
Step 'skipping SDL3: not Windows, and vendor.sh is what fetches it'
# glslang, SPIRV-Cross and SDL_shadercross compile the shader generators' SDL3 GPU target (decision 4).
# Windows compiles the D3D11 target with d3dcompiler_47.dll, so they are not fetched here.
Step 'skipping glslang, SPIRV-Cross and SDL_shadercross: the SDL3 GPU shader path, vendor.sh fetches them'
# FreeType rasterises text off Windows (decision 6); Windows draws it with GDI, so it is not fetched here.
Step 'skipping FreeType: text off Windows, vendor.sh fetches it'
# FFmpeg's source is built only off Windows (V1); Windows links the committed dist/ that
# Tools/ffmpeg-build.sh made, so the tarball is not fetched here.
Step 'skipping the FFmpeg source: the POSIX movie decoder, vendor.sh fetches it'
Install-Art
Step 'everything the build needs is in place'
