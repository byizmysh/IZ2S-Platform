# Compatibility — IZ2S 0.5.0

## Requirements

| Component | Required version |
| --- | --- |
| Console | Nintendo Switch 2 |
| System firmware | 23.0.1 |
| Installation entry point | Nintendo Switch 1 cartridge of Civilization VII 1.0.0 |
| Console interface / USB keyboard | English / English (US) |
| PC | Native Linux x64 / ARM64 |
| PC panel / console menu | 0.5.0 |
| Shared console environment | HEN protocol 14 |
| Verified DualBoot frontend | KaiHEN 20261201.1, downloaded separately |
| Panel port | 39540 |

The first installation requires a compatible Wi-Fi radio, NetworkManager and your own Switch 1 keys. Ethernet alone cannot perform the initial wireless-lobby connection. Windows, WSL and macOS are not supported installation targets.

PC Link and FTP require the PC and console to be reachable on the same local network. Use one active PC Link instance per PC. BlitBun requires its Linux PC media service.

## Applications and mods

NRO applications run full screen. Split is available for compatible IZA applications. Keep each application's companion files and licenses with its launcher.

LayeredFS uses mods for the game being launched. A mod must match the game's edition and version. Launch the game without R or L for mods. In IZ2S-only and DualBoot, hold R while opening a compatible Switch 1 or Switch 2 title on Nintendo Switch 2 to open IZ2S. In DualBoot, hold L instead for KaiHEN. In KaiHEN-only, R opens KaiHEN and R + L opens recovery IZ2S. Close the game before changing its mod files.

## Updating

When migrating from IZ2S without LayeredFS, use the complete SD package and install its launch save through the panel. Compatible application and menu updates only require their SD files. When replacing the system environment, use the matching launch save from the same installer.

Merge the package folders with the SD contents and replace matching files. Preserve existing applications, game data and settings. Use the supplied file set; do not mix system files from different releases. Keep the console's graphics cache. A shader or driver update can require compilation on the next launch.

See the [installation guide](docs/INSTALLATION.md) and [FAQ](FAQ.md).
