"""White dragon. Draft coordinates run down from the horns to the floor, +Z forward."""
from math import pi

import numpy as np
from scipy.interpolate import CubicSpline, RegularGridInterpolator
from scipy.spatial.transform import Rotation

import cat
from choreography import arc, ease
from sculpt import FLAT, TAU, Sculpt, chain, ramp

WHITE = 'fffdff'
LILAC = 'e8ddfa'
PLUM = '502955'
TAIL = [(0, 665, -78, 92), (53, 692, -162, 84), (134, 718, -192, 62),
        (223, 699, -199, 48), (273, 659, -190, 38), (283, 610, -183, 26),
        (260, 578, -175, 17), (232, 577, -171, 10), (213, 601, -165, 1)]


def rig(m):
    # Share the clip channels with the cat, with pivots under the dragon's
    # upright breast, folded haunches and shorter forearms.
    j = m.joint
    j('Root', None, (0, 410, 0))
    j('Hips', 'Root', (0, 652, -47))
    j('Chest', 'Hips', (0, 555, 62))
    j('Head', 'Chest', (0, 416, 106))
    for s,k in cat.SIDES:
        j('Ear'+k, 'Head', (s*152, 373, 103))
        j('Eye'+k, 'Head', (s*71, 343, 246))
        j('Lid'+k, 'Head', (s*71, 343, 246))
        j('Arm'+k, 'Chest', (s*68, 558, 105))
        j('Hand'+k, 'Arm'+k, (s*66, 755, 178))
        j('Pad'+k, 'Hand'+k, (s*66, 774, 192))
        j('Thigh'+k, 'Hips', (s*93, 672, -55))
        j('Shoe'+k, 'Thigh'+k, (s*106, 760, -5))
        j('Wing'+k, 'Chest', (s*65, 566, -19))
        j('WingTip'+k, 'Wing'+k, (s*251, 461, -30))
    parent = 'Hips'
    for i,p in enumerate(TAIL[:6]):
        name = f'Tail.{i}' if i else 'Tail'
        j(name, parent, p[:3])
        parent = name


def face(m):
    m.section = 'Porcelain'
    # Broad cheeks, flat upper eyelids and a tiny muzzle.
    def depth(x, y):
        return 114 + 148*np.maximum(0, 1 - abs(x/184)**2.4 - abs((y-307)/157)**2.4)**(1/2.4)

    m.orb((0, 307, 114), (184, 157, 148), WHITE, FLAT, 'Head', seg=76, rings=46, power=2/2.4)
    theta = np.arange(48)*TAU/48
    r = np.linspace(.001, 1, 12)[:, None]

    def patch(x, y, colour, bone='Head', lift=2):
        m.grid(np.stack([x, y, depth(x, y)+lift], -1), colour, FLAT, bone)

    def oval(x, y, rx, ry, colour, bone='Head', lift=2):
        patch(x+rx*r*np.cos(theta), y+ry*r*np.sin(theta), colour, bone, lift)

    def iris(p, t):
        return ramp(p[..., 1], (317, '744c91'), (351, 'ad82d6'), (378, 'd3b7ec'))

    for s,k in cat.SIDES:
        x = 71*s
        patch(x+30*r*np.cos(theta), 335+41*r*np.sin(theta).clip(-.34, 1), iris, 'Eye'+k)
        oval(x-4, 346, 6, 7, WHITE, 'Eye'+k, 5)
        for bone,closed in [('Eye', False), ('Lid', True)]:
            path = []
            for u in np.linspace(-1, 1, 18):
                px = x+46*u
                py = 347+11*(1-u*u) if closed else 321+2*u*u
                path.append((px, py, depth(px, py)+4, 8*(1-.6*u**8)))
            m.tube(path, PLUM, FLAT, bone+k, seg=12, steps=24)
        oval(s*119, 394, 24, 12, 'ffcbd4')
        oval(s*8, 385, 3, 4, PLUM)
    m.tube([(x, 404, depth(x, 404)+2, 3.5) for x in (-11, 0, 11)], PLUM, FLAT, 'Head')

    for s,k in cat.SIDES:
        m.section = 'Ears'
        m.tube([(s*131, 369, 105, 28, 19), (s*186, 372, 101, 36, 28),
                (s*232, 362, 94, 23, 19), (s*257, 353, 86, 1, 1)],
               WHITE, FLAT, 'Ear'+k, seg=24, steps=24)
        m.tube([(s*157, 376, 124, 9, 5), (s*192, 374, 126, 17, 6),
                (s*238, 357, 111, 1, 1)], 'ffcbd9', FLAT, 'Ear'+k, seg=16, steps=20)
        m.section = 'Horns'
        m.tube([(s*131, 217, 89, 43), (s*156, 168, 83, 46),
                (s*140, 111, 66, 32), (s*140, 64, 51, 17), (s*166, 27, 38, 1)],
               lambda p,t: ramp(t, (0, LILAC), (.31, WHITE), (.32, 'a885bf'), (.35, WHITE),
                                (.56, WHITE), (.57, 'b99bd0'), (.60, WHITE)), FLAT, 'Head', seg=28, steps=70)


def mane(m):
    # Large, swept locks echo the human form. The rear pair frame the neck.
    def silk(p,t):
        return ramp(t, (.52, WHITE), (1, 'e0d1f4'))

    m.section = 'Side locks'
    m.orb((0, 261, 107), (201, 124, 151), WHITE, FLAT, 'Head', seg=48, rings=32)
    for s,_ in cat.SIDES:
        m.section = 'Mane'
        m.tube([(s*114, 247, 69, 45, 45), (s*161, 315, 64, 61, 67),
                (s*167, 410, 47, 41, 43), (s*147, 454, 52, 23, 28), (s*115, 474, 73, 1, 1)],
               silk, FLAT, 'Head', seg=28, steps=38)
        m.section = 'Side locks'
        m.tube([(s*63, 205, 118, 42, 36), (s*150, 237, 145, 45, 52),
                (s*208, 279, 132, 29, 33), (s*259, 286, 108, 1, 1)],
               silk, FLAT, 'Head', seg=24, steps=30)
        m.tube([(s*89, 212, 178, 37, 30), (s*143, 267, 204, 45, 36),
                (s*158, 340, 207, 33, 28), (s*147, 384, 204, 22, 21),
                (s*116, 407, 215, 1, 1)], silk, FLAT, 'Head', seg=28, steps=36)

    m.section = 'Fringe'
    for s,_ in cat.SIDES:
        m.tube([(0, 178, 170, 41, 35), (s*51, 223, 230, 52, 29),
                (s*87, 268, 248, 38, 22), (s*127, 310, 241, 1, 1)],
               silk, FLAT, 'Head', seg=26, steps=36)
    m.section = 'Forelock'
    m.tube([(0, 165, 174, 28, 24), (-10, 203, 225, 53, 38),
            (-25, 263, 266, 44, 28), (-20, 305, 278, 24, 18), (1, 333, 278, 1, 1)],
           silk, FLAT, 'Head', seg=32, steps=38)
    m.tube([(-8, 170, 146, 15), (-25, 126, 143, 20), (-5, 81, 136, 18),
            (38, 69, 132, 12), (63, 92, 124, 1)], WHITE, FLAT, 'Head', seg=20, steps=36)

    m.section = 'Tassel'
    m.tube([(179, 290, 224, 9), (185, 339, 219, 9), (190, 405, 216, 21),
            (190, 423, 216, 21), (190, 427, 216, 1)], WHITE, FLAT, 'Head', seg=20, steps=28)
    m.section = 'Bead'
    m.orb((185, 338, 220), (16, 16, 16), LILAC, FLAT, 'Head')
    pin = (155, 261, 236)
    tilt = Rotation.from_euler('xy', [10, 26], degrees=True).as_matrix()
    for i,a in enumerate(np.arange(5)*TAU/5):
        m.section = f'Knot {i}'
        u = np.linspace(0, 1, 16)
        angle = a+u*2.4
        rad = 14+28*np.sin(pi*u)
        loop = np.column_stack((rad*np.cos(angle), rad*np.sin(angle), 9*np.cos(u*pi)))
        cord = np.column_stack((loop@tilt.T+pin, np.full_like(u, 13)))
        m.tube(cord, WHITE, FLAT, 'Head', seg=14, steps=20)


def wings(m):
    m.section = 'Wings'
    for s,k in cat.SIDES:
        def skin(p, t):
            return chain(abs(p[..., 0]), [(126, 'Wing'+k), (278, 'WingTip'+k)])

        outline = [(53, 544), (155, 521), (233, 466), (260, 451), (288, 456),
                   (349, 489), (390, 548), (347, 531), (300, 533), (275, 560),
                   (232, 552), (202, 578), (171, 562), (133, 581), (93, 609), (53, 544)]
        rim = CubicSpline(np.arange(len(outline)), outline, bc_type='periodic')(
            np.linspace(0, len(outline)-1, 120, endpoint=False))
        u = np.linspace(-pi/2+.001, pi/2-.001, 22)[:, None]
        x = 227+np.cos(u)*(rim[:, 0]-227)
        y = 508+np.cos(u)*(rim[:, 1]-508)
        z = -19-(x-65)*.05 + 15*np.sin(u)
        m.grid(np.stack([s*x,y,z], -1),
               lambda p,t: ramp(p[..., 1], (410, 'c3a2ec'), (589, 'e4d4fa')), FLAT, skin)
        m.tube([(s*x,y,-19-(x-65)*.05,w) for (x,y),w in zip(outline,[17,14,12,12,11,9,1])],
               WHITE, FLAT, skin, seg=16, steps=40)


def tail(m):
    m.section = 'Tail'
    length = np.r_[0, np.cumsum(np.linalg.norm(np.diff(np.array(TAIL)[:, :3], axis=0), axis=1))]
    weights = [(d/length[-1], f'Tail.{i}' if i else 'Tail') for i,d in enumerate(length[:6])]
    surface = m.tube(TAIL, lambda p,t: ramp(t, (0, LILAC), (.46, WHITE), (1, LILAC)),
                     FLAT, lambda p,t: chain(t, weights), seg=32, steps=88)
    # Wrap the diamond around the tapered tail and use the same skin weights.
    m.section = 'Scale'
    sample = RegularGridInterpolator((np.linspace(0,1,len(surface)), np.arange(33)),
                                     np.concatenate((surface, surface[:, :1]), axis=1))
    r = np.linspace(.001, 1, 8)[:, None]
    u = np.linspace(0, 4, 32, endpoint=False)
    t = weights[3][0] + .035*r*np.interp(u, range(5), [1,0,-1,0,1])
    angle = 2.7*r*np.interp(u, range(5), [0,1,0,-1,0])
    xyz = sample((t, angle % 32))
    xyz[..., 2] += 2.5
    m.grid(xyz, LILAC, FLAT, lambda p,t: chain(t, weights), t=t)
    for i in (1, 2):
        x,y,z,w = TAIL[i]
        m.section = 'Spines'
        m.tube([(x,y-w*.6,z,29), (x+7,y-w,z,23), (x+21,y-w-30,z-7,1)],
               LILAC, FLAT, f'Tail.{i}', seg=18, steps=14)


def body(m):
    # One continuous surface, following the bend from nape to chest and belly.
    m.section = 'Porcelain'
    profile = [(388, 48, 47, 113), (453, 54, 55, 106), (493, 61, 63, 98),
               (551, 98, 106, 58), (604, 128, 144, 11), (666, 141, 159, -10),
               (715, 126, 143, -16), (763, 81, 90, -19), (779, 1, 1, -19)]
    m.lathe(profile, lambda p,t: ramp(p[...,1], (450, 'e6d9f7'), (513, WHITE),
                                      (670, WHITE), (770, LILAC)), FLAT,
            lambda p,t: chain(p[...,1], [(400, 'Head'), (504, 'Chest'), (689, 'Hips')]),
            seg=56, steps=58)
    for s,k in cat.SIDES:
        m.orb((s*99, 691, -53), (82, 95, 110),
              lambda p,t: ramp(p[...,1], (668, WHITE), (785, LILAC)), FLAT,
              lambda p,t: chain(p[...,1], [(657, 'Thigh'+k), (779, 'Shoe'+k)]),
              seg=36, rings=26)
        paw(m, 'Shoe'+k, (s*112, 765, 16), (60, 32, 70), 16)

        def skin(p,t):
            return chain(t, [(.10, 'Arm'+k), (.79, 'Hand'+k)])
        m.tube([(s*59, 539, 71, 17), (s*71, 593, 113, 45),
                (s*68, 683, 152, 40), (s*66, 751, 178, 39), (s*66, 772, 187, 22)],
               WHITE, FLAT, skin, seg=30, steps=36)
        paw(m, 'Hand'+k, (s*66, 763, 194), (46, 34, 56), 14)


def paw(m, bone, center, radii, spacing):
    m.orb(center, radii, WHITE, FLAT, bone, seg=32, rings=22)
    x,y,z = center
    rx,ry,rz = radii
    radius = np.sqrt(1-(spacing/rx)**2)
    for dx in (-spacing, spacing):
        line = [(x+dx, y+ry*radius*np.sin(a), z+rz*radius*np.cos(a), 1.3+2*a)
                for a in np.linspace(.04, 1.2, 9)]
        m.tube(line, '79507c', FLAT, bone, seg=10, steps=14, axis=(1,0,0))


def create():
    m = Sculpt()
    rig(m)
    face(m)
    body(m)
    wings(m)
    tail(m)
    mane(m)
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
                angle = s*(flap-11*fold)*(.6 if tip else 1)
                swept = s*fold*(31 if tip else 38) + np.zeros_like(t)
                frames[:, m.ids[name+k], 3:7] = Rotation.from_euler(
                    'zy', np.column_stack((angle, swept)), degrees=True).as_quat()
        # The dragon already rests on its haunches. Only sink a little
        # as it nods off, leaving both the rear feet and tail on the floor.
        if action in ('Sit', 'Doze', 'Sleep', 'Wake'):
            hip = frames[:, m.ids['Hips']]
            sit = -hip[:, 1].copy()/65
            hip[:, 1] += 55*sit
            frames[:, m.ids['Chest'], 1] -= 55*sit
            frames[:, m.ids['Tail'], 3:7] = [0,0,0,1]
            frames[:, m.ids['Tail.1'], 3:7] = [0,0,0,1]
            for s,k in cat.SIDES:
                frames[:, m.ids['Shoe'+k], :3] = sit[:,None]*[s*14, 10, 32]
        # Pivot the raised arm at the shoulder, keeping the wrist and pad
        # together. The gait returns both paws to the ground.
        if action in ('Idle', 'Wait'):
            arm = frames[:, m.ids['Arm.R']]
            angles = np.column_stack((-70+2*np.sin(TAU*t), -32+2*np.cos(TAU*t), -5+0*t))
            arm[:, 3:7] = Rotation.from_euler('xyz', angles, degrees=True).as_quat()
            arm[:, 8] = .73
            hand = frames[:, m.ids['Hand.R']]
            hand[:, :3] = 0
            hand[:, 3:7] = Rotation.from_euler('xz', [16, 32], degrees=True).as_quat()
        yield action, length, frames
