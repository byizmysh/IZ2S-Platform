# Open with and file shortcuts

Proposal for the IZ2S launcher, branch `0.7.0-6`. This is a design brief for review.

Give a document or media file its own launcher card.

- Pick a file on the SD card and choose a compatible installed application. For example, select a local video and open it in a player that accepts a file argument.
- Offer only known file types and explicitly supported apps. Keep the user’s preferred handler per file type optional. Do not assume every NRO accepts file arguments.
- A pinned file stores a reference to the original and the selected app. Recheck both on use. If the file moved, offer to locate it again. If the handler disappeared, offer to choose another.
- Removing a shortcut must leave the original file and app intact. Do not scan the entire SD card at startup.

## Acceptance examples

Open a file containing spaces and Unicode characters, then move it and repair its shortcut. Remove the associated app, choose a different one, and verify that a document is never mistaken for a program. Unsupported apps must still open normally from their own cards.
