# Card editor

Proposal for the IZ2S launcher, branch `0.7.0-3`. This is a design brief for review.

Give a long title a short display name and choose artwork with a live preview.

- Open Y, then Edit card. Preview changes with the same title size and aspect ratio used by the library. Provide Save, Cancel and Restore original actions.
- Support a short title and built-in artwork choices first. Keep the original title searchable and visible in details. A game launch always uses the original ID.
- Save overrides per stable ID in the local launcher profile. App metadata, files and provider-managed artwork stay intact. Preview covers on demand and fall back to the original whenever a custom image is missing.
- Apply the same display name in Ribbon, Grid and List. Keep title overflow behavior consistent across views.

## Acceptance examples

- Change the displayed name and cover, switch views and search by either name. Each search should yield the same card exactly once.
- Cancel an edit and verify the last saved appearance. Restore the original and verify the provider’s most recent title and cover.
- Verify that changing a card does not remove its pin or create an additional entry.
