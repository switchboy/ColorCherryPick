# Report to cherryrgb-rs: MX BOARD 2.0S FL RGB (046a:00c4) works

STATUS: ON HOLD by the owner. File this when the project is finished, after updating it.

Upstream: https://github.com/skraus-dev/cherryrgb-rs. Their contributing notes ask for compatibility reports as a
pull request that edits `docs/COMPATIBILITY.md`, using their PR template (the body here follows it), with a
conventional-commit message, e.g. `docs: mark MX BOARD 2.0S FL RGB (0x00C4) as tested`.

Files:
- `compat-0x00c4.patch`: the one-line table change, made against upstream commit `495a52c` (check it still applies).
- `pr-body.md`: the PR description.

Before filing, update:
- [ ] Custom per-key colours: replace "Not tested" with the spike S2 / E2b result (and flip the table column if it works).
- [ ] Re-check the other claims (modes, brightness, no kernel driver detach, no preamble needed) against the final code.
- [ ] Owner to approve the wording, which is in the owner's voice and mentions the OS and kernel.
- [ ] Decide who files it (the `gh` login on this machine is the `switchboy` account) and which name/email goes on the commit.
- [ ] Do not link this repository unless it is public by then.
