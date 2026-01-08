# FadedBalancer Pro - Test Logging Setup
# Sets up logging to a known location and provides instructions

Write-Host "=======================================" -ForegroundColor Cyan
Write-Host "  FadedBalancer Pro - Logging Setup   " -ForegroundColor Cyan
Write-Host "=======================================" -ForegroundColor Cyan
Write-Host ""

$logPath = Join-Path $env:USERPROFILE "FadedBalancerPro_Unified.log"

Write-Host "Setting log file location to:" -ForegroundColor Yellow
Write-Host "  $logPath" -ForegroundColor White
Write-Host ""

# Set environment variable for current session
$env:OFX_PLUGIN_LOGFILE = $logPath

Write-Host "Environment variable set for current PowerShell session." -ForegroundColor Green
Write-Host ""
Write-Host "To make this permanent, add this to your PowerShell profile:" -ForegroundColor Yellow
Write-Host '  $env:OFX_PLUGIN_LOGFILE = "' + $logPath + '"' -ForegroundColor Cyan
Write-Host ""
Write-Host "Or set it system-wide:" -ForegroundColor Yellow
Write-Host '  [System.Environment]::SetEnvironmentVariable("OFX_PLUGIN_LOGFILE", "' + $logPath + '", "User")' -ForegroundColor Cyan
Write-Host ""
Write-Host "Next steps:" -ForegroundColor Yellow
Write-Host "1. Make sure you've rebuilt the plugin with the latest code" -ForegroundColor White
Write-Host "2. Restart DaVinci Resolve (to pick up the environment variable)" -ForegroundColor White
Write-Host "3. Load the plugin in Resolve" -ForegroundColor White
Write-Host "4. Check the log file at: $logPath" -ForegroundColor White
Write-Host ""

if (Test-Path $logPath) {
    Write-Host "Log file already exists! Showing last 30 lines:" -ForegroundColor Green
    Write-Host ""
    Get-Content $logPath -Tail 30
} else {
    Write-Host "Log file will be created when you load the plugin in Resolve." -ForegroundColor Yellow
}
