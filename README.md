# Brute Force on Xbox One (beta)

Tools and code that turn **your own copy** of the original Xbox game **Brute Force** (Digital Anvil, 2003) into a native 64-bit app for an **Xbox One in Dev Mode**. It isn't an emulator: the game's program is converted to C and compiled again.

![Tex](screenshots/tex.jpg)

| | |
|---|---|
| ![Landing](screenshots/landing.jpg) | ![First mission](screenshots/mission.jpg) |

*Taken from the Windows build of the same code.*

## What's in here, and what isn't

There are **no game files, no converted game code and no ready-made app** here. You make those yourself from your own disc, and they stay with you. This repository holds:

- `port/`: the program around the game, widescreen, faster file reading, and `xboxrecomp.patch`, our changes to the toolkit
- `tools/`: scripts that convert, tune (`fastgen.py`) and build
- `xbox/`: the Xbox app and its packaging

`setup.sh` fetches the toolkit from its own authors.

## State: beta

Played on an Xbox One S up to the end of the third mission:

- mostly 30 fps (the game's own rate), with drops to around 20 in heavy fights, widescreen, sound, controller and vibration work
- saving works. Keep a few hundred MB free on the console: with full storage, saves fail without a message

Fixed since the first version:

- **a build made from this repository showed no picture**: the conversion script did not use the list of function names. If you built the first version, start again in a new folder
- there was no sound on the Xbox One S
- the view no longer widens after picking up a sniper rifle
- characters lost their legs, or had holes in them, at a distance
- some surfaces were black
- torch flames hung in the air beside their torches (changed after the last test on the console, not seen there yet)

Known problems:

- shadows sometimes pop in as big squares
- a faint upright line can show at the side of the picture
- one weapon's laser may show as a plain red line
- the sniper rifle's missing textures and a short wireframe flash were reported with the first version and have not been checked again

Not tested yet: later missions, co-op and System Link. Our own tests used a profile-guided build; this one is a normal build and may be a little slower.

## What you need

- Windows 10 or 11, and about 12 GB of free space
- Visual Studio 2022 or newer (or its Build Tools) with *Desktop development with C++*, CMake tools and a Windows 11 SDK
- [Git for Windows](https://git-scm.com) (run the scripts in Git Bash), Python 3.11 or newer
- your own **USA** disc as an `.iso` (`default.xbe` SHA-256 `25b1389b…292e16`); no other version works
- an Xbox One in Dev Mode and a USB drive with 2.5 GB free

## Build

```bash
bash setup.sh "D:/my discs/Brute Force.iso"
bash build.sh
```

For another speech language, use for example `SPEECH=de bash build.sh`.

## Install

1. Copy the `usb/BruteForce` folder to the top level of the USB drive and plug it into the Xbox.
2. Open the Xbox Device Portal in a browser and install `xbox/out/bf.msix`. The first build makes its own signing certificate (`CN=HomeDev`) in your Windows account.
3. Start it from Dev Home.

## Licence and credits

This repository is under the [GNU GPL version 3](LICENSE), because it changes GPL code.

- [xboxrecomp](https://github.com/phobos665/xboxrecomp) by its contributors (GPL-3, partly MIT and LGPL): the conversion toolkit. It includes parts of [xemu](https://github.com/xemu-project/xemu) and [doaxbv-re](https://github.com/NoRain211/doaxbv-re)
- [turok-evolution-recomp](https://github.com/danfreitas97/turok-evolution-recomp) (GPL-3): the copy of the toolkit used here
- [Tzeentchnet/BruteForce](https://github.com/Tzeentchnet/BruteForce) (MIT): the Windows version of this game; its notes helped a lot. If you want to play on a PC, go there

Made with a lot of help from Claude, an AI by Anthropic.

**Please don't share the finished app or the `.pak` files**: they contain the game. Brute Force belongs to its owners. This is an unofficial fan project, not connected to or approved by Microsoft or Digital Anvil. The screenshots show the original game's artwork.
