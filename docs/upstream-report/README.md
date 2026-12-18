# Report to cherryrgb-rs: MX BOARD 2.0S FL RGB (046a:00c4) works

STATUS: **POSTED** on 2026-12-18 as https://github.com/skraus-dev/cherryrgb-rs/pull/74 (from the owner's GitHub account, as a
fork branch; the commit author is the account's `noreply` address, not a personal email).

- `compat-0x00c4.patch`: the commit as pushed (one table row: Tested ✅, Animation ✅, Custom Colors ✅, Key Remap ❌).
- `pr-body.md`: the description as posted (what was verified and how, the 21 x 6 index map, two protocol observations).

If upstream asks for changes, edit the branch `docs/compat-mx-board-2-0s-00c4` of the fork and answer in the PR.
Verified with the real tools before posting: `cherryrgb_cli custom-colors ff0000 00ff00 0000ff` lit Esc red, backtick green, Tab blue
and nothing else.
