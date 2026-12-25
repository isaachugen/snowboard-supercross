# Cornice Rush (working title)

An original arcade snowboard racer for macOS. See `PLAN.md` for the full plan.

**Status: milestone 0.** This is a test of controllers, split screen, frame rate and
memory. The code was written in a cloud session without Unreal. It is not compiled yet.

## Start

```
Scripts/mac.sh check     # Shows Unreal, Xcode, macOS and free disk space
Scripts/mac.sh play      # Compiles, then starts the test
Scripts/mac.sh package   # Makes a Mac app in Packaged/
```

The script uses the newest Unreal 5 version in `/Users/Shared/Epic Games`.

## Controls in the test

Press **Options** (PS5) or **Start** (PS3) to change the layout for your player.

| Action | Modern (default) | Classic | Keyboard (player 1) |
|---|---|---|---|
| Move and turn | Left stick or D-pad | Left stick or D-pad | W A S D |
| Crouch, then jump | Hold, then release Cross | Same | Space |
| Spin and flip in the air | **Right stick** | Left stick or D-pad | Arrow keys |
| Boost | R2 | Square | Left Shift |
| Change layout | Options / Start | Same | Tab |

L1, L2 and R1 only show on the screen for now.

## Test list

1. Two PS5 controllers by USB. Each must move only its own box.
2. Two PS5 controllers by Bluetooth.
3. One PS3 controller by USB, then by Bluetooth, together with one PS5 controller.
4. Three PS5 controllers: set `LocalPlayers=3` in `Config/DefaultGame.ini`.
5. Repeat test 1 in the packaged app.

For each test, record: pass or fail, fps, and memory.
