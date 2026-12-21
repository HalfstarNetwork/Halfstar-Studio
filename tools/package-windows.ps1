# Builds the release files from a finished Windows build:
#   dist/HalfstarStudio-windows-x64.zip   the application (downloaded by the launcher)
#   dist/HalfstarStudioSetup.exe          single-file installer (setup + launcher)
#   dist/HalfstarStudio-symbols.zip       PDB files for crash analysis
param(
    [string]$Build = "build/msvc",
    [string]$Config = "Release",
    [string]$Out = "dist",
    [switch]$NoSymbols      # test builds: large, and only useful for released versions
)
$ErrorActionPreference = "Stop"
$pack = "$Build/tools/$Config/halfstar-pack.exe"
Remove-Item -Recurse -Force $Out -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force "$Out/app", "$Out/symbols", "$Out/setup-root/payload" | Out-Null

# Application, without debug symbols
Copy-Item -Recurse "$Build/bin/$Config/*" "$Out/app"
Get-ChildItem "$Out/app" -Recurse -Filter *.pdb | Move-Item -Destination "$Out/symbols" -Force
& $pack zip "$Out/app" "$Out/HalfstarStudio-windows-x64.zip"
if ($LASTEXITCODE) { throw "zip failed" }
if (-not $NoSymbols) { & $pack zip "$Out/symbols" "$Out/HalfstarStudio-symbols.zip" }

# Installer: the setup UI at the root, the launcher in payload/
Copy-Item -Recurse "$Build/setup/$Config/*" "$Out/setup-root"
Copy-Item -Recurse "$Build/launcher/$Config/*" "$Out/setup-root/payload"
Get-ChildItem "$Out/setup-root" -Recurse -Filter *.pdb | Remove-Item -Force
& $pack setup "$Build/tools/$Config/HalfstarSetupStub.exe" "$Out/setup-root" "$Out/HalfstarStudioSetup.exe"
if ($LASTEXITCODE) { throw "setup packing failed" }

Remove-Item -Recurse -Force "$Out/app", "$Out/symbols", "$Out/setup-root"
Get-ChildItem $Out | Format-Table Name, Length
