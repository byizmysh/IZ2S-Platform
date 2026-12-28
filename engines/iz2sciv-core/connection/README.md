# IZ2S 0.5.0 fast: unified Linux WIRELESS installer

This directory is the connection part of the single [IZ2SCiv loader](../README.md).

The installer uses CivSwitch over the local wireless connection and writes a persistent save to the console.

Only the selected radio is released from NetworkManager; Ethernet and other
radios remain managed. A recovery record is kept until its original connection
has been restored. If cleanup fails after save verification, the panel preserves
that successful save result and separately asks you to restore PC Wi-Fi.

Once the save write begins, the installer waits for completion. If the final reply is lost, the write result is unknown. The installer does not repeat the write automatically.

## Licenses

CivSwitchLDN as a combined application, and the original code contributed by ItsNerisma, are licensed under the **GNU GPL version 3 only (`GPL-3.0-only`)**. See [LICENSE](LICENSE). Copyright (c) 2026 ItsNerisma.

The reused CivSwitch files retain **Gezine's MIT license and copyright**; they remain available separately under MIT. The **LDN library by Kinnay (Yannik Marchand)** is a GPLv3 dependency. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for file origins, adaptations and the preserved upstream notices.

When redistributing the application, include its license and third-party notices. Binary or bundled releases must also provide access to the complete corresponding source under the GPLv3 terms, including any included GPL dependencies and the scripts needed to build and install them. The software is provided without warranty; see the license texts for the full terms.

## Credits

- **[Gezine](https://github.com/Gezine)** for [CivSwitch](https://github.com/Gezine/CivSwitch), Remote JS Loader and persistent installer. Reused files link to [their source version](https://github.com/Gezine/CivSwitch/tree/3238a3e3340fd19a9dbd5cde56f3b50f9bc5d97f).
- **[Kinnay](https://github.com/kinnay)** for the [LDN library](https://github.com/kinnay/LDN), used as a Python dependency under GPL-3.0.
