#!/usr/bin/env python3
"""The radio's scan and watch through hdz_sim (a recording played back as a tunable adapter, real time).
usage: check_sim.py HDZ_SIM"""
import json, os, subprocess, sys, time

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
REC = os.path.join(ROOT, 'spike', 'rec')
FRAME = 960 * 720 * 4


def run(sim, rec, args, seconds):
    env = dict(os.environ, HDZ_SIM_FILE=os.path.join(REC, rec), HDZ_SIM_CENTRE='5660e6')
    p = subprocess.Popen([sim] + args, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    out = bytearray()
    t_end = time.time() + seconds
    os.set_blocking(p.stdout.fileno(), False)
    while time.time() < t_end:
        chunk = p.stdout.read(1 << 20)
        if chunk:
            out += chunk
        else:
            time.sleep(0.02)
    p.terminate()
    rest, err = p.communicate(timeout=10)
    out += rest or b''
    lines = [l for l in err.decode(errors='replace').splitlines() if l.startswith('{')]
    if not lines:
        sys.exit('FAIL %s %s: no status line\n%s' % (rec, args, err.decode(errors='replace')[-2000:]))
    return json.loads(lines[-1]), bytes(out)


def check(cond, what, st):
    if not cond:
        sys.exit('FAIL %s\n%s' % (what, json.dumps(st, indent=1)))
    print('ok  ', what)


def main():
    sim = sys.argv[1]
    st, _ = run(sim, 'r1-g12.cs16', ['--scan'], 12)
    check([c['name'] for c in st['channels']] == ['R1'], 'r1-g12 scan lists R1 only', st)
    check(st['mode'] == 'watch' and st['watch_hz'] == 5658e6, 'and watches it', st)
    v = st['video']
    check(v['locked'] and v['fps'] >= 50, 'locked, %.0f fps' % v['fps'], st)
    check(st.get('fe_dropped') == 0 and st['decode_dropped'] == 0 and st['dropped'] == 0,
          'nothing dropped (front end %s, decode %d, usb %d)' % (st.get('fe_dropped'), st['decode_dropped'], st['dropped']), st)

    st, _ = run(sim, 'off-r1.cs16', ['--scan'], 6)
    check(st['channels'] == [] and st['mode'] == 'idle', 'off-r1 (VTX off) scan: nothing listed, idle', st)

    st, out = run(sim, 'r1-g12.cs16', ['--watch', '5658', '--frames'], 6)
    check(len(out) % FRAME == 0 and len(out) // FRAME >= 200, 'watch R1: %d whole frames' % (len(out) // FRAME), st)


if __name__ == '__main__':
    main()
