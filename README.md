# Chest Cam for PS Vita

The browser game Chest Cam, rebuilt as a Vita homebrew app. **Test build 1**: the warehouse, the bodycam camera, the carbine,
moving, aiming, sliding and shooting. Zombies, the other guns, reloads, sound and the menu are not in it yet.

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
| Circle | Slide |
| D-pad left | Day or night |
| D-pad up | Chest light |
| Select | Lens effect on or off |

If it closes by itself, send back `ux0:data/chestcam/log.txt`.
