# Personal collections

Proposal for the IZ2S launcher, branch `0.7.0-2`. This is a design brief for review.

Group games and apps by intent, for example Weekend, Local multiplayer or Travel.

- Y opens card settings. Choose Collections and mark any number of groups. Confirm to apply all changes together or cancel with B. Include a way to name a new group.
- Use a compact selector inside Favorites to browse collections. Keep the four existing top-level tabs. The normal pinned list stays independently available.
- Save ordered stable IDs in the local launcher profile. A collection can contain both games and apps. Support renaming and reordering without moving files.
- Removing a collection removes only its membership list. An unavailable item can be restored when it returns to the library.

## Acceptance examples

- Assign the same game to two collections. Remove it from one and verify it remains visible in the other, with its pin unchanged.
- Create an empty collection, add the first item and remove the last item. Each state has a valid focus target and an exit action.
- With a failed settings write, preserve the previous list and explain that the change was not saved.
