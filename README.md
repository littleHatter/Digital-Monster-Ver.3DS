# Digital Monster Ver. 3DS

A Nintendo 3DS homebrew emulator for vintage Digital Monster virtual pets,
built on Paramix Studio’s V1Emu with some elements derived from Brickemupy.

![alt text](https://github.com/littleHatter/Digital-Monster-Ver.3DS/blob/main/DM3DS1.webp "Gameplay Screenshot")  ![alt text](https://github.com/littleHatter/Digital-Monster-Ver.3DS/blob/main/DM3DS7.webp "Gameplay Screenshot") 

## Install

1. Extract the install ZIP to the root of the SD card so the application is at
   `/3ds/DigitalMonster/DigitalMonster.3dsx`.
2. Put your Digimon v-pet ROM dumps in `/3ds/DigitalMonster/roms/`. Name
   them `DigimonV1.bin`, `DigimonV2.bin`, `DigimonV3.bin`, `DigimonV4.bin`, etc. as appropriate.
   The picker also recognises `DigimonV5.bin`, `DigimonV6.bin`, should they ever be dumped.
3. Launch **Digital Monster Ver. 3DS** from the Homebrew Launcher and choose an
   available ROM for the active slot. (Alternatively, install the .cia and launch from the home menu)

The emulator expects 12 or 16 KiB ROM images with each 12-bit word stored
as two bytes, with the high nibble in the first byte.

## Replacing a ROM

If a slot’s saved ROM is changed or missing, opening the slot automatically
shows Version Selection. Pick an available ROM to start a fresh pet in that
slot. The old save is left in place until the new save is written successfully.
Press physical B to leave the picker and switch slots. If you restore the
original ROM file before choosing a replacement, the old pet can still load.


## Play

| Control | Action |
| --- | --- |
| Physical X, A, B | Toy A, B, C, respectively |
| Bottom-screen toy buttons | Toy A, B, C |
| Frame Lock | Open customization, music options and device reset screen|
| Numbered Keychains | Switch to a save slot on the current page |
| Page Swap Arrows | Toggle files 1–5 and 6–10 while the active pet keeps running |
| SAVE | Save the active slot |
| START | Save and exit |
| Timescale Arrows | 1×, 2×, 5×, 10×, 25× or MAX |
| 3D Slider | Active depth effect on virtual pet screen |

There are ten save slots. 
The app reopens the last played file on its matching tab page. On first launch,
or if the saved selection cannot be read, it opens File 1. Inactive slots are frozen, so your pet isn't in danger if you aren't paying attention to them while you work on another toy. Save files are under
`/3ds/DigitalMonster/saves/`. 

If a Digimon calls for attention, the timescale is automatically reverted to 1x to stop accidental care mistakes.

Customise lets you choose a top-screen background, bottom-screen frame,
brick palette and optional music. Hold Reset in Customise for five seconds
to choose a new ROM for the active slot. The original slot is replaced when
the new choice is successfully saved.

## Battles

From the toy’s BATTLE splash, press Toy A or B to open the battle roster.
Each of the six roster pages has 13 opponents. Wins unlock the next opponent,
and completing a page earns its crown. Roster progress is shared among slots.
Roster pages are independent of the ROM loaded for your pet.

For local multiplayer, open the roster and tap **Wireless** on both consoles.
Tap **Host** on one and **Join** on the other. Bring a battle-eligible toy on
each console and enable wireless. Tap **Back** or press physical B to leave
the wireless menu. 

## Online challenge codes

From the battle roster tap Wireless, then Online in the upper left.
Tap Create Code to display your toy’s six-character challenge code. Share
the code with another player however you like. Tap Enter Code, type their
code using the system keyboard, and confirm to start a battle.
Tap Back or press the 3DS B button to return to Wireless.

Codes contain the toy’s opening battle data. A checksum catches mistyped
codes. Case is ignored, and valid codes can be reused. Each console runs
the battle independently, so the two results might not agree.

## Optional music

Place the stereo 16-bit PCM WAVs from the optional music pack into `/3ds/DigitalMonster/music/`. 
Select an available gameplay track in Customise to enable music and battle themes.

## Build from source

Install devkitARM, libctru, the 3DS tools (`3dsxtool` and `smdhtool`),
GNU Make, and Python 3 with Pillow 10.1 or later. Set `DEVKITPRO` to your devkitPro
installation, then run `make`. The build produces
`3ds/DigitalMonster/DigitalMonster.3dsx` and its SMDH metadata.
Run `make host` to build the desktop replay tool.

## Credits

Digital Monster Ver. 3DS is maintained by the Digimon 3DS Project.
The emulator core is derived from mameise’s Paramix Studio V1Emu
(commit `b114ca49ea1d5a15b11776be0af9563bcff77798`), which is based
on Jean-Christophe Rona’s TamaLIB. See [LICENSE](LICENSE),
[NOTICE.md](NOTICE.md), and [the TamaLIB license](core/LICENSE_tamalib).
Some graphical assets derived from assets included with Azya52's [BrickEmyPy](https://github.com/azya52/BrickEmuPy) 
