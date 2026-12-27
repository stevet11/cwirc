# CWirc — morse code over IRC

[![Build](https://github.com/stevet11/cwirc/actions/workflows/build.yml/badge.svg)](https://github.com/stevet11/cwirc/actions/workflows/build.yml)

CWirc sends and receives raw morse code over the internet, using IRC servers
as reflectors. It works like a radio: you key morse with the mouse, a real
straight key or paddle, or a USB key adapter. CWirc sends what you key, and
plays what other CWirc users send, with a sidetone and an automatic decoder.
It has virtual "CW channels", several senders on one channel, and optional
QRN and propagation simulation.

CWirc runs inside your IRC client as a plugin. Version 2.1.0 supports:

| IRC client | Linux | Windows 10/11 |
|---|---|---|
| [HexChat](https://hexchat.github.io) 2.16 | yes | yes (64-bit HexChat) |
| [mIRC](https://www.mirc.com) 7 | — | yes |
| [AdiIRC](https://adiirc.com) 4 | — | yes |

Everyone you talk to needs CWirc, whatever IRC client they use. Other people
in the IRC channel only see coded lines, so use CWirc on channels meant for
morse.

## Installing

**Windows:** download `CWirc-<version>-setup.exe` from the
[releases page](https://github.com/stevet11/cwirc/releases), close your IRC
client and run it. The setup finds HexChat, mIRC and AdiIRC and installs CWirc
for the ones you pick. It needs no administrator rights. See
[README.windows](README.windows).

**Debian and Ubuntu:** the [releases page](https://github.com/stevet11/cwirc/releases)
has packages for Debian 12 and 13 and Ubuntu 22.04 and 24.04, on amd64 and
arm64 (Raspberry Pi OS 64-bit included). Pick the one for your release and
install it with apt, which also installs HexChat:

    sudo apt install ./cwirc_2.1.0-1*deb12_amd64.deb

**Other Linux, or from source (HexChat):** build it for your user. No root is
needed:

    sudo apt install build-essential pkg-config libgtk2.0-dev libasound2-dev hexchat
    make
    make install

See [README.linux](README.linux) for other options and other distributions.
Use the distribution's HexChat: the Flatpak and Snap builds can't start
CWirc's control panel.

## Using it

1. Connect to an IRC server and join a channel used for morse.
2. Type `/CW`. In HexChat you can also click the **CWirc** userlist button; in
   mIRC and AdiIRC, use the **CWirc (morse code)** right-click menu item. The
   CWirc control panel opens.
3. Set the same **CW channel** as the people you want to talk to. 1000 is the
   usual calling channel.
4. Key in the panel's keying area: the left mouse button is the straight key
   or dit paddle, and the right button is the dah paddle.

`/CW` again closes the panel. `/CWLOCK` keeps CWirc on the current channel
while you chat elsewhere, and `/CWUNLOCK` undoes it. [MANUAL](MANUAL)
describes every setting.

### Keys and sounders

- **Serial port:** straight keys, paddles and sounders, wired as described in
  [MANUAL](MANUAL) and [schematics/](schematics). USB serial adapters work
  too.
- **USB key adapters** that show up as a mouse or keyboard, such as the HAM
  CWUSB (34bf:ff0b) or paddle adapters that send the Ctrl keys. See
  [README.usbkey](README.usbkey).

### Practice

- **cw_practice**, an extension in the control panel, sends practice text or
  random code groups (Koch order and Farnsworth spacing are options).
- **tools/cwirc_bot.py** is a practice bot. It answers on its CW channels and
  can send ARRL W1AW practice files. See [README.linux](README.linux).

## Documentation

| File | What's in it |
|---|---|
| [MANUAL](MANUAL) | the user manual: every control, keys, sounders, FAQ |
| [README.linux](README.linux) | building and installing on Linux, cw_practice, the practice bot and test tools |
| [README.windows](README.windows) | Windows: installing, building with MSVC, the mIRC/AdiIRC files |
| [README.usbkey](README.usbkey) | USB key adapters |
| [FRAME_FORMAT.md](FRAME_FORMAT.md) | how CWirc encodes morse in IRC messages |
| [Changelog](Changelog) | what changed in each version |
| [LISEZMOI](LISEZMOI) | the original French manual, for CWirc 2.0.0 |

## Building

- **Linux:** `make`, or CMake (`cmake -S . -B build && cmake --build build`).
  The CMake build also makes `tests/hostsim.c`, which stands in for HexChat
  to test the plugin without IRC.
- **Windows:** Visual Studio 2022 or its Build Tools, with CMake and Ninja.
  The installer needs Inno Setup 6. See [README.windows](README.windows).

GitHub Actions ([.github/workflows/build.yml](.github/workflows/build.yml))
builds both on every push. The Windows installer is kept with each run. A
`v<version>` tag also makes a release with the installer.

The sources are in `src/` (shared code), `src/posix/` (Linux), `src/win32/`
(Windows) and `src/mirc/` (the mIRC/AdiIRC adapter).

## History and credits

CWirc was written by Pierre-Philippe Coupard, F8EJF, for the X-Chat IRC client.
Version 2.0.0 came out in 2006. Version 2.1.0, by Steve Thielemann, KX4XD,
brings it to HexChat and current Linux (ALSA, PipeWire), and adds Windows,
mIRC and AdiIRC, USB key adapters, an installer and the practice tools. Its
wire format is unchanged, so 2.1.0 still talks to 2.0.0. The credits for
earlier contributors are in [MANUAL](MANUAL).

## License

CWirc is free software under the GNU General Public License. See
[COPYING](COPYING).
