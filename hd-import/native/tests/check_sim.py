#!/usr/bin/env python3
"""The radio's scan and watch through hdz_sim (a recording played back as a tunable adapter, real time).
usage: check_sim.py HDZ_SIM"""
import json, os, select, subprocess, sys, tempfile, time

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
REC = os.path.join(ROOT, 'spike', 'rec')
FRAME = 960 * 720 * 4


def run(sim, rec, args, seconds, **more_env):
    env = dict(os.environ, HDZ_SIM_FILE=os.path.join(REC, rec), **dict({'HDZ_SIM_CENTRE': '5660e6'}, **more_env))
    p = subprocess.Popen([sim] + args, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    out = bytearray()
    t_first = t_last = None  # when the first and the last whole frame had arrived (start-up time does not count)
    t_end = time.time() + seconds
    fd = p.stdout.fileno()
    while time.time() < t_end:  # drain the pipe as fast as it fills (960 x 720 x 4 x 60 = 166 MB/s)
        chunk = os.read(fd, 1 << 24) if select.select([fd], [], [], 0.05)[0] else b''
        if chunk:
            out += chunk
            if len(out) >= FRAME:
                t_last = time.time()
                if t_first is None:
                    t_first = t_last
    p.terminate()
    rest, err = p.communicate(timeout=10)
    out += rest or b''
    lines = [l for l in err.decode(errors='replace').splitlines() if l.startswith('{')]
    if not lines:
        sys.exit('FAIL %s %s: no status line\n%s' % (rec, args, err.decode(errors='replace')[-2000:]))
    rate = (len(out) // FRAME - 1) / (t_last - t_first) if t_first and t_last > t_first else 0
    return json.loads(lines[-1]), bytes(out), rate


def check(cond, what, st):
    if not cond:
        sys.exit('FAIL %s\n%s' % (what, json.dumps(st, indent=1)))
    print('ok  ', what)


def main():
    sim = sys.argv[1]
    st, _, _ = run(sim, 'r1-g12.cs16', ['--scan'], 12)
    check([c['name'] for c in st['channels']] == ['R1'], 'r1-g12 scan lists R1 only', st)
    check(st['mode'] == 'watch' and st['watch_hz'] == 5658e6, 'and watches it', st)
    v = st['video']
    check(v['locked'] and v['fps'] >= 50, 'locked, %.0f fps' % v['fps'], st)
    check(st.get('fe_dropped') == 0 and st.get('eq_dropped') == 0 and st['decode_dropped'] == 0 and st['dropped'] == 0,
          'nothing dropped (front end %s, equalizer %s, decode %d, usb %d)'
          % (st.get('fe_dropped'), st.get('eq_dropped'), st['decode_dropped'], st['dropped']), st)

    st, _, _ = run(sim, 'off-r1.cs16', ['--scan'], 6)
    check(st['channels'] == [] and st['mode'] == 'idle', 'off-r1 (VTX off) scan: nothing listed, idle', st)

    st, out, rate = run(sim, 'r1-g12.cs16', ['--watch', '5658', '--frames'], 6)
    check(len(out) % FRAME == 0 and len(out) // FRAME >= 100 and rate >= 50,
          'watch R1: %d whole frames, %.1f a second once they come' % (len(out) // FRAME, rate), st)

    # the stream jams 3 s in (as on a Quest 3S): the radio reopens the adapter at the first failed restart
    st, out, _ = run(sim, 'r1-g12.cs16', ['--watch', '5658', '--frames'], 10, HDZ_SIM_JAM_S='3')
    v = st['video']
    check(st['reopens'] == 1 and st['rx_state'] == 'streaming' and v['locked'] and v['fps'] >= 50,
          'jam at 3 s: 1 reopen (%s), streaming and locked again, %.0f fps, %d frames'
          % (st['reopens'], v['fps'], len(out) // FRAME), st)

    # a bad spell: the five opens after the jam jam at once too. The radio must not stop (it once did after three
    # reopens without a bank, and only a replug brought the picture back) but go on, slower, until a stream holds
    st, out, _ = run(sim, 'r1-g12.cs16', ['--watch', '5658', '--frames'], 34, HDZ_SIM_JAM_S='2', HDZ_SIM_JAM_OPENS='5')
    v = st['video']
    check(st['reopens'] == 6 and st['rx_state'] == 'streaming' and v['locked'] and v['fps'] >= 50,
          'jam at 2 s, then 5 opens that jam: 6 reopens (%s), streaming and locked again, %.0f fps'
          % (st['reopens'], v['fps']), st)

    # the data link through the radio's threads: a VTX on a drone (weak: the picture is broken), Betaflight's OSD
    st, _, _ = run(sim, 'osd-kepyur-g33-4s.cs16', ['--watch', '5658'], 8)
    k = st['link']
    check(k['fc'] == 'BTFL' and (k['cols'], k['rows']) == (50, 18) and k['packets'] >= 500,
          'drone recording: FC %s, OSD %d x %d, %d packets (%d bad)' % (k['fc'], k['cols'], k['rows'], k['packets'], k['bad']), st)

    # two antennas: the simulator plays REC-b.cs16 beside REC.cs16 as the adapter's second path
    two = 'ab-r2-bench-g30'  # R2, still, 3 m with things in between: antenna A alone decodes nothing
    if all(os.path.exists(os.path.join(REC, two + e)) for e in ('.cs16', '-b.cs16')):
        with tempfile.TemporaryDirectory() as tmp:
            pre = os.path.join(tmp, 'rec')
            st, _, _ = run(sim, two + '.cs16', ['--watch', '5695', '--antennas', '2', '--record', '1', pre], 8, HDZ_SIM_CENTRE='5695e6')
            size = [os.path.getsize(pre + e) if os.path.exists(pre + e) else -1 for e in ('.cs16', '-b.cs16')]
            meta = json.load(open(pre + '.json')) if os.path.exists(pre + '.json') else {}
        v = st['video']
        # (the 3 s the simulator loops has a seam, and the start is not counted out: 60 a second would be 480)
        check(st.get('antennas') == 2 and v['frames'] >= 360 and st.get('fe_dropped') == 0 and st['dropped'] == 0,
              'two antennas on R2: %d frames in 8 s, evm %.1f dB, front end dropped %s, usb %d'
              % (v['frames'], v['evm_db'], st.get('fe_dropped'), st['dropped']), st)
        check(size[0] == size[1] == 4 * meta.get('samples', 0) > 0 and meta.get('antennas') == 2,
              'recorded both antennas: %s bytes, json %s' % (size, meta), st)
        st, _, _ = run(sim, two + '.cs16', ['--watch', '5695', '--antennas', '1'], 8, HDZ_SIM_CENTRE='5695e6')
        check(st.get('antennas') == 1 and st['video']['frames'] < 60,
              'the same with one antenna: %d frames' % st['video']['frames'], st)
    else:
        print('skip two antennas: no', two)
    # an adapter (here: a recording) with one path, asked for two: one antenna, as ever
    st, _, _ = run(sim, 'r1-g12.cs16', ['--watch', '5658', '--antennas', '2'], 6)
    v = st['video']
    check(st.get('antennas') == 1 and v['locked'] and v['fps'] >= 50,
          'two antennas asked of an adapter with one path: antennas %s, locked, %.0f fps' % (st.get('antennas'), v['fps']), st)


if __name__ == '__main__':
    main()
