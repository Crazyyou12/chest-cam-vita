# Chest Cam for PS Vita

**Chest Cam** is a first-person shooter for PS Vita, seen through a body camera: a curved lens, camera shake as you move, and a timestamp on screen. You clear zombies out of dark, abandoned buildings. It is a single-player homebrew version of the browser game of the same name.

## What you can do
- **Safe room:** pick what to play, visit the gun shop and test-fire your guns.
- **Zombies:** survive rounds that get harder, with walkers, runners and big brutes. Earn points to buy guns off the wall, grenades and perk machines.
- **Subway:** a dark station with train cars, where points also open shutters to new areas.
- **DMZ:** search crates for loot on a large map, then reach the green smoke and hold out until pickup. Die and you lose that run's loot.
- **Gun shop:** spend DMZ cash to unlock guns and attachments.
- **Knife and grenades:** for when you are surrounded or out of ammo.
- **Perks:** Quick Hands (faster reloads), Tough Skin (more health) and Fast Feet (faster movement).
- **Guns:** carbine, SMG, shotgun, marksman rifle, pistol and revolver, with sights, suppressors, grips, flashlights, lasers and bigger magazines.
- **Extras:** day or night, Hardcore mode, and settings for look speed, camera shake, lens effect and volume.

**Download:** get `ChestCam.vpk` from the [Releases page](https://github.com/Crazyyou12/chest-cam-vita/releases/tag/vita). This is test build 12 and still being worked on.

Your guns, settings and stash are saved in `ux0:data/chestcam/save.txt`.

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
| Triangle | Swap between your two guns |
| Circle | Slide |
| X | Choose at a light, buy, or hold to search a crate |
| Start | Pause menu (resume, restart, settings, controls, safe room) |
| D-pad up | Flashlight |
| D-pad left | Knife |
| D-pad right | Grenade |

If it closes by itself, send back `ux0:data/chestcam/log.txt`.
