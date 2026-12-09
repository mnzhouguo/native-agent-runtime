# Usage: . .\scripts\load-env.ps1
$envFile = Join-Path (git rev-parse --show-toplevel) ".env"
if (-not (Test-Path $envFile)) {
    Write-Error ".env not found. Copy .env.example to .env and fill NAR_API_KEY."
    return
}

Get-Content $envFile | ForEach-Object {
    $line = $_.Trim()
    if ($line -eq "" -or $line.StartsWith("#")) {
        return
    }
    $parts = $line.Split("=", 2)
    if ($parts.Count -ne 2) {
        return
    }
    Set-Item -Path "Env:$($parts[0].Trim())" -Value $parts[1].Trim()
}

Write-Output "Loaded environment from .env (NAR_MODEL=$env:NAR_MODEL)"
