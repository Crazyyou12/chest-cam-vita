# Chest Cam for PS Vita

The browser game Chest Cam, rebuilt as a Vita homebrew app. **Test build 5**: a safe room where you pick what to play,
zombie rounds, a zombie DMZ on a much bigger map, the carbine with reloads, and sound. The other guns are not in it yet.

## DMZ
Go in, search crates (hold X), then reach the green smoke and stay near it for 30 seconds. Loot you get out with goes into your stash,
saved in `ux0:data/chestcam/save.txt`. Die or quit and that run's loot is gone.

## Install
1. Your Vita needs `libshacccg.suprx` in `ur0:data/`. Many ports need it; if you have run one that does, you already have it.
   Otherwise the ShaRKBR33D app installs it.
2. In HENkaku Settings, turn on **Enable Unsafe Homebrew**.
3. Download `ChestCam.vpk` from this repository's Releases page, copy it to the Vita and install it with VitaShell.

## Controls
| Button | Action |
|---|---|
| Left stick / right stick | Move (push fully forward to run) / look |
| R / L | Fire / aim |
| Square | Reload |
| Circle | Slide |
| X | Choose, at a light in the safe room. Hold to search a crate |
| Start | Pause (Circle goes back to the safe room) |
| D-pad up | Chest light |
| Select | Lens effect on or off |

If it closes by itself, send back `ux0:data/chestcam/log.txt`.
