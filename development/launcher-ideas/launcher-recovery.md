# Launcher recovery

Proposal for the IZ2S launcher, branch `0.7.0-7`. This is a design brief for review.

Make the launcher usable after an interrupted startup or a broken custom cover.

- Offer a one-time lightweight library view after repeated incomplete launcher starts. Provide a manual way to enter it as well.
- Track startup only until the menu can handle input. Missing completion may indicate an ordinary power interruption. Do not blame an application for a crash or hide it automatically.
- Use the built-in theme and text labels. Skip custom artwork and animations, then allow rebuilding the disposable catalog or re-enabling features one at a time.
- Keep favorites, preferences, apps and their data untouched. Mark a successful startup and make returning to the normal view explicit.

## Acceptance examples

Test invalid artwork, a truncated cache, a read-only card, manual exit, a single interrupted start and repeated interruption. Starting a game and ending that session must not count as an unfinished launcher startup. Never trigger repeated restarts automatically.
