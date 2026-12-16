# If your computer blocks the download or plugin

The plugin files are safe. Some systems may still ask for confirmation.

---

## Mac: "Cannot be opened because the developer cannot be verified"

1. **Right-click** the extracted installer `.pkg` (or ZIP if needed).
2. Click **Open**.
3. In the dialog, click **Open** again.
4. Continue the install steps from [Install on macOS](INSTALL_MACOS.md).

If you do not see **Open** when you right-click: open **System Settings** -> **Privacy & Security**. At the bottom you should see a message; click **Open Anyway**.

---

## Windows: Download or installer blocked by browser/Defender

1. In your browser download list, open options for the blocked file.
2. Choose **Keep** (or **Keep anyway**) if shown.
3. Extract the ZIP and run the installer `.exe`.
4. Continue with [Install on Windows](INSTALL_WINDOWS.md).

If your antivirus keeps blocking the installer, download
`FadedBalancerPro-ofx-bundle-win64.zip` instead and copy the plugin folder in
by hand. See [Antivirus warnings](INSTALL_WINDOWS.md#antivirus-warnings).

---

After that, restart DaVinci Resolve (or your video app). The plugin will appear in your effects list.

---

## Uninstalling

Delete the plugin folder:
- **Mac:** `/Library/OFX/Plugins/FadedBalancerPro.ofx.bundle`
- **Windows:** `C:\Program Files\Common Files\OFX\Plugins\FadedBalancerPro.ofx.bundle`

[Back to README](../README.md)
