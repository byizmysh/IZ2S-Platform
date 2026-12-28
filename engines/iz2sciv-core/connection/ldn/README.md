# LDN client

The LDN client provides the local wireless connection for CivSwitch. The Linux panel manages the selected Wi-Fi radio and restores its connection afterward.

This client is part of CivSwitchLDN and is licensed under
[GNU GPL version 3 only](../LICENSE). It imports Kinnay's GPLv3
[`ldn==0.0.21`](https://github.com/kinnay/LDN) package, installed separately
through `requirements.txt`. The missing-host-announcement fallback in
`connection.py` is application-side behavior. See
[THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md) for attribution and
redistribution details.
