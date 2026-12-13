# perform6.py - Jam 6.0 test takes. Each take is a script of what the hands do on the controller:
# which chord pad is held, where the knob and slider are, which move pads are tapped, when all pads
# are let go. Writes <name>.csv (for render2.py) and <name>.log (what the player decided).
#   python3 perform6.py [outdir]
import sys, os
from jam6 import Player

out = sys.argv[1] if len(sys.argv) > 1 else '.'
os.makedirs(out, exist_ok=True)

TAKES = {
    # neo-soul in Eb, holding pad 2 (F minor), a tour through the four corners of knob and slider
    'jam-6.0-neosoul-tour': dict(style='neosoul', key=3, bpm=82, seed=61, bars=120, script=[
        (0, 'pad', 2), (0, 'knob', 0.05), (0, 'slider', 0.08),      # straight and plain
        (16, 'slider', 0.92),                                          # straight, expressive hands
        (32, 'knob', 0.5), (32, 'slider', 0.5),                        # the middle
        (48, 'knob', 0.95), (48, 'slider', 0.15),                      # wild head, plain hands
        (64, 'knob', 0.95), (64, 'slider', 0.95),                      # wild and expressive
        (80, 'pad', 4), (80, 'knob', 0.3), (80, 'slider', 0.3), (80, 'slider~', 0),
        (80, 'knob~', 0), (104, 'knob', 0.75), (104, 'slider', 0.9),   # slow turn up of both
        (108, 'move', 'fill'), (112, 'pad', 2), (112, 'move', 'turn'),
        (119, 'release', 0)]),
    # soul-jazz in Bb, holding pad 5 (F7, the bluesy home), then pad 2 (C minor) and pad 1
    'jam-6.0-souljazz-tour': dict(style='souljazz', key=10, bpm=96, seed=62, bars=130, script=[
        (0, 'pad', 5), (0, 'knob', 0.08), (0, 'slider', 0.1),
        (16, 'slider', 0.9),
        (32, 'knob', 0.5), (32, 'slider', 0.5), (40, 'move', 'turn'),
        (48, 'knob', 0.95), (48, 'slider', 0.18),
        (64, 'pad', 2), (64, 'knob', 0.95), (64, 'slider', 0.92),
        (80, 'knob', 0.35), (80, 'slider', 0.35), (80, 'slider~', 0), (104, 'slider', 0.85),
        (96, 'pad', 1), (96, 'move', 'walk'), (104, 'move', 'surprise'), (112, 'knob', 0.7),
        (120, 'move', 'fill'), (129, 'release', 0)]),
    # ten minutes hands-off: neo-soul in Eb, pad 2 held, knob and slider in the middle
    'jam-6.0-neosoul-10min': dict(style='neosoul', key=3, bpm=82, seed=63, bars=206, script=[
        (0, 'pad', 2), (0, 'knob', 0.5), (0, 'slider', 0.55), (205, 'release', 0)]),
}

only = sys.argv[2:] if len(sys.argv) > 2 else list(TAKES)
for name in only:
    t = TAKES[name]
    p = Player(key=t['key'], style=t['style'], bpm=t['bpm'], seed=t['seed'])
    p.perform(t['script'], t['bars'])
    n, secs = p.write(os.path.join(out, name))
    print('%-26s %5d notes  %5.1f s  (%d:%02d)' % (name, n, secs, secs // 60, secs % 60))
