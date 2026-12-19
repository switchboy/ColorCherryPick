# Ideas

Not promises, just things that came up and are worth doing if someone wants them. Open an issue to claim one.

- **A command line mode.** Apply a saved effect or picture without opening the window (`colorcherrypick --apply effect.json`),
  for scripts and login hooks. The core and backend already have no GUI dependency; it needs a small front end and a file format.
- **Keyboard access for painting keys and moving gradient markers** (today they need a mouse): focusable keys, arrow keys to
  move a marker, a numeric position field.
- **A read-only probe tool** that prints what the app learns from a keyboard (model, key table) so other models can be reported
  without the GUI.
- **AppStream metadata** for software centres.
- **The legacy MX BOARD 6.0 RGB**, which streams its lighting (see docs/ADDING-A-MODEL.md, section 2).
- **Per-model effect lists**, for boards that offer other effects than the ten verified on the 00c4.
- **Assert the read command bytes.** `readKeyTable` is read-only because its 11 queries are a constant list. The backend could
  also refuse to send any query whose command byte is not 0x03, 0x07 or 0x1B, as belt and braces.
