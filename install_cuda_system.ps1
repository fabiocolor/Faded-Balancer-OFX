# Install CUDA plugin to system OFX path
robocopy "c:\Users\fabiocolor\OneDrive\Faded-Balancer-OFX\build\FadedBalancerProCUDA.ofx.bundle" "C:\Program Files\Common Files\OFX\Plugins\FadedBalancerProCUDA.ofx.bundle" /E /NFL /NDL /NJH /NJS

if (Test-Path "C:\Program Files\Common Files\OFX\Plugins\FadedBalancerProCUDA.ofx.bundle\Contents\Win64\Release\FadedBalancerProCUDA.ofx") {
    Write-Host "Installation successful"
    $timestamp = (Get-Item "C:\Program Files\Common Files\OFX\Plugins\FadedBalancerProCUDA.ofx.bundle\Contents\Win64\Release\FadedBalancerProCUDA.ofx").LastWriteTime
    Write-Host "Timestamp: $timestamp"
} else {
    Write-Host "Installation failed"
    exit 1
}

exit 0
