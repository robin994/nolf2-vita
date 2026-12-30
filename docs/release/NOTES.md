**Third open beta of No One Lives Forever 2: A Spy in H.A.R.M.'s Way for PS Vita.** It runs natively at 960 × 544 and targets 60 FPS. The VPK contains no game data: you need your own copy of **No One Lives Forever 2** for PC, English, updated to **1.3**.

This is a public test. An automatic run with test aids played the whole story to the credits in an emulator; on a real Vita the same kind of run went from the first level to chapter 13, over several sessions. This exact package was tested in an emulator only, and nobody has finished the campaign by playing yet. Please report anything that blocks your progress.

This port is not made by or supported by the developers or publishers of the game.

## What's new since beta 2

- The Controller entry in Options > Controls was there, but its line was blank. It now has its name, and so do all the options inside: look speed, invert look, the two dead zones and restore defaults.
- Options > Display had blank lines too: field of view, frame rate limit and 4:3 cinematics now have their names. Two lines that only make sense on a PC are gone.

Beta 2 made the settings of the Controller screen save as soon as you leave it. Before, they were lost unless you left the game with Exit.

To update, install the new VPK over the old one with VitaShell. The game files, saves and settings in `ux0:data/nolf2/` stay as they are.

## What works

- The single player campaign, with saves, story scenes, voices and music.
- Full screen at the native resolution, with all the graphics effects on by default.
- Controls made for the Vita: hold L to aim, R fires, the D-pad changes weapon. The rear touchpad is not used.

## Getting started

1. Read the [setup guide](https://github.com/robin994/PSVita-Releases/blob/main/docs/no-one-lives-forever-2.md) or `SETUP.md` below. The port uses VitaShell, unsafe homebrew and `libshacccg.suprx`. Install CapUnlocker as well for the best speed.
2. Install `@VPK@` with VitaShell.
3. Copy your game files to `ux0:data/nolf2/`. The guide lists them.

The title ID is `NOLF20000`.

## Known issues

- Of the ten levels measured on a real Vita with CapUnlocker, six averaged 58 to 60 FPS and four 53 to 57, with drops to about 42-45 for a couple of seconds.
- The new controls have not been confirmed on a real Vita yet. Please tell us if a button or stick does not respond.
- The death screen asks for F9: any button works. On the load screen, press Down and then Cross.
- Sound plays on a real Vita, but nobody has checked its quality by ear there yet.
- Sleep and resume, antialiasing and PlayStation TV are untested. Multiplayer is not included.

## Licences and relink kit

The source code is at [robin994/nolf2-vita](https://github.com/robin994/nolf2-vita). The port's own code is under GPL-3.0; the game and engine code by Monolith keeps its owners' terms. It contains no game data. This release statically links vitaGL (LGPL-3.0), vitaShaRK (LGPL-3.0), SceShaccCgExt (LGPL-2.1) and pthread-embedded (LGPL-2.1). `@KIT@` lets you relink the program with your own versions; it includes the vitaGL sources and the licence texts, and says where the other sources are. You do not need it to play.

## Credits and checksums

The game is by Monolith Productions and belongs to its owners. The port builds on Monolith's No One Lives Forever 2 source release and on the community reconstruction of the engine by [nolffan](https://github.com/nolffan). Rendering uses [vitaGL](https://github.com/Rinnegatamante/vitaGL) by Rinnegatamante.

```text
@SUMS@
```
