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
# The launcher goes with it, to replace the one that is installed (tools/common/Release.h). Its
# libraries that are those of the application are not there twice
$launcher = (Resolve-Path "$Build/launcher/$Config").Path
New-Item -ItemType Directory -Force "$Out/app/launcher" | Out-Null
$files = Get-ChildItem $launcher -Recurse -File | Where-Object Extension -ne ".pdb" | ForEach-Object {
    $name = $_.FullName.Substring($launcher.Length + 1).Replace("\", "/")
    $same = "$Out/app/$name"
    if ((Test-Path $same) -and (Get-FileHash $same).Hash -eq (Get-FileHash $_.FullName).Hash) { "$name`t$name" }
    else {
        New-Item -ItemType Directory -Force (Split-Path "$Out/app/launcher/$name") | Out-Null
        Copy-Item $_.FullName "$Out/app/launcher/$name"
        "$name`tlauncher/$name"
    }
}
if (-not ($files -match "^Halfstar Studio.exe`tlauncher/")) { throw "the launcher is not in the archive" }
$files | Set-Content -Encoding utf8NoBOM "$Out/app/launcher/files.txt"
Write-Host "Launcher in the archive (file, where it is):"
$files | Write-Host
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
