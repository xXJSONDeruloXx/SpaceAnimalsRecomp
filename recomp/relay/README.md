# Experimental engine switching for Windows

Relay runs the Windows recomp and a local US 1.1 cartridge in BizHawk 2.11.1. Press **F8** or click **L3** when the title bar offers switching. Use **F1 → Controls → L3 engine switch** to disable the controller shortcut. F8 stays available.

The recomp owns the campaign. Relay exchanges player state, input, matched combat events and emulator frames through per-launch shared memory. The active engine supplies the picture and audio. The two simulations can diverge. Relay returns to the recomp when a scene, position or clock falls outside the supported range.

## Local build

Start with a working Windows build for game update 1.2.0. The hooks depend on that build and the US 1.1 memory layout. Use the project's Windows GCC toolchain on PATH. Run these commands from the repository root in PowerShell.

```powershell
python recomp/link.py --relay --out recomp/build/full/RelayFull.exe
$env:RELAY_ROM = 'D:\Games\game.z64'
$env:RELAY_HAWK = 'D:\BizHawk\EmuHawk.exe'
$env:FLIGHT_DIR = (Resolve-Path recomp/relay).Path
New-Item -ItemType Directory -Force "$env:FLIGHT_DIR/evidence" | Out-Null
```

Use your own files and adjust the two example paths. Use a dedicated BizHawk profile with Lua enabled. Game files, emulator binaries, campaign saves and emulator states are excluded from the branch.

## Prepare local entry states

Run each script with the same emulator, core and ROM. Preparation drives game menus and writes local states. Keep a separate copy of any states you want to preserve. The scripts exit the emulator when finished. Check the logs before continuing.

```powershell
function Invoke-RelaySetup([string]$Script) {
    & $env:RELAY_HAWK "--lua=$env:FLIGHT_DIR/$Script.lua" $env:RELAY_ROM | Out-Null
}
Invoke-RelaySetup prepare
$env:INTROS = '1'
Invoke-RelaySetup prepare
Remove-Item Env:INTROS
Invoke-RelaySetup arrivals
Invoke-RelaySetup arenas
$env:EXTRA = '1'
Invoke-RelaySetup events
Remove-Item Env:EXTRA
Invoke-RelaySetup test_wolves
```

Check `prepare.log` for the stages you intend to use. If the Andross entry is paused, copy the original `andross.State` to `evidence/andross-paused.State`, run `Invoke-RelaySetup final_check` and use the resulting `andross-playing.State` as `andross.State`. State preparation from a fresh profile remains experimental.

## Run

```powershell
python recomp/relay/launch.py --corneria
```

Start a campaign in the recomp. The launcher uses a separate save directory. An optional local `corneria-start.save` seeds a new Relay campaign. Keep the emulator and its Lua console running while playing. Close the recomp to end the session.

Only mapped moments are supported. Star Wolf pilots are paired by identity, scripted enemies by event type and proximity, and Granga's backpack uses a 2-to-1 damage conversion. Other boss parts, enemy AI, projectiles, branch choices and cutscenes can diverge. The hard-route Andross mapping covers the dive and first corridor. Complete deciding objectives in the recomp.

## Checks

```powershell
python recomp/relay/test_pad.py
g++ -std=c++17 recomp/relay/combat_test.cpp -o recomp/build/combat_test.exe
& ./recomp/build/combat_test.exe
```

The controller test simulates button edges and preference reloads. The combat test exercises matching, slot reuse, damage scaling and final hits. Optional trace runs require your own compatible campaign seed. For example, `--test --stage 3 --exercise --trace area6` uses `sector-start.save` and injects damage into a disposable run. Use `audit.py` on the resulting log to distinguish aligned returns from automatic fallbacks. Keep all trace files and snapshots local.
