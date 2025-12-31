# Install CUDA plugin to system path
Write-Host "Installing CUDA plugin to system OFX path..." -ForegroundColor Yellow

# Copy entire bundle
robocopy "c:\Users\fabiocolor\OneDrive\Faded-Balancer-OFX\build\FadedBalancerProCUDA.ofx.bundle" "C:\Program Files\Common Files\OFX\Plugins\FadedBalancerProCUDA.ofx.bundle" /E /NFL /NDL /NJH /NJS

# Copy to Win64 folder (where OFX hosts look)
Copy-Item -Path "C:\Program Files\Common Files\OFX\Plugins\FadedBalancerProCUDA.ofx.bundle\Contents\Win64\Release\FadedBalancerProCUDA.ofx" -Destination "C:\Program Files\Common Files\OFX\Plugins\FadedBalancerProCUDA.ofx.bundle\Contents\Win64\FadedBalancerProCUDA.ofx" -Force

Write-Host "System installation complete!" -ForegroundColor Green

# Verify
$file = Get-Item "C:\Program Files\Common Files\OFX\Plugins\FadedBalancerProCUDA.ofx.bundle\Contents\Win64\FadedBalancerProCUDA.ofx"
Write-Host "Installed file:"
Write-Host "  Path: $($file.FullName)"
Write-Host "  Size: $($file.Length) bytes"
Write-Host "  Modified: $($file.LastWriteTime)"

exit 0
