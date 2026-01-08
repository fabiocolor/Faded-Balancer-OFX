# FadedBalancer Pro - Find Log File Script
# Searches for the plugin log file in common locations

Write-Host "=======================================" -ForegroundColor Cyan
Write-Host "  Finding FadedBalancer Pro Log File  " -ForegroundColor Cyan
Write-Host "=======================================" -ForegroundColor Cyan
Write-Host ""

$logFileName = "FadedBalancerPro_Unified.log"
$found = $false

# Common locations to search
$searchPaths = @(
    $PWD.Path,
    $env:USERPROFILE,
    "$env:USERPROFILE\Desktop",
    "$env:USERPROFILE\Documents",
    "$env:USERPROFILE\Downloads",
    "C:\Program Files\Blackmagic Design\DaVinci Resolve",
    "C:\Program Files (x86)\Blackmagic Design\DaVinci Resolve"
)

Write-Host "Searching for log file: $logFileName" -ForegroundColor Yellow
Write-Host ""

foreach ($path in $searchPaths) {
    if (Test-Path $path) {
        $logFile = Join-Path $path $logFileName
        if (Test-Path $logFile) {
            $file = Get-Item $logFile
            Write-Host "Found log file!" -ForegroundColor Green
            Write-Host "  Location: $logFile" -ForegroundColor White
            Write-Host "  Size: $([math]::Round($file.Length/1KB, 2)) KB" -ForegroundColor White
            Write-Host "  Last Modified: $($file.LastWriteTime)" -ForegroundColor White
            Write-Host ""
            Write-Host "Last 20 lines of log:" -ForegroundColor Cyan
            Get-Content $logFile -Tail 20
            $found = $true
            break
        }
    }
}

if (-not $found) {
    Write-Host "Log file not found in common locations." -ForegroundColor Red
    Write-Host ""
    Write-Host "The log file is created in the directory where Resolve was launched." -ForegroundColor Yellow
    Write-Host "To set a specific location, set the environment variable:" -ForegroundColor Yellow
    Write-Host '  $env:OFX_PLUGIN_LOGFILE = "C:\Path\To\FadedBalancerPro_Unified.log"' -ForegroundColor Green
    Write-Host ""
    Write-Host "Then restart Resolve and the log will be created at that location." -ForegroundColor Yellow
}
