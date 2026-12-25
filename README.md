# Cornice Rush (working title)

An original arcade snowboard racer for macOS. See `PLAN.md` for the full plan.

**Status:** the movement math is tested without Unreal (`Tests/run.sh`). The Unreal
code was written in a cloud session and is not compiled yet.

## Start

```
Scripts/mac.sh check        # Shows Unreal, Xcode, macOS and free disk space
Scripts/mac.sh slope        # Snow movement on a grey course. Works with a keyboard
Scripts/mac.sh controllers  # Split screen controller test
Scripts/mac.sh package      # Makes a Mac app in Packaged/
```

The script uses the newest Unreal 5 version in `/Users/Shared/Epic Games`.

## Controls

| Action | Keyboard (player 1) | Modern gamepad (default) | Classic gamepad |
|---|---|---|---|
| Steer | A, D | Left stick or D-pad | Left stick or D-pad |
| Crouch, then jump | Hold, then release Space | Cross | Cross |
| Spin and flip in the air | Arrow keys | Right stick | Left stick or D-pad |
| Grab in the air | Q or E | L1, L2, R1 | L1, L2, R1, R2 |
| Boost on the snow | Left Shift | R2 | Square |
| Restart the run | R | Triangle | Triangle |
| Change gamepad layout | Tab | Options / Start | Options / Start |

## Slope test

Poles: blue = course edge, red = ramp, green = finish.
Hold Space on a ramp and release it near the red poles. Stop the spin before you land.
All feel values are in `Tuning`, at the top of `Source/SnowboardSupercross/RiderSim.h`.

## Controller test (when you have the gamepads)

1. Two PS5 controllers by USB. Each must move only its own box.
2. Two PS5 controllers by Bluetooth.
3. One PS3 controller by USB, then by Bluetooth, together with one PS5 controller.
4. Three PS5 controllers: set `LocalPlayers=3` in `Config/DefaultGame.ini`.
