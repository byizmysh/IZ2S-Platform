# App update rollback

Proposal for the IZ2S launcher, branch `0.7.0-5`. This is a design brief for review.

Let the user restore a previous version of a managed app from its card.

- Start with single-file NRO apps updated through the launcher. Display installed and previous versions under Y. Offer restore only for a verified matching backup.
- Before replacing an app, check free space, stage the replacement, validate it and retain the previous executable with its identity. Never replace an entire user folder.
- Keep one previous version per app. Confirm the version change explicitly. Reopen and verify the replacement before recording completion. If interrupted, offer recovery using the last known complete copy.
- This feature covers app binaries only. Avoid promising that an older version can read data migrated by a newer version. Exclude multi-file packages unless their entire managed file set can be restored.

## Acceptance examples

- Simulate a full card, interruption at every write boundary, invalid files, a missing backup and an app replaced outside the launcher. Never overwrite an unrelated file.
- Roll a test app back and verify the display version, favorites, user files and configuration. An app with no backup must not show a working restore button.
