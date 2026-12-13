# Run from the repository root after building windows-release.
param([switch]$Capture, [string]$Build = 'build/windows-release')
$ErrorActionPreference = 'Stop'
$exe = (Resolve-Path "$Build/app/skoki_app.exe").Path
$implicitLayers = (Resolve-Path "$Build/shaders").Path
$cases = @(
    @{ Name='normal'; Path='tests/fixtures/normal.json'; Duration=14; Contact=8.744 },
    @{ Name='large'; Path='data/hills/zakopane.json'; Duration=17; Contact=8.864 },
    @{ Name='flying'; Path='tests/fixtures/flying.json'; Duration=20; Contact=13.182 }
)
$keys = 'SKI_VK03_FRAMES','SKI_ANIM08_FPS','VK_SCREENSHOT_DIR','VK_SCREENSHOT_FRAMES','VK_INSTANCE_LAYERS','VK_IMPLICIT_LAYER_PATH'
$previous = @{}
foreach ($key in $keys) { $previous[$key] = [Environment]::GetEnvironmentVariable($key) }
try {
    $env:VK_IMPLICIT_LAYER_PATH = $implicitLayers
    foreach ($case in $cases) {
        $baseline = $null
        foreach ($fps in 30,60,144,240) {
            $name = "$($case.Name)-$fps"
            $folder = New-Item -ItemType Directory -Force -Path "$Build/anim08/$name"
            $stdout = Join-Path $folder.FullName 'render.log'
            $stderr = Join-Path $folder.FullName 'errors.log'
            $replay = Join-Path $folder.FullName 'jump.cbor'
            $env:SKI_VK03_FRAMES = [string]($fps * $case.Duration)
            $env:SKI_ANIM08_FPS = [string]$fps
            if ($Capture) {
                $env:VK_INSTANCE_LAYERS = 'VK_LAYER_LUNARG_screenshot'
                $env:VK_SCREENSHOT_DIR = $folder.FullName
                $frames = @(($case.Contact - 1.0), ($case.Contact - .14), ($case.Contact + .11)) |
                    ForEach-Object { [int][Math]::Floor($_ * $fps) }
                $env:VK_SCREENSHOT_FRAMES = $frames -join ','
            }
            $arguments = @($case.Path,'--mode','simulation','--ai','--seed','42','--gust','1.5',
                '--turbulence','0.4','--debug-graphs','--physics','data/physics/standard.json',
                '--record',('"' + $replay + '"'))
            $process = Start-Process -FilePath $exe -ArgumentList $arguments -WindowStyle Hidden -Wait -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
            $log = Get-Content -LiteralPath $stdout -Raw
            $errors = Get-Content -LiteralPath $stderr -Raw
            if ($process.ExitCode -ne 0 -or $log -notmatch 'validation_errors=0\b' -or
                $log -notmatch 'live allocations at shutdown=0\b' -or $log -notmatch 'state=Finished' -or
                $errors -match 'Validation layer requested but not available|VK ERROR|Validation Error|FATAL') {
                throw "Failed $name. Check $stdout and $stderr"
            }
            if ($Capture) {
                foreach ($frame in $frames) {
                    $image = Get-Item -LiteralPath (Join-Path $folder.FullName "$frame.ppm")
                    if ($image.Length -lt 1000 -or $image.LastWriteTime -lt $process.StartTime) {
                        throw "Missing or stale screenshot in $name"
                    }
                }
            }
            $hash = (Get-FileHash -LiteralPath $replay -Algorithm SHA256).Hash
            if ($baseline -and $hash -ne $baseline) { throw "Replay diverged for $name" }
            $baseline = $hash
            Write-Output "$name OK  frames=$env:SKI_VK03_FRAMES  SHA256=$hash"
        }
    }
} finally {
    foreach ($key in $keys) { [Environment]::SetEnvironmentVariable($key,$previous[$key]) }
}
