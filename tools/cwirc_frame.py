#!/usr/bin/env python3
"""Encode text or a QSO into CWirc frames, and decode CWirc frames back to text.

CWirc sends morse over IRC as ordinary text lines ("frames") holding key-down
and key-up durations in milliseconds. See FRAME_FORMAT.md for the format.

Examples
  # Text to frames at 20 WPM on CW channel 1000
  cwirc_frame.py encode --wpm 20 "CQ CQ DE W1AW K"

  # A QSO script, one "nick: text" line per over, as a timed IRC log
  cwirc_frame.py encode --qso qso.txt --wpm 18 --farnsworth 12 --timed

  # Decode frames (one per line, optionally "<nick> frame" log lines)
  cwirc_frame.py decode frames.txt

  # Round trip
  cwirc_frame.py encode "TEST DE K1ABC" | cwirc_frame.py decode
"""
import argparse
import re
import statistics
import sys

# ---------------------------------------------------------------------------
# Morse
# ---------------------------------------------------------------------------
MORSE = {
    'A': '.-', 'B': '-...', 'C': '-.-.', 'D': '-..', 'E': '.', 'F': '..-.',
    'G': '--.', 'H': '....', 'I': '..', 'J': '.---', 'K': '-.-', 'L': '.-..',
    'M': '--', 'N': '-.', 'O': '---', 'P': '.--.', 'Q': '--.-', 'R': '.-.',
    'S': '...', 'T': '-', 'U': '..-', 'V': '...-', 'W': '.--', 'X': '-..-',
    'Y': '-.--', 'Z': '--..',
    '0': '-----', '1': '.----', '2': '..---', '3': '...--', '4': '....-',
    '5': '.....', '6': '-....', '7': '--...', '8': '---..', '9': '----.',
    '.': '.-.-.-', ',': '--..--', '?': '..--..', '/': '-..-.', '=': '-...-',
    '+': '.-.-.', '-': '-....-', '(': '-.--.', ')': '-.--.-', "'": '.----.',
    ':': '---...', ';': '-.-.-.', '"': '.-..-.', '@': '.--.-.', '!': '-.-.--',
    '&': '.-...', '_': '..--.-', '$': '...-..-',
}
# Prosigns : decoded as <XX>. Where a prosign shares its code with a
# punctuation mark (<AR> is '+', <BT> is '='), the prosign wins on decode.
PROSIGNS = {'AR': '.-.-.', 'SK': '...-.-', 'BT': '-...-', 'KN': '-.--.',
            'AS': '.-...', 'SN': '...-.', 'BK': '-...-.-', 'CL': '-.-..-..'}
DECODE = {v: k for k, v in MORSE.items()}

# W1AW code practice text files mark prosigns with these characters (checked
# against the matching W1AW audio). The faster speeds end with a lone '<',
# which W1AW's audio does not key : it's an end-of-file marker, dropped.
W1AW_PROSIGNS = {'\x89': ' <BT> ', '\x83': ' <AS> ', '\x82': ' <AR> ',
                 '=': ' <BT> '}


def read_text_file(path):
    """Read a practice text file, including W1AW's : DOS line endings, a
    Ctrl-Z at the end, and prosigns as single bytes. Returns sendable text
    with prosigns as <XX>, paragraphs separated by blank lines."""
    with open(path, 'rb') as f:
        raw = f.read().decode('latin-1')
    raw = raw.replace('\r\n', '\n').replace('\r', '\n').replace('\x1a', '')
    for k, v in W1AW_PROSIGNS.items():
        raw = raw.replace(k, v)
    raw = re.sub(r'<(?![A-Za-z]{2,3}>)', ' ', raw)   # lone '<' : not sent
    return raw.upper()
DECODE.update({v: '<%s>' % k for k, v in PROSIGNS.items()})


def text_to_codes(text):
    """Split text into a list of words, each a list of dit/dah strings.
    <XX> sends XX as one run-together prosign. Unknown characters are
    skipped, with a warning."""
    words = []
    for raw in text.upper().split():
        codes = []
        for m in re.finditer(r'<([^>]*)>|(.)', raw):
            if m.group(1) is not None:
                code = ''.join(MORSE.get(c, '') for c in m.group(1))
            else:
                code = MORSE.get(m.group(2))
                if code is None:
                    print('warning: skipping %r' % m.group(2), file=sys.stderr)
                    continue
            if code:
                codes.append(code)
        if codes:
            words.append(codes)
    return words


# ---------------------------------------------------------------------------
# Timing
# ---------------------------------------------------------------------------
def unit_times(wpm, farnsworth=None):
    """Return (dit, char gap, word gap) in ms. Farnsworth spacing uses the
    ARRL formula : characters at wpm, gaps stretched for an overall speed of
    farnsworth wpm."""
    dit = 1200.0 / wpm
    if farnsworth and farnsworth < wpm:
        ta = (60.0 * wpm - 37.2 * farnsworth) / (farnsworth * wpm) * 1000.0
        return dit, 3 * ta / 19, 7 * ta / 19
    return dit, 3 * dit, 7 * dit


def keying(text, wpm, farnsworth=None):
    """Text -> list of (key_down, duration_ms) in float ms, with no leading
    or trailing silence."""
    dit, cgap, wgap = unit_times(wpm, farnsworth)
    out = []
    for wi, word in enumerate(text_to_codes(text)):
        if wi:
            out.append((False, wgap))
        for ci, code in enumerate(word):
            if ci:
                out.append((False, cgap))
            for ei, el in enumerate(code):
                if ei:
                    out.append((False, dit))
                out.append((True, 3 * dit if el == '-' else dit))
    return out


# ---------------------------------------------------------------------------
# Number encodings (identical to cwframe.c)
# ---------------------------------------------------------------------------
def enc_base(n):
    """Signed number -> 2 chars. Range -4418..4417 (clamped)."""
    n = max(-4418, min(4417, n)) + 4418
    return chr(33 + n // 94) + chr(33 + n % 94)


def dec_base(s, i):
    c1, c2 = ord(s[i]), ord(s[i + 1])
    if not (33 <= c1 <= 126 and 33 <= c2 <= 126):
        raise ValueError('bad character in base-format number')
    return (c1 - 33) * 94 + (c2 - 33) - 4418, i + 2


def enc_ext(n):
    """Signed number -> 1 char (-46..46), 2 chars (two events summing to n,
    for -92..92), or '~' + 2 base-format chars."""
    if -46 <= n <= 46:
        return chr(33 + n + 46)
    if -92 <= n <= 92:
        return ('!' + chr(33 + n + 92)) if n < 0 else ('}' + chr(33 + n))
    return '~' + enc_base(n)


def dec_ext(s, i):
    c = ord(s[i])
    if not 33 <= c <= 126:
        raise ValueError('bad character in extended-format number')
    if s[i] == '~':
        return dec_base(s, i + 1)
    return c - 33 - 46, i + 1


def rot46(s):
    """CWirc's callsign/grid scrambling. Its own inverse. Alphabet is '!'..'}'
    without ',' (92 characters); anything else is dropped."""
    alpha = [chr(c) for c in range(33, 126) if chr(c) != ',']
    pos = {c: k for k, c in enumerate(alpha)}
    return ''.join(alpha[(pos[c] + 46) % 92] for c in s if c in pos)


# ---------------------------------------------------------------------------
# Frames
# ---------------------------------------------------------------------------
FRAME_MS = 2000   # XMIT_BUF_DELAY : each frame covers this much time


def encode_frame(events, channel, callsign=None, grid=None, fmt='auto'):
    """events : list of signed ints (ms; >0 key down, <0 key up)."""
    base = ''.join(enc_base(e) for e in events)
    ext = ''.join(enc_ext(e) for e in events)
    if fmt == 'auto':      # CWirc picks whichever is shorter
        fmt = 'cx' if len(ext) < len(base) else 'cw'
    head = ''
    if callsign:
        head += 'de=' + rot46(callsign) + ','
    if grid:
        head += 'at=' + rot46(grid) + ','
    return head + fmt + '=' + enc_base(channel) + (ext if fmt == 'cx' else base)


def to_frames(keyed, channel=1000, callsign=None, grid=None, fmt='auto',
              frame_ms=FRAME_MS):
    """Cut a keying sequence into frames the way CWirc's I/O loop does.

    A frame window opens at the first key-down and lasts frame_ms. Every
    key change inside it closes an event; at the window's end the current
    event is closed artificially (so a long tone or gap is split across two
    frames). Windows keep following each other until one holds nothing but
    a single silence; then transmission stops until the next key-down.

    Returns a list of (start_ms, frame) : start_ms is when the window opened,
    so the frame is sent at start_ms + frame_ms."""
    # Absolute integer-ms edges, rounded from cumulative float time so the
    # rounding never drifts. The key stays up after the last element, which
    # closes the last window and then stops transmission.
    t, edges = 0.0, []
    for down, dur in list(keyed) + [(False, 2 * frame_ms)]:
        edges.append((round(t), round(t + dur), down))
        t += dur

    frames, i, n = [], 0, len(edges)
    while True:
        while i < n and not edges[i][2]:       # wait for a key-down
            i += 1
        if i >= n:
            return frames
        win = edges[i][0]
        while True:
            end = win + frame_ms
            evts = []
            while i < n and edges[i][0] < end:
                s, e, down = edges[i]
                s, e2 = max(s, win), min(e, end)
                if e2 > s:
                    evts.append((e2 - s) * (1 if down else -1))
                if e > end:                    # continues in the next window
                    break
                i += 1
            if not evts or (len(evts) == 1 and evts[0] < 0):
                break                          # transmission stops
            frames.append((win, encode_frame(evts, channel, callsign, grid,
                                             fmt)))
            win = end


FRAME_RE = re.compile(r'^(?:de=([^,]*),)?(?:at=([^,]*),)?(c[wx])=(\S+)$')


def parse_frame(frame):
    """frame -> dict(callsign, grid, channel, events). Raises ValueError if
    it isn't a frame CWirc would accept."""
    m = FRAME_RE.match(frame.strip())
    if not m:
        raise ValueError('not a CWirc frame')
    de, at, fmt, body = m.groups()
    if fmt == 'cw' and (len(body) < 4 or len(body) % 2):
        raise ValueError('bad cw= frame length')
    if fmt == 'cx' and len(body) < 3:
        raise ValueError('bad cx= frame length')
    channel, i = dec_base(body, 0)
    events = []
    while i < len(body):
        v, i = (dec_base if fmt == 'cw' else dec_ext)(body, i)
        if v == 0 or abs(v) >= FRAME_MS * 1.5:
            raise ValueError('suspicious delay %d' % v)
        events.append(v)
    if sum(abs(v) for v in events) >= FRAME_MS * 1.5:
        raise ValueError('suspicious sum of delays')
    return {'callsign': rot46(de) if de else None,
            'grid': rot46(at) if at else None,
            'format': fmt, 'channel': channel, 'events': events}


# ---------------------------------------------------------------------------
# CW decoding from timings
# ---------------------------------------------------------------------------
def merge(events):
    """Join consecutive events with the same key state (frame splits and
    the 2-character extended encoding both produce these)."""
    out = []
    events = list(events)
    for e in events:
        if out and (out[-1] > 0) == (e > 0):
            out[-1] += e
        else:
            out.append(e)
    return out


def two_clusters(values):
    """1-D k-means with k=2. Returns (low mean, high mean)."""
    lo, hi = min(values), max(values)
    for _ in range(25):
        mid = (lo + hi) / 2
        a = [v for v in values if v <= mid] or [lo]
        b = [v for v in values if v > mid] or [hi]
        lo, hi = statistics.mean(a), statistics.mean(b)
    return lo, hi


def analyze(events, wpm=None):
    """Work out the sender's timing from all their events. Returns
    (dit, char gap threshold, word gap threshold) in ms."""
    # Split into transmissions, and drop each one's trailing silence : that
    # is just padding to the end of the last 2 s frame, not a real gap.
    ev, seg = [], []
    for e in list(events) + [None]:
        if e is None:
            seg = merge(seg)
            while seg and seg[-1] < 0:
                seg.pop()
            ev += seg
            ev.append(0)            # keeps segments from merging together
            seg = []
        else:
            seg.append(e)
    ev = [e for e in ev if e]
    marks = [e for e in ev if e > 0]
    if wpm:
        dit = 1200.0 / wpm
    elif not marks:
        return None
    else:
        lo, hi = two_clusters(marks)
        # Dits and dahs are 1:3. If everything is the same length, there's
        # only one kind of element : call them dits.
        dit = (lo + hi / 3) / 2 if hi >= 2 * lo else statistics.median(marks)

    # Gaps longer than 2 dits separate characters or words. Character gaps
    # and word gaps are 3:7 whether or not Farnsworth spacing is used.
    gaps = [-e for e in ev if e < 0 and -e >= 2 * dit]
    if not gaps:
        return dit, 2 * dit, 5 * dit
    lo, hi = two_clusters(gaps)
    if hi >= 1.6 * lo:
        word_thr = (lo + hi) / 2
    else:
        # Only one kind of gap. About 7 dits is a normal word gap (text of
        # one-letter words). Anything else : character gaps, normal (3 dits)
        # or stretched by Farnsworth spacing, whose word gaps can exceed 2 s
        # and never be sent. One-letter words with heavy Farnsworth spacing
        # remain ambiguous.
        g = statistics.median(gaps)
        word_thr = 5 * dit if 5.5 * dit <= g <= 8.5 * dit else g * 5 / 3
    return dit, 2 * dit, word_thr


def decode_events(events, wpm=None, params=None):
    """Signed ms events -> (text, estimated wpm). None in events marks a
    break (CWirc stopped transmitting : the gap length is unknown)."""
    params = params or analyze(events, wpm)
    if not params:
        return '', None
    dit, char_thr, word_thr = params

    out, sym = [], ''

    def flush():
        nonlocal sym
        if sym:
            out.append(DECODE.get(sym, '[%s]' % sym))
            sym = ''

    # Merge runs of same-state events, keeping None breaks
    seq = []
    for e in events:
        if e is None:
            seq.append(None)
        elif seq and seq[-1] is not None and (seq[-1] > 0) == (e > 0):
            seq[-1] += e
        else:
            seq.append(e)

    for e in seq:
        if e is None or -e >= word_thr:
            flush()
            if out and out[-1] != ' ':
                out.append(' ')
        elif e > 0:
            sym += '.' if e < 2 * dit else '-'
        elif -e >= char_thr:
            flush()
    flush()
    return ''.join(out).strip(), 1200.0 / dit


# ---------------------------------------------------------------------------
# Command line
# ---------------------------------------------------------------------------
def read_qso(path):
    """'nick: text' per line (blank lines and #comments ignored)."""
    overs = []
    with (sys.stdin if path == '-' else open(path)) as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith('#'):
                continue
            nick, sep, text = line.partition(':')
            if not sep:
                sys.exit('qso line without "nick:" : %r' % line)
            overs.append((nick.strip(), text.strip()))
    return overs


def cmd_encode(a):
    wpm = a.wpm if a.wpm else a.baud * 1.2
    fmt = {'auto': 'auto', 'base': 'cw', 'ext': 'cx'}[a.format]
    if a.qso:
        overs = read_qso(a.qso)
    else:
        text = ' '.join(a.text) if a.text else sys.stdin.read()
        overs = [(a.nick, text)]

    t0 = 0.0
    for nick, text in overs:
        frames = to_frames(keying(text, wpm, a.farnsworth), a.channel,
                           a.callsign, a.grid, fmt, a.frame_ms)
        for start, frame in frames:
            send_at = (t0 + start + a.frame_ms) / 1000.0
            if a.timed:
                print('%8.3f <%s> %s' % (send_at, nick, frame))
            elif a.qso:
                print('<%s> %s' % (nick, frame))
            else:
                print(frame)
        if frames:
            t0 += frames[-1][0] + a.frame_ms + a.turn_gap * 1000
    if a.verbose:
        dit, cg, wg = unit_times(wpm, a.farnsworth)
        print('# %.1f wpm : dit %.1f ms, char gap %.1f ms, word gap %.1f ms'
              % (wpm, dit, cg, wg), file=sys.stderr)


LOG_RE = re.compile(r'^\s*(?:\[?([\d:.]+)\]?\s+)?(?:<([^>]+)>\s+)?(\S+)\s*$')


def parse_time(stamp):
    """'12.345' seconds, or 'HH:MM:SS' / 'MM:SS' clock times -> seconds."""
    if stamp is None:
        return None
    try:
        parts = [float(x) for x in stamp.split(':')]
    except ValueError:
        return None
    t = 0.0
    for x in parts:
        t = t * 60 + x
    return t


def cmd_decode(a):
    # Each (sender, channel) stream is cut into transmissions : CWirc sends a
    # frame every 2 s while keying, and stops when a 2 s window is silent.
    # A longer pause between frames means the gap wasn't transmitted.
    streams = {}        # (who, channel) -> {'events': [...], 'last': t}
    transcript = []     # [(who, channel, [events])] in order of first frame
    with (sys.stdin if a.file == '-' else open(a.file)) as f:
        for line in f:
            if line.lstrip().startswith('#'):
                continue
            m = LOG_RE.match(line)
            if not m:
                continue
            stamp, nick, frame = m.groups()
            try:
                fr = parse_frame(frame)
            except ValueError as e:
                if a.verbose:
                    print('skip (%s): %s' % (e, line.strip()), file=sys.stderr)
                continue
            t = parse_time(stamp)
            who = fr['callsign'] or nick or '?'
            key = (who, fr['channel'])
            st = streams.setdefault(key, {'events': [], 'last': None})
            new = not transcript or transcript[-1][:2] != key
            if (t is not None and st['last'] is not None and
                    t - st['last'] > 1.25 * FRAME_MS / 1000.0):
                new = True
            if new:
                transcript.append((who, fr['channel'], []))
                if st['events']:
                    st['events'].append(None)
            st['last'] = t
            transcript[-1][2].extend(fr['events'])
            st['events'].extend(fr['events'])
            if a.verbose:
                print('%s ch%d %s %s' % (who, fr['channel'], fr['format'],
                                         fr['events']), file=sys.stderr)

    params = {k: analyze(v['events'], a.wpm) for k, v in streams.items()}
    if a.by_sender:
        for (who, ch), st in streams.items():
            text, wpm = decode_events(st['events'], params=params[(who, ch)])
            print('%s (channel %d, ~%.0f wpm): %s' % (who, ch, wpm or 0, text))
        return
    for who, ch, ev in transcript:
        text, wpm = decode_events(ev, params=params[(who, ch)])
        if text:
            print('<%s> %s' % (who, text))
    if a.verbose:
        for (who, ch), p in params.items():
            if p:
                print('# %s ch%d : ~%.0f wpm' % (who, ch, 1200.0 / p[0]),
                      file=sys.stderr)


def main():
    p = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest='cmd', required=True)

    e = sub.add_parser('encode', help='text or QSO -> CWirc frames')
    e.add_argument('text', nargs='*', help='text to send (default: stdin)')
    sp = e.add_mutually_exclusive_group()
    sp.add_argument('--wpm', type=float, help='character speed (default 20)')
    sp.add_argument('--baud', type=float,
                    help='speed in dits per second (wpm = 1.2 x baud)')
    e.add_argument('--farnsworth', type=float, metavar='WPM',
                   help='overall speed with Farnsworth spacing')
    e.add_argument('--channel', type=int, default=1000,
                   help='CW channel, 0-3999 (default 1000)')
    e.add_argument('--callsign', help='send callsign (de=) with each frame')
    e.add_argument('--grid', help='send grid square (at=) with each frame')
    e.add_argument('--format', choices=['auto', 'base', 'ext'],
                   default='auto', help='event encoding (default: shorter)')
    e.add_argument('--qso', metavar='FILE',
                   help='"nick: text" lines, one per over; - for stdin')
    e.add_argument('--nick', default='me', help='nick for --timed output')
    e.add_argument('--turn-gap', type=float, default=3.0, metavar='S',
                   help='seconds between overs in a QSO (default 3)')
    e.add_argument('--timed', action='store_true',
                   help='prefix each frame with its send time in seconds')
    e.add_argument('--frame-ms', type=int, default=FRAME_MS,
                   help=argparse.SUPPRESS)
    e.add_argument('-v', '--verbose', action='store_true')

    d = sub.add_parser('decode', help='CWirc frames -> text')
    d.add_argument('file', nargs='?', default='-',
                   help='frames, one per line, or "<nick> frame" log lines')
    d.add_argument('--wpm', type=float,
                   help='known speed (default: estimate from timing)')
    d.add_argument('--by-sender', action='store_true',
                   help='one line per sender instead of a transcript')
    d.add_argument('-v', '--verbose', action='store_true',
                   help='show each frame decoded')

    a = p.parse_args()
    if a.cmd == 'encode':
        if not a.wpm and not a.baud:
            a.wpm = 20.0
        wpm = a.wpm or a.baud * 1.2
        if a.farnsworth and a.farnsworth >= wpm:
            print('warning: --farnsworth is the overall speed and must be lower '
                  'than the character speed (%g wpm); ignoring it. For '
                  'characters at %g wpm and %g wpm overall, use --wpm %g '
                  '--farnsworth %g' % (wpm, a.farnsworth, wpm, a.farnsworth,
                                       wpm), file=sys.stderr)
            a.farnsworth = None
        if not 0 <= a.channel <= 3999:
            p.error('channel must be 0-3999')
        cmd_encode(a)
    else:
        cmd_decode(a)


if __name__ == '__main__':
    main()
