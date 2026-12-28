"""White dragon. The paws use the kitten's gait and anchors; each wing folds at its wrist."""
from math import sin, pi

import numpy as np
from scipy.interpolate import CubicSpline
from scipy.spatial.transform import Rotation

import cat
from choreography import arc, ease
from sculpt import FLAT, TAU, Sculpt, chain, ramp

WHITE = 'fffcff'
LILAC = 'c09be9'
PLUM = '512e68'
TAIL = [(0, 525, -186, 108), (62, 551, -288, 94), (158, 564, -331, 72),
        (236, 538, -341, 57), (294, 487, -324, 44), (314, 432, -304, 30),
        (323, 391, -275, 16), (316, 364, -250, 1)]


def face(m):
    # The face markings follow the head surface, including in profile.
    def depth(x, y):
        return 205 + 165 * np.sqrt(np.maximum(0, 1 - (x/232)**2 - ((y-343)/196)**2))

    def porcelain(p, t):
        return ramp(p[..., 1], (352, WHITE), (540, 'e5d6fc'))

    m.orb((0, 343, 205), (232, 196, 165), porcelain, FLAT, 'Head', seg=80, rings=46)
    theta = np.arange(48)*TAU/48
    r = np.linspace(.001, 1, 12)[:, None]

    def patch(x, y, colour, bone='Head', lift=2):
        m.grid(np.stack([x, y, depth(x, y)+lift], -1), colour, FLAT, bone)

    def oval(x, y, rx, ry, colour, bone='Head', lift=2):
        patch(x+rx*r*np.cos(theta), y+ry*r*np.sin(theta), colour, bone, lift)

    for s, k in cat.SIDES:
        x = 92*s
        # Half-lidded amethyst eyes and a single catchlight stay legible at 80px.
        def iris(p, t):
            return ramp(p[..., 1], (338, '63358f'), (385, 'b17ae7'), (418, 'dbacfc'))

        patch(x+43*r*np.cos(theta), 356+56*r*np.sin(theta).clip(-.34, 1), iris, 'Eye'+k)
        oval(x+11, 362, 10, 11, WHITE, 'Eye'+k, 5)
        for bone, closed in [('Eye', False), ('Lid', True)]:
            path = []
            for u in np.linspace(-1, 1, 18):
                px = x+58*u
                py = 362+13*(1-u*u) if closed else 336-4*s*u
                path.append((px, py, depth(px, py)+5, 10*(1-.75*u**8)))
            m.tube(path, PLUM, FLAT, bone+k, seg=10, steps=24)
        oval(s*151, 418, 27, 13, 'ffb8c5')
        oval(s*10, 404, 4, 5, PLUM)

        # Finned ears emerge below the horns, not from the crown like a kitten's.
        m.tube([(s*164, 347, 207, 37, 32), (s*211, 332, 205, 49, 32),
                (s*271, 312, 181, 30, 22), (s*310, 279, 158, 1, 1)],
               lambda p,t: ramp(t, (0, WHITE), (1, 'd9c2fb')), FLAT, 'Ear'+k, seg=24, steps=26)
        m.tube([(s*119, 220, 184, 60), (s*154, 165, 174, 55),
                (s*143, 115, 150, 38), (s*131, 78, 122, 21), (s*151, 45, 91, 1)],
               lambda p,t: ramp(t, (0, 'ab81dd'), (.35, 'c6a0ef'), (.38, 'edd9ff'),
                                (.62, 'd7baf7'), (.65, WHITE)), FLAT, 'Head', seg=30, steps=44)
    m.tube([(x, 434, depth(x, 434)+2, 5) for x in (-17, 0, 17)], PLUM, FLAT, 'Head')
    # One hooked cowlick and a swept forelock instead of separate strands.
    m.tube([(-24, 167, 232, 22), (-39, 117, 226, 21), (-12, 80, 219, 17),
            (28, 76, 212, 11), (48, 99, 200, 1)], WHITE, FLAT, 'Head', seg=20, steps=36)
    m.tube([(-28, 181, 273, 30, 19), (-27, 214, 319, 49, 23),
            (-9, 269, 351, 35, 17), (25, 302, 366, 1, 1)],
           lambda p,t: ramp(t, (.32, WHITE), (1, 'ded0f7')), FLAT, 'Head', seg=24, steps=24)

    # A single five-loop knot, on the character's left just below the horn.
    pin = (147, 246, 319)
    tilt = Rotation.from_euler('xy', [30, 30], degrees=True).as_matrix()
    m.orb(pin, (56, 56, 16), '785497', FLAT, 'Head', seg=32, rot=tilt)
    for a in np.arange(5)*TAU/5:
        u = np.linspace(0, 1, 18)
        angle = a+u*2.38
        rad = 12+28*np.sin(pi*u)
        loop = np.column_stack((rad*np.cos(angle), rad*np.sin(angle), 18+4*np.cos(u*pi)))
        cord = np.column_stack((loop@tilt.T+pin, np.full_like(u, 6.5)))
        m.tube(cord, WHITE, FLAT, 'Head', seg=10, steps=20)
    m.tube([(185, 266, 274, 7), (203, 299, 269, 9), (211, 354, 268, 13),
            (211, 357, 268, 1)], LILAC, FLAT, 'Head', seg=14, steps=20)


def wings(m):
    for s, k in cat.SIDES:
        m.joint('Wing'+k, 'Chest', (s*104, 449, 22))
        m.joint('WingTip'+k, 'Wing'+k, (s*228, 270, -73))

        def skin(p, t):
            return chain(abs(p[..., 0]), [(146, 'Wing'+k), (287, 'WingTip'+k)])

        # A cambered membrane with two scallops and a thick leading edge.
        outline = [(100, 452), (176, 379), (224, 276), (247, 245), (270, 271),
                   (330, 342), (358, 404), (327, 397), (297, 408), (270, 433),
                   (251, 467), (230, 452), (186, 447), (131, 476), (100, 452)]
        rim = CubicSpline(np.arange(len(outline)), outline, bc_type='periodic')(
            np.linspace(0, len(outline)-1, 100, endpoint=False))
        u = np.linspace(-pi/2+.001, pi/2-.001, 23)[:, None]
        x = 100 + .88*(149+np.cos(u)*(rim[:, 0]-249))
        y = 364+np.cos(u)*(rim[:, 1]-364)
        z = 22-(x-100)*.74 + 24*np.sin(u)
        m.grid(np.stack([s*x,y,z], -1),
               lambda p,t: ramp(p[..., 1], (255, '9664c9'), (438, 'ceb0fa')), FLAT, skin)
        m.tube([(s*(100+.88*(x-100)),y,22-.88*(x-100)*.74,w) for (x,y),w in zip(outline,[26,21,17,16,14,11,1])],
               'e6d5ff', FLAT, skin, seg=16, steps=40)


def tail(m):
    length = np.r_[0, np.cumsum(np.linalg.norm(np.diff(np.array(TAIL)[:, :3], axis=0), axis=1))]
    weights = [(d/length[-1], f'Tail.{i}' if i else 'Tail') for i,d in enumerate(length[:6])]
    m.tube(TAIL, lambda p,t: ramp(t, (.25, 'f3eaff'), (.66, 'ceb0ff'), (1, 'a073e8')),
           FLAT, lambda p,t: chain(t, weights), seg=36, steps=72)
    for i in (1, 2, 3):
        x,y,z,w = TAIL[i]
        m.tube([(x,y-w*.55,z,32), (x-7,y-w,z,23), (x-15,y-w-34,z-12,1)],
               LILAC, FLAT, f'Tail.{i}', seg=18, steps=12)


def create():
    m = Sculpt()
    cat.rig(m, TAIL)
    face(m)
    m.orb((0, 519, -26), (184, 181, 324), lambda p,t: ramp(p[..., 1], (490, WHITE), (693, 'd8c5fa')),
          FLAT, lambda p,t: chain(p[..., 2], [(-145, 'Hips'), (152, 'Chest')]), seg=56, rings=36, power=.86)
    cat.legs(m, lambda p,t: ramp(p[..., 1], (477, WHITE), (545, 'f1e8ff'), (688, WHITE), (798, 'dbc9fa')))
    wings(m)
    tail(m)
    return m


def motion(m):
    for action, length, frames in cat.motion(m):
        # Wing tips follow the shoulder with a small delay. Tuck into the body
        # for rest, spread on takeoff, then fold back after contact.
        t = np.linspace(0, 1, len(frames))
        power = {'Walk':10, 'Run':19, 'Drag':21, 'Wake':14, 'Meow':18, 'Sleep':1, 'Doze':2}.get(action, 5)
        fold = 0
        if action == 'Sit':
            fold = np.array([ease(f, .01, .26) for f in t])
        elif action in ('Sleep', 'Doze'):
            fold = 1
        elif action == 'Wake':
            fold = np.array([1-ease(f, .05, .46) for f in t])
        strike = action in ('Left', 'Right', 'Both')
        for s,k in cat.SIDES:
            for tip, name in enumerate(('Wing', 'WingTip')):
                phase = TAU*t*(2 if length>=1 else 1) - .55*tip
                flap = power*np.sin(phase)
                if strike:
                    flap += np.array([arc(f,.01,.12,.19,.52) for f in t])*27
                angle = s*(flap-28*fold)*(.7 if tip else 1)
                frames[:, m.ids[name+k], 3:7] = Rotation.from_euler('z', angle[:, None], degrees=True).as_quat()
        yield action, length, frames
