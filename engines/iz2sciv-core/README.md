# IZ2SCiv — native Civilization VII installer for stock KaiHEN

This is the native installer from IZ2S Panel, adapted to start unchanged official KaiHEN files. LDN delivery, Wi-Fi recovery, filesystem acquisition, loader discovery, save staging and readback use the existing IZ2SCiv code.

## Runtime and SD layout

| Path | Purpose |
| --- | --- |
| `SD:/kaihen/bin/bootstrap.bin` | Official native bootstrap (legacy `/kaihen/bootstrap.bin` accepted) |
| `SD:/kaihen/bin/ro/main` | Official RO component |
| `SD:/kaihen/bin/hen/main` | Official HEN component |
| `SD:/kaihen/bin/game/main` | Official game/homebrew loader |
| `SD:/kaihen/lib/` | Official shared libraries |
| `SD:/hbmenu.nro` | Selected ordinary homebrew menu entry |
| `SD:/iz2s/iz2s.nro` | Native IZ2S menu |
| `SD:/switch/kaihen-menu/hbmenu.nro` | Open KaiHEN Menu shortcut |
| `SD:/iz2s/backup/hbmenu.nro` | Preserved original menu in IZ2S/DualBoot |
| `SD:/switch/` | Homebrew apps shared by both menus |
| `SD:/iz2s/` | IZ2S settings and installed app packages |
| `SD:/iz2s/config/menu-mode.txt` | IZ2S or DualBoot menu selection |
| `SD:/iz2s-setup-manifest.json` | Complete prepared SD inventory |

`load-game-runtime/package-manifest.json` records the four official activation inputs and their upstream paths. The current reference is KaiHEN 20261219.1. The native bootstrap contract is 432 bytes and HEN protocol 14. Generated ExeFS packages are not prerequisites in the downloaded SD ZIP.

The `iz2s.stock-kaihen.v1` save validates the bootstrap structurally instead of by fixed size or hash: any kaiHEN bootstrap that fits the NRO segment and targets `/kaihen` is accepted. `ro/main` and `core/main` (hen) are also validated as NSO images with bounded segment checks instead of fixed sizes and SHA-256, so compatible upstream rebuilds, including KaiHEN 1.0.0, do not require a new save. `game/main` uses its NSO header check; all distributed files are fully hashed on the PC. There is no bypass of the activation checks. Launcher menu updates do not inherently require a new save, but boot-system or ABI changes require a matching handoff and save.

## Installation and verification

LDN first sends the original userland loader. PC Wi-Fi is restored, the console is rediscovered and verified on TCP 9026, and the original persist installer transfers the save. FTP is not used. Only the canonical `IZ2SCIV.Civ7Save` is replaced automatically; the original temporary-write, readback and commit sequence is retained. The user performs any full profile cleanup explicitly on the console using the repeat-installation instructions.

The panel rejects a stale SD confirmation when the selected menu changes. Before any LDN delivery it verifies the generated save, its embedded stage and the stock component identities. Save preparation does not require the official ZIP to be downloaded again. Preview cannot install a save or change installation settings.

After installing a new save, restart the console once, open Load Game and wait for `KAIHEN IS RUNNING`. Close Civ7 through HOME → X and hold R while opening a supported game. DualBoot selects a menu inside the console entry; the old L-button system interception is not used.

`node tools/persist-build.mjs --chain` rebuilds the native save image. `node tools/check.mjs` checks source and payload limits. Panel tests in `tests/stock-setup.test.cjs` exercise consistency gates, the original save-codec/installer with a simulated filesystem, readback failure and commit failure. They do not execute the hardware-specific activation chain.

## License

CivSwitchFS is MIT. Code ported from ns2jb and kaiHEN retains GPL v2.0 terms.
See [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Acknowledgments

Thanks to Nerisma (CivSwitchFS), ave (the kaiHEN port), Gezine (CivSwitch), Slapah/Hokage (the CivSwitch filesystem port), pepsipu (ns2jb), Kurumuz (kaiHEN and the ns2jb fork), Alula (stability improvements), the civswitch-kit and civ7-fs contributors, epiccsolar (independent kaiHEN work), and IZMYSH (RUN25 integration). [CivSwitchFS](https://github.com/ItsNerisma/CivSwitchFS), [CivSwitch](https://github.com/Gezine/CivSwitch), [Slapah/Hokage attribution](https://github.com/byizmysh/IZCIVSwitch/blob/main/NOTICE.md#upstream), [ns2jb](https://gitlab.com/pepsipu/ns2jb), [Kurumuz’s ns2jb fork](https://gitlab.com/kurumuz/ns2jb), [civswitch-kit](https://gitee.com/mza1010/civswitch-kit), [civ7-fs](https://github.com/HerXayah/civ7-fs).

LLMs were involved in the development of this. Please don't use it if you don't trust it.
