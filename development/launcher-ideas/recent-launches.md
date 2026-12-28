# Recent launches

Proposal for the IZ2S launcher, branch `0.7.0-1`. This is a design brief for review.

Return to one of the five most recently opened items without paging through the library.

- In the library, ZL opens a temporary row of recent launches. The clock icon offers the same action by touch. Keep the current tab, view, selection and scroll position for Back.
- Left and Right move the focus. A starts the highlighted item again. B or ZL returns to the exact previous position. This does not resume game state.
- Reuse the current catalog and existing launch history where an item can be identified. Resolve entries by stable ID, keep the newest occurrence, skip unavailable entries and never match by display name alone.
- Show this row only when requested. Do not read artwork or scan the card during the first frame. Keep the original library accessible when history is empty.

## Acceptance examples

- Open A, then B, then A. The row starts with A and B, each shown once. Two different items with the same title remain distinct.
- Remove the last app, change the sort order and reopen the row. Only available items can launch. Back returns to the previously selected item if still present.
- In Ribbon, Grid and List, verify that opening and dismissing the row preserves the view and does not interrupt navigation or a search.
