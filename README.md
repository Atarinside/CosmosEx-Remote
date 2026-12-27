# CosmosEx Remote 1.12 (test version)

> This version adds the TT high resolution (1280×960), which still has to be tried on a real TT with its special monitor.
> For everyday use, the [recommended version](https://github.com/Atarinside/CosmosEx-Remote/releases/latest) is 1.10.

(c) 2026 - Atarinside.com. Licensed under the GNU GPL v2 or later.

*Version française : [LISEZMOI.md](LISEZMOI.md)*

CosmosEx Remote shows the screen of your Atari on a PC, a Mac or a phone, and lets you use it remotely with the mouse and
the keyboard. It works over your home network, with any VNC viewer.
It is made for Atari ST, STE, Mega STE and TT computers fitted with a CosmosEx.

<p align="center">
<img src="screenshots/tt.png" width="49%" alt="Atari TT desktop seen in a VNC viewer">
<img src="screenshots/megaste.png" width="49%" alt="Atari Mega STE desktop seen in a VNC viewer">
</p>
<p align="center"><i>What you see on the PC: the desktop of a real Atari TT, on the left, and of a real Mega STE, on the right.</i></p>

- **One program for every machine.** `CEREMOTE.PRG` recognises the Atari when it starts and uses the engine written for it:
  one for the 68030 of the TT, another for the 68000 of the ST, STE and Mega STE.
- **It stays active in the background.** The desktop, GEM programs and many full-screen TOS programs remain visible and usable.
- **The whole keyboard works**, including accented characters.
- **You can paste text** from the PC to the Atari.
- **You can reboot the Atari** remotely.
- **You can protect access** with a password.
- **There is nothing to install on the CosmosEx**, and `CE_STING` is not needed.

## ⚠️ Use it on a home network only

There is **no password by default**: anyone connected to your network can see and control the Atari.
You can set one (see "Password"), but nothing is encrypted: the picture and the keys travel in the clear.
Never open the ports of this program on your internet router, even with a password.

## What you need

- An Atari ST, STF, Mega ST, STE, Mega STE or TT030, running TOS.
- A CosmosEx connected to the **ACSI** port and to your network.
- A VNC viewer on the other device, for example TigerVNC or RealVNC Viewer.

The Falcon, accelerator boards and CosmosEx devices connected through SCSI are not supported.

### CosmosEx versions

- **Tested hardware**: two CosmosEx v2 in ACSI mode, with a Raspberry Pi 3 B+ running Raspbian 9. Their software was built
  from the official sources of August 2019, with one fix for the display of files
  ([#213](https://github.com/atarijookie/ce-atari/pull/213)) that has nothing to do with the network.
- **Recommended software**: the latest version, from August 2019. Its network part has not changed since February 2017.
  Earlier versions were not tested.

To find your version, open the web page of the CosmosEx, then *Config* and *Update software*.

## Installation

1. Download `CEREMOTE.PRG` from the [Releases](https://github.com/Atarinside/CosmosEx-Remote/releases) page.
2. Copy `CEREMOTE.PRG` to the Atari.
3. Try it by double-clicking it. The program says that it is installed and shows the address to type in the VNC
   viewer. Press a key to go back to the desktop.
4. To run it at every start, copy it to the `AUTO` folder of the boot drive, **after** the other programs.

When you switch on the Atari and the CosmosEx together, the CosmosEx takes longer to start. The program waits for it for up to
15 seconds, then lets the Atari carry on.

Messages are in French on a French TOS, and in English on the others.

To uninstall the program, take it out of the `AUTO` folder and reboot.

## Connecting

In the VNC viewer, type the address shown by the program. To see it again, run `CEREMOTE.PRG` once more on the Atari.
It is the IP address of the CosmosEx, which is also shown by its configuration tool.

    IP_ADDRESS

Only one person can be connected at a time. The program answers on three ports: 5900, the default one, 5901 and 5902.
If somebody is already connected, or if the window is stuck, connect to another port: the new connection replaces the old one.

    IP_ADDRESS:5901

## Password

The password is optional. To set one:

1. Create a text file named `CEREMOTE.INF`, containing only this line:

       PASSWORD=mysecret

2. Put this file in the right place:
   - if `CEREMOTE.PRG` runs at startup: in the `AUTO` folder, next to it (`C:\AUTO\CEREMOTE.INF`);
   - if you run it by hand: in the same folder as the program.
3. Reboot the Atari: the file is only read when the program starts.

To remove the password, delete this file and reboot.

- The password has 8 characters at most, a limit of standard VNC. Any further characters are ignored. Use plain letters and
  digits only, without accents.
- After a wrong password, the connection is refused after 2 seconds.
- If the file exists but has no `PASSWORD=` line, the program does not install itself. A typing mistake therefore cannot leave
  the Atari open without protection.
- Do not use an important password: anyone who has access to the Atari can read this file.

To check that a password is active, look at the server status, described below.

## Pasting text from the PC

1. Copy the text on the PC, as usual.
2. In the VNC window, press **Shift+Insert** or **Ctrl+Alt+V**.

The program then types the text on the Atari, as if you were using the keyboard. It therefore works in every program that reads
the keyboard normally. It types about 25 characters per second, up to 4000 characters. Press any key to stop it.

Copying the other way, from the Atari to the PC, is not possible. To exchange files, use the shared folder of the CosmosEx.

## PC keys that do not exist on the Atari

| PC key | Atari equivalent | Usual effect in a text editor |
|---|---|---|
| End | Shift+Right arrow | Go to the end of the line |
| Ctrl+End | Shift+Home | Go to the end of the text |
| Page Up | Shift+Up arrow | Go up one page |
| Page Down | Shift+Down arrow | Go down one page |

The Home key is the Home key of the Atari, which usually goes to the start of the text. To go to the start of the line, use
Shift+Left arrow. The exact effect of these keys depends on the program you use.

## Rebooting the Atari remotely

Send **Ctrl+Alt+Del** from the VNC viewer, with the button or menu item made for it. The Atari reboots at once, without asking
for confirmation. The connection is closed: connect again once the Atari has restarted.

This also works when a program hangs, as long as the VNC server still responds. Do not use it while copying files: the program
waits for the current disk access to end, but not for the whole copy.

## Checking the server status

Once the server is installed, run `CEREMOTE.PRG` a second time by double-clicking it. It does not install itself again: it shows
the status of the server and the address to type in the VNC viewer.

<p align="center"><img src="screenshots/status_en.png" alt="Status screen of CosmosEx Remote"></p>

- **P** pauses the server: the connection ends, and nobody can connect any more. Press P again to resume. This is done on the
  Atari itself, since remote access is off.
- **R** refreshes the screen, as it does not change by itself.
- Any other key closes this screen. The server itself stays installed.

If you report a problem, please attach the file `CEREMOTE.LOG`, written in the current folder at the same time: it holds technical
figures that help to understand what happened. It contains neither your address nor your password.

## Speed

Measured on real machines, over Wi-Fi:

| | TT030 | Mega STE at 16 MHz |
|---|---|---|
| Full display of the desktop | 0.8 s | 0.6 s |
| Delay between a mouse movement and the picture (median) | 47 ms | 68 ms |
| CPU used when nothing moves | 6 % | 8 % |
| CPU used when the mouse never stops moving | 17 % | 20 % |

## Limits

| | TT030 | ST, STE and Mega STE |
|---|---|---|
| Size of the picture sent | 640×480, or 1280×960 in TT high | 640×400 |
| Resolutions shown | All: ST low, medium and high, TT low, medium and high (\*) | All: ST low, medium and high |
| Full-screen games and demos | The picture stays live, unless the program disables all interrupts or moves their table | The picture freezes if the program takes over both the screen interrupt and the 200 Hz timer, which is common |
| Fine horizontal scrolling | Not reproduced | Not reproduced on STE and Mega STE: up to 15 pixels off |
| Memory used | About 340 KB | About 130 KB |

(\*) TT high needs the special Atari monitor. It was only tested on an emulator: if you have this monitor, please tell us how it
works in the *Issues* tab.

When the picture freezes, it comes back when the program ends.

On every machine:

- sound is not sent;
- colour changes made while the picture is being drawn, such as gradients or more than 16 colours on an ST, are not reproduced;
- in a program that handles the mouse by itself, the Atari pointer and the PC pointer may not match. They stay aligned in GEM;
- the program was only tested with TOS, not with MiNT or MagiC.

### While the CosmosEx plays music

This concerns [CosmosEx Media Player](https://github.com/Atarinside/CosmosEx-Media-Player), for example. If you close the VNC viewer
during a track, the port it was using stays busy until the track ends. In that case, connect to port 5901, then to port 5902 if needed.
Stopping the music frees all the ports.

The problem comes from the CosmosEx, which passes its open connections to the audio player. A fix has been offered to its author
([#216](https://github.com/atarijookie/ce-atari/pull/216)).

## Tests

- **On a real TT030 (TOS 3.06) and a real Mega STE**: desktop, mouse, 164 keys, pasted text, repeated connections and cut-offs,
  full-screen programs and file copies during a session.
- **With RealVNC Viewer, on these two machines**: display, mouse, keyboard, password and reboot with Ctrl+Alt+Del. Pasted text and
  the End key were checked on the TT.
- **On an emulator** (Hatari with EmuTOS and the real network code of the CosmosEx): ST with 512 KB of memory, STE, Mega STE and
  TT, in every resolution. The picture received was compared with the original pixel by pixel. The password was also tested
  with TigerVNC, and the reboot with a program stuck in a loop.
- **Not tested yet on real machines**: ST, STF, Mega ST and STE, and TT high resolution. Your feedback is welcome in the *Issues* tab.

## Building

On Linux or WSL, install the packages `gcc` and `gcc-m68k-linux-gnu` (Debian and Ubuntu names), then run:

    ./build.sh

The result is `build/CEREMOTE.PRG`. With gcc 13.3 and binutils 2.42, it is identical to the one in the `bin/` folder.
To understand or change the program, read [DEVELOPER.md](DEVELOPER.md): how it works, traps, tests.

| File | Role |
|---|---|
| `src/boot.S` | Recognises the machine and picks the engine |
| `src/start.S`, `src/main.c` | TT engine (68030): installation and interrupt |
| `src/start_st.S`, `src/main_st.c` | ST, STE and Mega STE engine (68000): installation and interrupts |
| `src/common.S`, `src/p2c.S` | Assembly tools shared by both engines |
| `src/slice.c` | Work done at every screen refresh: look for changes, prepare what to send |
| `src/session.c` | Ports, connections, sending and receiving |
| `src/net.c` | Dialogue with the network module of the CosmosEx, through the ACSI port |
| `src/protocol.c` | VNC protocol messages (RFB 3.3 to 3.8) |
| `src/auth.c` | Password |
| `src/video.c` | Reading the screen, shared part |
| `src/video_tt.c`, `src/video_st.c` | Resolutions, palette and detection of changes, for each engine |
| `src/image.c` | Building a picture to send |
| `src/colors.c`, `src/outbuf.c` | Colour format, send buffer |
| `src/hextile.c` | Hextile encoding |
| `src/zrle_tt.c`, `src/zrle_st.c`, `src/conv_st.S` | Uncompressed ZRLE encoding, for each engine |
| `src/input.c` | Mouse, keyboard and pasted text |
| `src/status.c` | Status screen and messages |
| `src/os.c` | System calls |
| `tools/elf2prg.c` | Turns the compiled file into a TOS program |
| `tests/` | Test programs, described in `DEVELOPER.md` |

## Credits

- [Jookie](https://github.com/atarijookie), who created the CosmosEx and its network protocol
  ([ce-atari](https://github.com/atarijookie/ce-atari)).
- The authors of [Hatari](https://hatari.tuxfamily.org) and [EmuTOS](https://emutos.sourceforge.io), used for the tests.

VNC is a registered trademark of RealVNC Ltd. This project is not affiliated with RealVNC, nor with the CosmosEx author.
