Free, open-source OFX plugin and command line for restoring faded colour film
scans on macOS, Windows and Linux.

### New in 1.11.0

- **Command line (`faded-balancer`): every plug-in stage.** Dye / Colour
  Recovery, a second neutral pick, measured black and white, the five-tone
  balance trims, the legacy density curve, two-point recovery, global and
  per-channel controls, fade correction, the channel mixer, darken / lighten,
  replace and remove channel, the ten built-in presets, Match One Colour and
  Protect Colour, and the diagnostic views. Same units, ranges and stage order
  as the plug-in.
- **Automatic first, then correct.** Tone trims are added to the solved
  balance. `--save-balance` and `--load-balance` reuse one balance across the
  shots of a reel, in the same text as the plug-in's Copy Shot Balance.
- **Made for agents.** `faded-balancer guide` says how to work with it.
  `faded-balancer controls` lists every control with its range, default,
  plug-in parameter and stage. Values outside a range are refused. The summary
  reports the solved values, every setting used and the stages that acted.
- **Plugin:** no change in processing. Version number only.

Renders with 1.10.0 options give the same pixels as 1.10.0.

See the [command line guide](https://github.com/fabiocolor/Faded-Balancer-OFX/blob/v1.11.0/docs/CLI.md).
