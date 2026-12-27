# Developer notes

How CosmosEx Remote works inside, what to know before changing it, and how to test a change. To install or use the program, see
[README.md](README.md).

## Overview

`CEREMOTE.PRG` is a resident program. At each screen refresh (the VBL interrupt, 50 to 71 times a second), it does a small slice of
work, then hands the processor back to the running program. It never calls TOS from the interrupt: it reads the video registers and
the screen directly, puts keys straight into the TOS keyboard queue, and drives the CosmosEx through the ACSI port with its own code.

The CosmosEx handles TCP/IP. The Atari only opens listening ports, sends blocks of bytes and collects the ones that arrived.

## The path of a picture

1. **Search** (`scan_work` in `video_tt.c` and `video_st.c`): the screen is compared with a copy, `shadow`, one line in 8 per pass.
   Where they differ, 16×16 blocks are marked in `dirty[][]`. The area around the mouse is checked separately (`check_area`
   in `video.c`), so that the pointer stays smooth.
2. **Encoding** (`image.c`): when the client has asked for a picture, marked blocks are read, copied into `shadow` and written to the
   send buffer `out`. This may take several slices; the position is kept from one to the next.
3. **Sending** (`send_data` in `session.c`): 8 KB at most per ACSI command.

What the client sees is the *canvas*: 640×400 on the ST; on the TT, 1280×960 in TT high and 640×480 in the other modes. Low
resolution pixels are doubled there. `tx` and `ty` always count canvas blocks; `V` (`struct video`) holds the current mode and how to
go from one to the other.

The protocol gives the size of the canvas once, when a session starts. `canvas_fit` in `video_tt.c` chooses it; if a program changes
to a mode that needs the other size, the session is closed and the client has to connect again. On a real TT this should not happen:
TT high depends on the monitor, not on the program.

## One slice of work

`core_slice` in `slice.c`, in this order:

1. look at the video mode and prepare a search pass, if one is due;
2. type one character of pasted text;
3. network (`network_step`): send, receive, and from time to time read the state of the connections. The CosmosEx takes about 1 ms
   to answer a command: the search pass runs meanwhile, through `net_bg`;
4. check around the mouse, finish the search pass;
5. encode, until the time allowed is over (`BUDGET` in `ceremote.h`).

Nothing is done when nobody is connected, apart from one look at the ports every 12 VBLs.

If the disk is in use (`FLOCK` is set), the network part is skipped: the ACSI port is shared with the hard disk driver.

## Second launch

`status_screen` in `status.c` runs in a second copy of the program. It finds the `INFO` record of the resident one, which may be of
another version, and reads its counters through pointers. The address of the CosmosEx is asked again each time, with a buffer of its
own (`net_addresses` in `net.c`). Never use the "identify" command of the network module for that: it closes every connection.

## Two engines in one program

The same C files are compiled twice: for the 68030 (TT), and for the 68000 with `ENGINE_ST` defined. `build.sh` adds the prefix `t_`
or `s_` to every symbol, and links both into one file. `boot.S` looks at the cookie jar and jumps to the right one.

What differs is kept in separate files (`video_tt.c`, `zrle_tt.c`, `main.c`, and `video_st.c`, `zrle_st.c`, `main_st.c`). The
settings of each engine are together at the top of `ceremote.h`. Please avoid adding `#ifdef ENGINE_ST` elsewhere.

| | TT030 | ST, STE, Mega STE |
|---|---|---|
| Interrupt | Vector table moved with the VBR register: programs that change the vectors do not notice | `$70` and `$114` hooked (XBRA); each hook puts the other one back if a program removes it |
| Already installed? | `CERM` cookie | `CERM` identifier in the XBRA chain |
| Encoding | The shorter of Hextile and ZRLE, block by block | Always ZRLE if the client knows it, by tiles of 64×16 |
| Send buffer | Allocated in ST-RAM | The room of the TT engine, useless on an ST (see `ceremote.ld`) |

ZRLE is sent inside zlib blocks of the "stored" kind: nothing is compressed, but any client can read it. It is still short, because
screens with 2, 4 or 16 colours only need 1, 2 or 4 bits per pixel. These bits come straight from the bit planes, without ever
converting pixels one by one. That is where the speed comes from.

## Files

The table is in [README.md](README.md#building). To discover the code, read in this order: `ceremote.h`, `slice.c`, `session.c`,
`protocol.c`, `image.c`, then the `video` and `zrle` files of one engine.

## Traps

**CosmosEx**

- Sending is blocking on its side. If its network buffers are full, the whole CosmosEx waits, disks included. This is why a picture
  never exceeds `IMAGE_MAX`.
- It keeps our listening ports when the Atari reboots. `ports_open` recognises them by their number and closes them first.
- A port may stay busy long after it was closed, while the CosmosEx plays music. There are three ports for this reason, and each one
  is tried again on its own.
- When it does not answer, every attempt freezes the Atari for up to a second. Attempts are therefore spaced out.
- `net_info` writes its answer into `dma_buf`, and so do most other commands. Read everything you need before sending another one.

**68000**

- Words and longwords must be at even addresses. Each ZRLE tile has an even size on purpose.
- Divisions are slow, and gcc may call a 32-bit multiplication where one instruction would do. Use `scaled_down` and `mul16`, and look
  for `__mulsi3` and `__divsi3` in the compiled file when a loop is slow.

**68030**

- The data cache separates user and supervisor accesses. Memory written by a program in user mode may look old from the interrupt:
  `dcache_clear` runs at the start of every slice and around every switch.
- With `-fno-strict-aliasing`, the compiler reads global variables again after each write through a pointer. Copy them into local
  variables before a loop.

**TOS and programs**

- The 200 Hz timer may be stopped by a program: never wait for it without a limit. Network waits count loop rounds instead,
  measured at installation.
- The AES reads the state of Shift separately from the keys. This is why `fake_shift` exists.
- `struct video` and `INFO` are read by a second launch of the program, possibly of another version. Only add fields at the end.

**VNC**

- A colour format or an encoding requested by the client must only be applied between two pictures.
- A client that connects replaces the previous one. When a session ends, `input_release` lets go of all keys and buttons, otherwise
  Shift or Alt could stay down on the Atari.

## Building

See [README.md](README.md#building). The code is formatted with `clang-format` (settings in `.clang-format`) and compiles without any
warning; please keep it so. For a change that should not affect the program, such as comments or names, compare `build/CEREMOTE.PRG`
before and after: the two files must be identical.

## Tests

**On a PC, without an Atari**: `tests/fuzz/fuzz.sh [connections] [seed]` runs both engines against clients that send anything, with
the memory checkers of gcc. The hardware and the assembly routines are replaced by C code, so those are not covered. Run it after any
change to `protocol.c`, `session.c`, `image.c`, `input.c` or an encoder; 500 connections take about 10 seconds.

**With an Atari or an emulator**: `python3 tests/check.py <address>` needs Python 3 and numpy. It checks that all encodings and
colour formats give the same picture, measures the speed, and connects again and again. Add `reboot` to try Ctrl+Alt+Del, which
really reboots the Atari. Remove the password first.

**Difficult screens**: `sh tests/atari/build.sh` builds `build/RANDOM.TOS`. It fills the screen with random blocks, one minute per
resolution; with the monitor of TT high, that one only. Run `check.py <address> pictures` during each of them.

**By hand**, in a VNC viewer, as nothing automatic covers them: typing with Shift, Ctrl and Alt, the End and Page keys in a GEM
editor, pasting several lines, the password, the mouse while a program works, a file copy during a session.

**Emulator**: `--machine tt --monitor mono` starts Hatari in TT high. Hatari does not know the CosmosEx. During development, its ACSI code was changed to pass the commands of the CosmosEx
to the network code of [ce-atari](https://github.com/atarijookie/ce-atari), compiled on the PC. This patch is not in the repository.
An emulator is good enough for pictures and protocol, but not for timing nor for the behaviour of the original TOS: always finish on
a real machine.

### Finding out where the time goes

Do not guess: the profiler of Hatari counts the cycles of each instruction (`profile on` in its debugger, then `profile save`).
Match the addresses with the symbols of `build/ceremote.elf`. Look at three cases: whole pictures, a moving mouse, and a screen at
rest. Setting a breakpoint clears the figures, so set the final one, for example `b VBL ! VBL :300`, before starting.

Share of the processor used by version 1.9, connected, emulated machines:

| | TT030, medium resolution | Mega STE, low resolution | Mega STE, medium resolution | Mega STE, high resolution |
|---|---|---|---|---|
| Screen at rest | 4 % | 7 % | 7 % | 7 % |
| Mouse always moving | 9 % | 25 % | 22 % | 22 % |

The emulator answers for the CosmosEx at once; the real one takes 1 to 2 ms per command, and part of this wait is lost. So
measure on the real machines too, by counting the turns of a loop in a program that uses the whole screen. Version 1.9, real
machines, medium resolution:

| | TT030 | Mega STE at 16 MHz |
|---|---|---|
| Screen at rest | 6 % | 8 % |
| Mouse always moving, 30 positions per second, pointer hidden by the program | 17 % | 20 % |

Test both cases, pointer visible and pointer hidden: version 1.8 was faster than 1.7 with the first and slower with the second.

### Reference speeds

Whole desktop, version 1.7, real machines over Wi-Fi, as measured by `check.py speed`:

| | TT030 | Mega STE at 16 MHz |
|---|---|---|
| ZRLE, 256 colours | 0.80 s | 0.59 s |
| ZRLE, 32 bits | 0.82 s | 0.64 s |
| Hextile, 32 bits | 1.81 s | 1.57 s |

These figures depend on what the desktop shows: compare two versions on the same screen, one after the other.
