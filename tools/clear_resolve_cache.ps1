# Clear DaVinci Resolve OFX Plugin Cache

Write-Host "Clearing DaVinci Resolve OFX cache..." -ForegroundColor Yellow
Write-Host ""

$cacheLocations = @(
    "$env:LOCALAPPDATA\Blackmagic Design\DaVinci Resolve\Support\OFX Cache",
    "$env:ProgramData\Blackmagic Design\DaVinci Resolve\Support\OFX Cache"
)

foreach ($cache in $cacheLocations) {
    if (Test-Path $cache) {
        Write-Host "Removing: $cache" -ForegroundColor Cyan
        Remove-Item -Path $cache -Recurse -Force -ErrorAction SilentlyContinue
        Write-Host "  Cleared!" -ForegroundColor Green
    } else {
        Write-Host "Not found: $cache" -ForegroundColor Gray
    }
    Write-Host ""
}

Write-Host "Cache cleared! Now restart DaVinci Resolve." -ForegroundColor Green
