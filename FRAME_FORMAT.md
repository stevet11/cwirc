# The CWirc frame format

CWirc doesn't send letters. It sends the **timing of the key**: how many
milliseconds it was down, then up, then down... Receivers replay that timing
as sound, so the operator's own fist (speed, weight, rhythm) comes through.
Nothing is decoded on the way: a CWirc user who keys badly is heard keying
badly.

This document describes CWirc 2.0.0's wire format, from `cwframe.c`,
`io.c` and `plugin.c`. `tools/cwirc_frame.py` implements it; its encoder
was checked byte-for-byte against CWirc's C encoder on 3,000 random frames.

## 1. Transport

A frame is one ordinary IRC message, sent with `/MSG <target> <frame>`:

    PRIVMSG #morse :cw=Z]QwOCP]OCQwOCP]N)QwOCQwOCP]OCQwK{

- The target is the channel (or nick) of the chat window CWirc is focused on,
  or the one it is locked to with `/CWLOCK`.
- If the target is a nick with an open DCC CHAT, the frame goes over DCC.
- Receivers accept frames from channel messages, private messages and
  notices, and **always** hide them from the chat window, even with the
  plugin disabled. Users without CWirc see the raw frames.
- A receiver only plays frames arriving in the window it is focused on (or
  locked to), and only for its own CW channel (see below).

## 2. Frame syntax

    frame    = [ "de=" rot46(callsign) "," ] [ "at=" rot46(grid) "," ]
               ( "cw=" channel { base-number }
               | "cx=" channel { ext-number } )
    channel  = base-number                  ; 0 .. 3999

| Part | Meaning |
|---|---|
| `de=...,` | Optional. The sender's callsign, scrambled with ROT46 (§4). Shown instead of the IRC nick. |
| `at=...,` | Optional. The sender's Maidenhead grid square (4 or 6 characters), ROT46-scrambled. Used for signal strength simulation. |
| `cw=` | Events follow in **base format** (2 characters each). |
| `cx=` | Events follow in **extended format** (1 or 3 characters each). |
| channel | The CW channel, always 2 base-format characters. Think of it as the frequency; 1000 is the usual calling channel. |
| events | Signed durations in ms: **positive = key down** (tone), **negative = key up** (silence). |

The sender encodes the events both ways and sends whichever is shorter.

## 3. Number encodings

All characters are printable ASCII, `!` (33) to `~` (126): 94 symbols.

### Base format: 2 characters, -4418 .. 4417

    value = (c1 - 33) * 94 + (c2 - 33) - 4418

    encode: n += 4418;  c1 = 33 + n / 94;  c2 = 33 + n % 94

### Extended format: 1 or 3 characters

| First character | Value |
|---|---|
| `!` .. `}` (33-125) | `c - 33 - 46`, i.e. -46 .. 46 |
| `~` (126) | The next 2 characters are a base-format number |

When encoding, values from 47 to 92 (and -47 to -92) are sent as **two
single-character events** that add up to the value: `}` (+46) followed by
the rest, or `!` (-46) followed by the rest. The receiver plays them back to
back with the same key state, which sounds the same. A decoder should merge
consecutive same-sign events.

## 4. ROT46 (callsign and grid)

The alphabet is `!` .. `}` without `,` (92 characters). Each character is
shifted 46 places in that alphabet; characters outside it are dropped.
Since 46 is half of 92, the same operation scrambles and unscrambles.
It isn't encryption: it just keeps the frames from looking like readable text.

    F8EJF  ->  tfsxt        JN18du  ->  x|_f6G

## 5. Timing: how a keying session becomes frames

CWirc buffers keying in **2-second windows** (`XMIT_BUF_DELAY` = 2000 ms):

1. When the key goes down and nothing is being sent, a window opens.
2. Every key change during the window closes an event (its duration in ms,
   with rounding drift carried over so durations don't creep).
3. At the end of the window, the current event is closed artificially, the
   frame is sent, and the next window opens immediately. So **every frame
   covers exactly 2000 ms**, and a tone or gap that crosses the boundary is
   split between two frames (e.g. a 180 ms dah becomes `+80` then `+100`).
4. If a window contains no events, or only one silence, nothing is sent
   and transmission stops until the key goes down again.

As a result:

- While someone sends, one frame goes out every 2 s, so there is always at
  least 2 s of latency.
- **Silences longer than about 2 s are never transmitted.** The receiver
  only sees that frames stopped arriving. This affects long pauses between
  overs, and word gaps when Farnsworth spacing is very wide (5 WPM overall,
  for example).
- The last frame of a transmission ends with silence padding it to 2000 ms.

## 6. What receivers accept

A receiver drops a frame unless all of these hold:

- the syntax above, with a `,` after any `de=`/`at=` value;
- a valid 4- or 6-character grid square, if present;
- `cw=`: at least 4 characters after the header, and an even number;
  `cx=`: at least 3 characters;
- only characters `!` .. `~` after the header;
- no event of 0 ms or 3000 ms or more, and all events adding up to
  less than 3000 ms (1.5 × the window).

It then keeps the frame only if the channel matches its own CW channel. A
new sender's events are buffered for the "receive buffering" delay (1000 ms
by default) before playback starts, to ride out IRC lag. At most 10 senders
are played at once. Each sender is identified by the decoded `de=` callsign
if present, otherwise by IRC nick.

## 7. Worked example

"CQ" at 20 WPM (dit 60 ms, dah 180 ms) on channel 1000 starts:

    cw=Z]QwOCP]OCQwOC...

| Characters | Calculation | Value | Meaning |
|---|---|---|---|
| `cw=` | | | base format |
| `Z]` | (90-33)·94 + (93-33) - 4418 | 1000 | channel 1000 |
| `Qw` | (81-33)·94 + (119-33) - 4418 | +180 | dah |
| `OC` | (79-33)·94 + (67-33) - 4418 | -60 | element gap |
| `P]` | (80-33)·94 + (93-33) - 4418 | +60 | dit |
| `OC` | | -60 | element gap |
| `Qw` | | +180 | dah... (C = `-.-.`) |

The same idea in extended format, at 30 WPM (dit 40 ms) with a callsign
and grid:

    de=tfsxt,at=x|_f6G,cx=Z]~Q;'~Q;'w'w'w...

`~Q;` = +120 (dah), `'` = 39-33-46 = -40 (gap), `w` = 119-33-46 = +40 (dit).

## 8. Speeds

Standard timing uses the word PARIS (50 dit-units): at *W* WPM a dit lasts
1200 / *W* ms. A dah is 3 dits, the gap inside a character 1 dit, between
characters 3 dits, between words 7 dits. Speed in baud (dits per second)
converts as WPM = 1.2 × baud.

**Farnsworth spacing** sends characters at the full speed but stretches the
gaps so the overall speed is lower (ARRL formula, character speed *c*,
overall speed *s*):

    ta = (60c - 37.2s) / (s·c)  seconds of total gap time per word
    character gap = 3·ta / 19        word gap = 7·ta / 19

## 9. CTCP

A user can ask `CTCP <nick> CWIRC`. If the receiver allows it, it replies
with a NOTICE such as:

    CWIRC CWirc version 2.0.0 (user callsign "F8EJF", grid location "JN18du", currently on channel 1000)

## 10. Tools

`tools/cwirc_frame.py` (Python 3, no extra modules):

    # text -> frames
    cwirc_frame.py encode --wpm 20 "CQ CQ DE W1AW K"
    cwirc_frame.py encode --wpm 18 --farnsworth 10 --channel 1100 \
        --callsign W1AW --grid FN31 "CQ CQ DE W1AW K"
    cwirc_frame.py encode --baud 20 "TEST"

    # a QSO script ("nick: text" per over), as a timed log
    cwirc_frame.py encode --qso tools/example_qso.txt --wpm 22 --timed

    # frames or IRC log lines -> text (timing estimated automatically)
    cwirc_frame.py decode frames.log
    cwirc_frame.py decode --by-sender -v frames.log

The decoder reads plain frames, or log lines like `12.345 <nick> frame` or
`[HH:MM:SS] <nick> frame`. With timestamps it can tell when transmission
stopped (§5) and splits the transcript there. Without them, gaps that weren't
transmitted are lost, and the characters on either side run together.

Known limit: text made only of one-letter words, sent with Farnsworth
spacing, has just one kind of gap, so character and word gaps can't be
told apart.
