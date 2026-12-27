"""Compare the keying hostsim did (KEYED line) with what CWirc sent (TX frames).

(c) Steve Thielemann KX4XD - 2026. GNU GPL : see COPYING.

Usage: cwirc_hostsim cwirc.dll --timing post|input > out.txt
       python3 tests/keytiming.py out.txt
"""
import sys, statistics
sys.path.insert(0, __import__('os').path.join(__import__('os').path.dirname(__file__), '..', 'tools'))
from cwirc_frame import parse_frame, merge

keyed, tx = [], []
for line in open(sys.argv[1], errors='replace'):
    if line.startswith('KEYED'):
        keyed = [float(v) for v in line.split()[1:]]
    elif line.startswith('TX '):
        tx += parse_frame(line[3:].strip())['events']

def trim(ev):
    ev = merge(ev)
    while ev and ev[0] < 0: ev.pop(0)
    while ev and ev[-1] < 0: ev.pop()
    return ev

k, t = trim(keyed), trim(tx)
print('clicked %d elements, CWirc sent %d' % ((len(k)+1)//2, (len(t)+1)//2))
if len(k) != len(t):
    print('MISMATCH in the number of events: presses were lost or split')
    print('clicked:', [round(v) for v in k[:30]])
    print('sent   :', t[:30])
    sys.exit(1)
errs_d = [abs(b) - abs(a) for a, b in zip(k, t) if a > 0]
errs_u = [abs(b) - abs(a) for a, b in zip(k, t) if a < 0]
for name, e in (('key down', errs_d), ('key up', errs_u)):
    print('%-8s error (sent - clicked): mean %+.1f ms, stdev %.1f, worst %+.1f / %+.1f ms'
          % (name, statistics.mean(e), statistics.pstdev(e), min(e), max(e)))
print('first elements, clicked -> sent (ms):')
print('  ' + '  '.join('%+.0f>%+d' % (a, b) for a, b in list(zip(k, t))[:16]))
