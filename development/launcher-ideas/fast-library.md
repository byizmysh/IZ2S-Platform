# Fast library startup

Proposal for the IZ2S launcher, branch `0.7.0-4`. This is a design brief for review.

Make the first row navigable while the rest of the catalog is still loading.

- Keep a bounded local index of card IDs, display metadata and thumbnails for the last visible page. Draw the menu shell before catalog work. With no saved index, show entries as the first page becomes available.
- Reconcile changed files incrementally. Update titles and images in place and keep the focused ID stable. Defer resorting until the user stops navigating.
- Revalidate the selected file before opening. If the user changed the SD contents, never launch a different item that happened to move into the same position.
- Treat missing, stale or corrupt indexes as rebuildable. Write a complete replacement separately before retiring the last usable copy.

## What to measure

Record first visible frame, first successful focus movement, first launchable item, first page with covers, full catalog, peak memory and SD reads. Compare cold and warm starts separately on the same card. Test empty, small and large libraries, a removed app and malformed artwork. Accept a speed claim only with a device measurement.
