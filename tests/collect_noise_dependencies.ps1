# Collect only public pinned dependencies for offline native qualification.
# Run from the qualification directory; no project config/secrets are copied.
param([string]$Python = '.\.venv\Scripts\python.exe',
      [string]$Out = 'lap-noise-dependencies.zip',
      [string]$Cache = '.lap-noise-downloads')
$ErrorActionPreference = 'Stop'
$pythonExe = (Resolve-Path -LiteralPath $Python).Path
$outPath = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Out)
if (Test-Path -LiteralPath $outPath) { throw "Output already exists: $outPath" }
$cachePath = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Cache)
New-Item -ItemType Directory -Force -Path $cachePath | Out-Null
$work = Join-Path ([IO.Path]::GetTempPath()) ('lap-noise-deps-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $work | Out-Null
try {
    $sources = [ordered]@{
        'noise-c-0.1.31.archive' = 'https://components.espressif.com/api/downloads/?object_id=8d6d44ec-126b-4b22-a9b4-1da0ef59836f&object_type=component'
        'libsodium-1.10021.12.archive' = 'https://components.espressif.com/api/downloads/?object_id=72f907d4-9374-4214-9f57-893287f6e07f&object_type=component'
    }
    foreach ($entry in $sources.GetEnumerator()) {
        $cached = Join-Path $cachePath $entry.Key
        $valid = $false
        if (Test-Path -LiteralPath $cached -PathType Leaf) {
            & $pythonExe -c "import sys,zipfile,tarfile; p=sys.argv[1]; sys.exit(0 if zipfile.is_zipfile(p) or tarfile.is_tarfile(p) else 1)" $cached
            $valid = ($LASTEXITCODE -eq 0)
        }
        if (-not $valid) {
            $partial = "$cached.part"
            for ($attempt = 1; $attempt -le 4; $attempt++) {
                try {
                    Write-Host "Downloading $($entry.Key) (attempt $attempt/4)"
                    Invoke-WebRequest -Uri $entry.Value -OutFile $partial -TimeoutSec 120 -ErrorAction Stop
                    & $pythonExe -c "import sys,zipfile,tarfile; p=sys.argv[1]; sys.exit(0 if zipfile.is_zipfile(p) or tarfile.is_tarfile(p) else 1)" $partial
                    if ($LASTEXITCODE -ne 0) { throw 'Response is not a valid archive' }
                    Move-Item -LiteralPath $partial -Destination $cached -Force
                    break
                } catch {
                    Remove-Item -LiteralPath $partial -Force -ErrorAction SilentlyContinue
                    if ($attempt -eq 4) { throw }
                    Write-Warning $_.Exception.Message
                    Start-Sleep -Seconds (3 * $attempt)
                }
            }
        } else { Write-Host "Using cached $($entry.Key)" }
        Copy-Item -LiteralPath $cached -Destination (Join-Path $work $entry.Key)
    }
    $cachedWheel = Join-Path $cachePath 'noiseprotocol-0.3.1-py3-none-any.whl'
    $wheelValid = $false
    if (Test-Path -LiteralPath $cachedWheel -PathType Leaf) {
        & $pythonExe -c "import sys,zipfile; sys.exit(0 if zipfile.is_zipfile(sys.argv[1]) else 1)" $cachedWheel
        $wheelValid = ($LASTEXITCODE -eq 0)
    }
    if (-not $wheelValid) {
        & $pythonExe -m pip download --disable-pip-version-check --no-deps --only-binary=:all: --dest $work 'noiseprotocol==0.3.1'
        if ($LASTEXITCODE -ne 0) { throw 'NoiseProtocol download failed' }
        if (-not (Test-Path -LiteralPath (Join-Path $work 'noiseprotocol-0.3.1-py3-none-any.whl') -PathType Leaf)) { throw 'Expected pinned pure Python wheel' }
        Copy-Item -LiteralPath (Join-Path $work 'noiseprotocol-0.3.1-py3-none-any.whl') -Destination $cachedWheel -Force
    } else {
        Copy-Item -LiteralPath $cachedWheel -Destination $work
    }
    $wheel = @(Get-ChildItem -LiteralPath $work -Filter 'noiseprotocol-0.3.1-*.whl')
    if ($wheel.Count -ne 1 -or $wheel[0].Name -notlike '*-none-any.whl') { throw 'Expected one platform-independent NoiseProtocol wheel' }
    # Reject HTML error pages and truncated archives before creating the bundle.
    & $pythonExe -c "import sys,zipfile,tarfile; from pathlib import Path; files=list(Path(sys.argv[1]).glob('*.archive')); assert len(files)==2; assert all(zipfile.is_zipfile(f) or tarfile.is_tarfile(f) for f in files)" $work
    if ($LASTEXITCODE -ne 0) { throw 'Registry response is not a valid archive' }
    $hashes = [ordered]@{}
    Get-ChildItem -LiteralPath $work -File | ForEach-Object { $hashes[$_.Name] = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant() }
    $hashes | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $work 'sha256.json') -Encoding utf8
    Compress-Archive -Path (Join-Path $work '*') -DestinationPath $outPath
    Write-Host "PASS: public dependencies collected: $outPath"
} finally { Remove-Item -LiteralPath $work -Recurse -Force }
