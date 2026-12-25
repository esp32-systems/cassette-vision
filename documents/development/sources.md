# Sources

## The framework

| Source | Used for |
| --- | --- |
| commander-x16, `2750120` (the owner's) | common, display, usb, hid, keyboard, sound, storage, roms, network, the build and the runtime |
| aquarius-plus, `9bd64d0` (the owner's) | The debugger's workings, by way of the PV-1000 |
| pv-1000 (the owner's) | The menu, settings, running at the right speed, `control` and `control.py` |

No other system has a µPD777, so there was none to compare this one with.

## Others' work

| Source | Used for |
| --- | --- |
| PD777, by W88DodPECuThLOl, github.com/W88DodPECuThLOl/PD777 (MIT) | How the picture is made up, the colours, the sound's echo, and what the games need that the documents don't say. Written again here, in C. `NOTICE` has it |
| Tetsuji Oguchi's papers, www.oguchi-rd.com | The chip : the 777 Design Note above all |
| MAME (`upd777`, `cassvisn`, and its list of cartridges) | Read, for the dumps' format and checksums. Not copied |

`hardware.md`, section 9, has all of them.

## The licence, and what may be published

- **MIT** (`LICENSE`), with the parts by others in `NOTICE`.
- **The 11 games in `disks/carts` are Epoch's**, and aren't under the MIT licence. The owner decided to include them, on 25th December 2026, though `common/reference.md` says that games never are. So `audit.py` lists them.
- **These aren't ours to publish**, so they aren't in the repository. The owner's copy has them :

| In | What |
| --- | --- |
| `documents/reference/cartridges` | The 11 games' dumps, which `disks/carts` is made from |
| `documents/reference/manuals` | Epoch's manuals, and translations of them |
| `documents/reference/*.pdf`, `rom-dumps`, `videos` | Tetsuji Oguchi's papers, his dumps, and videos |
| `documents/reference/Epoch Cassette Vision ROMs and Emulator` | Where the dumps came from |
