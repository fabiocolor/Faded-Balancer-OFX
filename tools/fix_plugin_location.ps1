# Fix CUDA plugin location - copy from Release subfolder to Win64 folder

Write-Host "Fixing CUDA plugin locations..." -ForegroundColor Yellow
Write-Host ""

$locations = @(
    "C:\Users\fabiocolor\AppData\Roaming\OFX\Plugins\FadedBalancerProCUDA.ofx.bundle",
    "C:\Program Files\Common Files\OFX\Plugins\FadedBalancerProCUDA.ofx.bundle"
)

foreach ($bundle in $locations) {
    $source = Join-Path $bundle "Contents\Win64\Release\FadedBalancerProCUDA.ofx"
    $dest = Join-Path $bundle "Contents\Win64\FadedBalancerProCUDA.ofx"

    if (Test-Path $source) {
        Write-Host "Copying: $source"
        Write-Host "To: $dest"
        Copy-Item -Path $source -Destination $dest -Force

        $file = Get-Item $dest
        Write-Host "  Size: $($file.Length) bytes"
        Write-Host "  Modified: $($file.LastWriteTime)"
        Write-Host "  SUCCESS!" -ForegroundColor Green
    } else {
        Write-Host "Source not found: $source" -ForegroundColor Red
    }
    Write-Host ""
}

Write-Host "Done! Now restart DaVinci Resolve." -ForegroundColor Green
