"""Gemini's rest mesh, hand drafted in turnaround coordinates."""
import numpy as np
from scipy.interpolate import PchipInterpolator

from sculpt import (A, TAU, pi, sin, cos, Sculpt, rgb, ramp, mix, chain, normalize,
                    HAIR, SKIN, SATIN, GOLD, JEWEL, EYE, INK, FLAT, SHOE, FUR, SILK)

SIDES = [(-1, '.R'), (1, '.L')]   # The character's right is on the viewer's left
NAVY='26224e'
VELVET='393479'
BLUE='637cfa'
MILK='fff4fc'
GOLDEN='ffcf73'
PEACH='ffdac9'
LINER='351636'
PLUM='8f5ced'

def rig(m):
    j=m.joint
    j('Root',None,(0,412,0))
    j('Hips','Root',(0,515,0))
    j('Spine','Hips',(0,482,0))
    j('Chest','Spine',(0,440,0))
    j('Head','Chest',(0,394,0))
    j('Fringe','Head',(0,107,68))
    j('Ahoge','Head',(-8,104,-3))
    j('Locks','Head',(0,282,-115))
    j('Ends','Locks',(0,450,-130))
    for s,k in SIDES:
        j('Ear'+k,'Head',(s*130,164,-8))
        j('Bun'+k,'Head',(s*168,222,-6))
        j('Tress'+k,'Head',(s*143,294,39))
        j('Curl'+k,'Tress'+k,(s*100,413,78))
        j('Wave'+k,'Locks',(s*161,366,-97))
        j('Eye'+k,'Head',(s*59,304,136))
        j('Iris'+k,'Eye'+k,(s*59,304,140))
        j('Lid'+k,'Head',(s*59,305,137))
        j('Arm'+k,'Chest',(s*53,429,0))
        j('Sleeve'+k,'Arm'+k,(s*95,482,4))
        j('Hand'+k,'Sleeve'+k,(s*156,533,27))
        j('Thigh'+k,'Hips',(s*36,530,0))
        j('Shin'+k,'Thigh'+k,(s*39,661,0))
        j('Shoe'+k,'Shin'+k,(s*42,770,0))
        j('Ribbon'+k,'Hips',(s*67,515,-32))
    j('Smile','Head',(0,354,137))
    j('Mouth','Head',(0,354,137))
    j('Skirt','Hips',(0,516,0))
    j('Hem.R','Skirt',(-35,526,0))
    j('Hem.L','Skirt',(35,526,0))
    j('Tail','Hips',(0,551,-52))
    j('Tail.1','Tail',(115,640,-160))
    j('Tail.2','Tail.1',(228,620,-176))
    j('Tail.3','Tail.2',(298,515,-140))
    j('Barrette','Head',(141,184,121))


def face(m):
    m.section='Face'
    m.bone='Head'
    # A round forehead with a flattened facial plane, soft cheeks, and compact chin.
    profile=[(121,1,1,1),(144,97,92,0),(202,146,126,0),(253,160,140,0),
             (282,160,144,0),(301,159,146,0),(320,153,146,0),(345,142,139,2),
             (360,126,128,5),(378,94,100,13),(391,55,61,26),(396,1,1,42)]
    profile_fn=PchipInterpolator([r[0] for r in profile],profile)
    def skin_z(x,y):
        p=profile_fn(y)
        return p[...,3]+p[...,2]*np.maximum(.001,1-(np.abs(x)/p[...,1])**2.45)**(1/2.45)
    def tint(v,t):
        x,y,z=np.moveaxis(v,-1,0)
        blush=np.exp(-((np.abs(x)-85)**2/655+(y-341)**2/180))*np.clip(z/70,0,1)
        return mix(ramp(y,(125,'efacaa'),(255,'ffdfd0'),(317,'ffead9'),(354,'ffe3d4'),(396,'ffdac8')),
                   'ff8394',blush*.77)
    m.lathe(profile,tint,SKIN,seg=64,steps=44,power=2/2.45)
    m.orb((0,328,skin_z(0,328)+.5),(3.1,1.9,1.8),'fffdf1',FLAT,seg=10,rings=6)
    def patch(cx,cy,w,h,depth,shade,bind,mat=EYE,slope=0,power=1,steps=32,n=6):
        # The whole eye hugs the surface of the head from temple to temple.
        angles=TAU*np.arange(steps)[None,:]/steps
        r=np.linspace(.0001,1,n+1)[:,None]
        xx=w*np.sign(cos(angles))*np.abs(cos(angles))**power
        yy=h*np.sign(sin(angles))*np.abs(sin(angles))**power
        x=cx+r*xx
        y=cy+r*(yy+slope*xx)
        z=skin_z(x,y)+depth
        v=np.stack((x,y,z),-1)
        m.grid(v,shade,mat,bind,t=r,norm=normalize(np.stack((x/155,(y-299)/175,1+0*x),-1)))
    def line(knots,color,dep=4,bind='Head',steps=12,mat=INK):
        path=[[x,y,skin_z(x,y)+dep,r] for x,y,r in knots]
        m.tube(path,color,mat,bind,seg=7,steps=steps)
    for s,k in SIDES:
        eye='Eye'+k
        iris='Iris'+k
        lid='Lid'+k
        x=s*61
        pink=s<0
        def stroke(ctrl,c,d=4,b=eye,n=15):
            line([(x*s,y,r) for x,y,r in ctrl],c,d,b,n)
        m.orb((s*142,308,14),(19,25,14),'ffc7b6',SKIN)
        m.orb((s*147,310,22),(11,19,5),'f7a098',SKIN)
        # Blush, brows and tapered double eyelid.
        for i in range(3):
            a=74+10*i
            stroke([(a-3,348,.25),(a,342,1.14),(a+3,336,.23)],'ee8b92',1.1,'Head',5)
        stroke([(26,258,.35),(50,246,2.5),(73,243,2.6),(93,249,.3)],'744167',2,'Head')
        stroke([(29,277,.2),(53,263,1.4),(82,265,1.7),(104,278,.3)],'cf746f',2)
        patch(x,303,43,34.8,1.8,lambda p,t:ramp(p[...,1],(268,'bea4c0'),(287,'fff1f2'),(323,'fffefe')),eye,slope=-.070*s,power=.9)
        cx=x-s*3
        patch(cx,304,29.9,33.5,3.6,'351737',iris)
        dark,mid,bright,light=('361240','af2679','ff61a5','ffc1d9') if pink else ('45203d','bc5e17','ffb628','fff09b')
        patch(cx,305,26.8,30.9,5.0,lambda v,t:ramp(v[...,1],(273,dark),(293,'5c245c' if pink else '7d3d38'),(314,bright),(338,light)),iris,n=10)
        # Distinct iris crescent, rich oval pupil, reflected star shapes and catchlight.
        patch(cx,301,11.8,17.8,6.8,dark,iris,steps=24)
        patch(cx,307,7.5,10.5,7.6,mid,iris,steps=16)
        patch(cx,326,14,7.4,7.65,light,iris,steps=18)
        for sign in [-1,1]:
            patch(cx+sign*20,315,2.8,4.4,8.1,light,iris,steps=10,n=2)
        patch(cx-9.7,286,7.55,7.8,8.85,'fffffe',iris,FLAT,steps=20,n=2)
        patch(cx-2.1,294,2.65,2.65,9.1,'fffdf9',iris,FLAT,steps=12,n=2)
        patch(cx+14.3,299,2.25,2.6,8.7,'ffefcf',iris,FLAT,steps=10,n=2)
        # Upper lashes sweep past the outer corner. Keep the lower edge lighter.
        stroke([(19,297,.35),(28,281,2.9),(47,270,5.1),(72,269,6.6),(94,280,6.8),(103,297,5.5),(101,314,2.3),(94,324,.15)],LINER,7)
        stroke([(76,270,1),(91,273,4.7),(110,272,.22)],LINER,8)
        stroke([(93,281,2),(103,287,4.2),(116,284,.1)],LINER,8)
        stroke([(79,331,.1),(90,327,1.45),(99,319,.1)],'813556',3)
        stroke([(24,312,.2),(40,301,3.4),(63,298,4.25),(83,301,4),(102,311,.25)],LINER,5,lid)
        stroke([(81,302,1.8),(96,304,3.5),(106,299,.1)],LINER,5,lid,7)
    line([(-18,351,.35),(-12,356,2.2),(-5,356,2.13),(0,352.5,1.9),(6,356,2.13),(13,356,2.1),(18,351,.4)],'832947',3,'Smile',20)
    patch(0,355,13,12,2,'8b2642','Mouth',INK,steps=26)
    patch(.2,356,10.2,9.1,3,'d75064','Mouth',FLAT,steps=24)
    patch(0,360,8.0,4.3,4.3,'ff9c9d','Mouth',FLAT,steps=16)


def hair(m):
    m.bone='Head'
    m.section='Crown'
    def gradient(v,t):
        return ramp(v[...,1],(33,'6478fa'),(128,'536ff1'),(240,'5e75e8'),
                    (318,'736be5'),(366,'a786fd'),(411,'606ddd'),(502,'9473ed'),(577,'cc90fb'),(618,'f3baff'))
    # Back cap blends into separate curls. The sparse angular section at the
    # front opening is cut high to avoid any opaque shell over the eyes.
    a=np.arange(64)[None,:]*TAU/64
    t=np.linspace(.0001,1,22)[:,None]
    stop=np.interp(cos(a),[-1,-.15,.25,.44,.68,.8,1],[2.78,2.59,2.37,1.88,1.47,1.25,1.20])
    l=t*stop
    x=183*sin(l)*sin(a)
    y=251-166*cos(l)
    z=166*sin(l)*cos(a)-13
    m.grid(np.stack((x,y,z),-1),gradient,HAIR,norm=np.stack((x/183,(y-251)/166,(z+13)/166),-1),t=t)
    def lock(path,b='Head',c=gradient,segments=13,n=None,axis=(0,0,1),twist=0):
        def strands(v,t,a):
            # Lay the highlights along each curl. The short fringe has its
            # own lilac tips; that colour stop should not stripe the long hair.
            y=v[...,1]+9*sin(a*3.+t*4)
            tint=ramp(y,(90,'647cf6'),(213,'566fed'),(325,'5a75e4'),
                      (440,'776fef'),(533,'9f7af2'),(594,'ce8dfd'),(640,'f2b5ff'))
            streak=cos(a*4+t*3+path[0][0]*.07)
            sheen=.115*np.maximum(0,streak)**2*sin(t*pi)
            return mix(tint,'cbeaff',sheen)
        use_strands=m.section=='Long hair' and c is gradient
        m.tube(path,c,HAIR,b,seg=segments,steps=n or 3*(len(path)-1),axis=axis,twist=twist,
               accent=strands if use_strands else None)
    for s,k in SIDES:
        def mirror(path):
            return [(s*x,*rest) for x,*rest in path]
        m.section='Ears'
        b='Ear'+k
        # A rounded, convex, triangular ear shell plus rose inner ear and tuft.
        def ear_patch(profile,color,mat,steps=15):
            ys=np.linspace(profile[0][0],profile[-1][0],steps)
            kk=PchipInterpolator([p[0] for p in profile],profile)(ys)
            th=TAU*np.arange(20)[None,:]/20
            yy,cx,w,cz,dep=[value[:,None] for value in kk.T]
            v=np.stack(np.broadcast_arrays(s*(cx+sin(th)*w),yy,cz+dep*cos(th)),axis=-1)
            m.grid(v,color,mat,b,t=np.linspace(0,1,steps)[:,None],reverse=s>0)
        ear_patch([(46,163,.5,-4,.5),(50,163,6,-4,6),(70,150,24,-4,17),
                   (106,127,52,-8,31),(147,113,63,-11,44),(184,116,49,-14,31),(202,117,1,-24,1)],
                  lambda v,t:ramp(v[...,1],(40,'b2b6ff'),(90,'8697ff'),(177,'514ab8')),HAIR)
        ear_patch([(62,162,.15,10,.25),(82,152,16,12,7),(107,137,33,18,13),(149,129,36,21,17),(166,132,18,20,8)],
                  lambda v,t:ramp(v[...,1],(64,'fc7b9c'),(145,'ffc6cf')),SKIN)
        for i in range(3):
            m.tube(mirror([(111+i*5,162+i*6,36,12,7),(130+i*4,135+i*8,42,20-i*2,9),
                           (146+i*5,114+i*11,39,11,6),(153+i*4,110+i*13,34,.4,.25)]),
                   'fff1fa',SILK,b,seg=12,steps=10)
        m.section='Crown'
        b='Bun'+k
        m.orb((s*177,220,-16),(57,53,55),'6466d8',HAIR,b,seg=20,rings=13)
        for i in range(4):
            a=i*pi*.5
            path=[]
            for j in range(10):
                t=j/9
                rr=(12+45*np.sin(t*pi*.83))
                th=t*3.8+a
                path.append((177+rr*cos(th),220+rr*sin(th),-6+39*cos(t*2.28),2+17*sin(t*pi),3+15*sin(t*pi)))
            lock(mirror(path),b,lambda v,t:ramp(t,(0,'a5a4ff'),(.58,'6f86ff'),(1,'4948b1')),10,20)
        lock(mirror([(178,214,-6,12,13),(185,252,11,16,12),(217,277,13,7,7),(246,267,11,4,5),(250,253,18,.2,.1)]),b)
        m.section='Long hair'
        dark=lambda v,t:ramp(v[...,1],(215,'4945b2'),(423,'504abe'),(530,'8273ed'),(630,'cf91fc'))
        def back(v,t):
            return chain(v[...,1],[(285,'Head'),(372,'Locks'),(533,'Ends')])
        def wave(v,t):
            return chain(v[...,1],[(288,'Head'),(382,'Locks'),(522,'Wave'+k)])
        lock(mirror([(36,154,-114,10,8),(42,263,-133,74,48),(58,387,-141,84,52),
                     (61,493,-148,76,48),(32,566,-144,58,29),(68,617,-132,14,10),(97,604,-120,.3,.3)]),back,dark,16,28)
        lock(mirror([(19,113,-86,1,1),(63,195,-151,59,37),(68,292,-169,71,42),
                     (71,403,-176,65,41),(119,479,-185,55,38),(104,543,-188,38,26),
                     (64,565,-181,18,12),(47,551,-164,.25,.25)]),back,gradient,14,26)
        lock(mirror([(8,143,-120,5,4),(17,223,-167,23,18),(25,309,-198,30,21),
                     (16,409,-193,27,19),(43,486,-197,24,18),(43,533,-194,19,13),
                     (21,558,-189,11,9),(-3,550,-175,.3,.25)]),back,gradient,14,32)
        lock(mirror([(109,189,-70,29,21),(119,293,-97,68,58),(123,410,-103,67,50),
                     (166,507,-94,63,49),(161,569,-77,34,24),(133,600,-81,.6,.4)]),wave,dark,14)
        lock(mirror([(83,128,-78,4,3),(139,210,-90,35,27),(144,317,-129,50,38),
                     (164,380,-145,45,26),(213,438,-123,35,29),(214,505,-81,37,26),
                     (179,549,-48,22,15),(139,543,-34,.35,.2)]),wave,gradient)
        lock(mirror([(112,201,6,8,7),(151,300,-38,34,28),(163,377,-66,43,30),
                     (211,440,-46,38,25),(219,492,-29,27,23),(193,536,-25,14,11),(159,534,-16,.35,.2)]),wave)
        lock(mirror([(111,245,-67,11,12),(162,363,-94,42,30),(152,448,-107,35,28),
                     (195,518,-88,43,32),(246,527,-75,24,17),(274,505,-88,.3,.3)]),wave)
        lock(mirror([(120,347,-90,7,7),(182,432,-35,37,32),(173,529,-46,44,30),
                     (222,575,-61,32,19),(262,561,-52,13,12),(268,537,-50,.3,.3)]),wave)
        lock(mirror([(139,272,-14,5,5),(158,340,-5,13,10),(206,387,-7,13,10),
                     (237,441,8,17,12),(220,480,21,12,8),(191,480,32,5,4),(187,470,33,.2,.2)]),wave)
        lock(mirror([(147,403,-76,3,3),(195,455,-54,19,15),(210,511,-34,24,17),
                     (251,542,-31,14,10),(291,526,-38,8,6),(294,503,-42,5,4),(284,493,-48,.35,.3)]),wave)
        lock(mirror([(94,360,-168,4,3),(66,434,-189,22,14),(38,497,-195,25,17),
                     (39,545,-201,19,11),(7,584,-176,13,9),(-18,581,-162,.4,.2)]),back)
        lock(mirror([(144,248,-25,10,7),(169,315,-69,10,8),(222,377,-73,7,5),
                     (237,423,-45,9,7),(211,444,-17,.4,.5)]),wave)
        lock(mirror([(184,386,-69,7,8),(238,427,-63,9,7),(273,463,-52,13,11),
                     (268,505,-45,9,7),(236,509,-36,.4,.5)]),wave)
        m.section='Fringe'
        # Temple arcs frame the cheeks, with a narrow curl extending over each sleeve.
        def tendril(v,t):
            return chain(v[...,1],[(276,'Head'),(363,'Tress'+k),(460,'Curl'+k)])
        lock(mirror([(158,233,43,8,7),(157,302,61,27,25),(130,365,66,25,21),
                     (92,409,80,16,13),(96,448,94,13,10),(137,472,77,9,7),(146,494,56,5,4),(125,504,46,.2,.2)]),tendril)
        lock(mirror([(19,104,35,5,5),(74,124,92,27,26),(134,172,82,41,35),
                     (158,237,62,33,24),(163,300,39,21,17),(151,350,33,7,9),(136,364,31,.4,.2)]))
        lock(mirror([(19,101,38,4,4),(67,120,93,34,26),(118,178,117,42,28),
                     (139,243,96,41,26),(137,301,101,28,22),(120,336,112,16,12),(87,354,131,.3,.2)]))
        lock(mirror([(0,103,48,5,4),(52,127,119,27,18),(87,180,137,32,19),
                     (116,244,131,23,18),(125,299,115,14,12),(109,331,125,8,8),(89,333,132,.25,.25)]))
        lock(mirror([(105,159,82,6,5),(161,214,61,7,7),(180,282,54,5,4),
                     (185,328,32,6,5),(203,345,30,.25,.2)]))
    # Asymmetric focal forelock. Roots fan over the crown in overlapping layers.
    m.section='Fringe'
    m.bone='Fringe'
    fringe=lambda v,t:ramp(v[...,1],(89,'5668dd'),(177,'748dff'),(234,'8e83f6'),(303,'d795ff'))
    lock([(-3,103,42,6,6),(-44,129,111,28,21),(-61,174,146,32,18),
          (-56,227,159,25,18),(-43,260,157,16,12),(-15,290,157,.2,.3)],'Fringe',fringe)
    lock([(-4,99,49,6,6),(40,139,122,28,19),(55,186,150,26,21),
          (63,223,157,21,14),(86,261,148,11,9),(104,268,132,.15,.2)],'Fringe',fringe)
    lock([(-12,100,47,8,4),(4,119,111,32,21),(10,161,151,41,21),
          (12,217,165,38,22),(20,259,165,22,15),(35,279,161,.3,.3)],'Fringe',fringe,16)
    lock([(0,96,57,2,2),(-20,126,121,24,21),(-24,177,166,30,22),
          (-19,226,186,28,14),(-5,267,179,21,13),(27,288,159,.2,.2)],'Fringe',fringe,16)
    lock([(-15,133,99,3,2),(-34,177,140,31,14),(-29,238,164,22,15),
          (-13,269,169,12,8),(3,286,163,.25,.25)],'Fringe',fringe)
    m.section='Crown'
    lock([(-6,99,17,3,4),(-32,67,9,12,10),(-27,30,4,14,10),
          (13,10,2,10,8),(48,16,6,5,5),(58,34,22,2.8,3),(52,43,24,.15,.15)],'Ahoge',gradient,12,28)
    b='Barrette'
    m.section='Prism'
    m.orb((133,186,118),(32,30,29),'674c9b',SATIN,b)
    m.tube([(132,187,109,14),(137,184,133,16),(140,182,145,9)],GOLDEN,GOLD,b)
    m.gem((144,183,143),59,b,-.07,tilt=.55)
    m.section='Jewellery'
    for pivot,center,r,angle in [((134,210,136),(108,227,154),14,-.15),
                                  ((151,208,122),(164,239,123),17,.11),((166,190,116),(185,212,105),11,.06)]:
        m.tube([(*pivot,1.7),(*center,1.5)],GOLDEN,GOLD,b,seg=6,steps=2)
        m.gem(center,r,b,angle,True,.28)


def costume(m):
    def body_weights(v,t):
        return chain(v[...,1],[(434,'Chest'),(471,'Spine'),(513,'Hips')])
    m.bone='Chest'
    m.section='Jacket'
    m.lathe([(369,20,21),(387,21,19),(416,24,23),(437,53,38),(444,25,18)],PEACH,SKIN,steps=8)
    m.lathe([(400,26,26),(403,28,28),(422,28,26),(431,48,36)],NAVY,SATIN,steps=6)
    m.lathe([(402,27,27),(405,29,29)],GOLDEN,GOLD)
    m.lathe([(413,26,23),(426,60,34),(445,66,43),(463,65,46),
             (482,55,39),(500,55,40),(529,72,51)],NAVY,SATIN,body_weights,steps=15)
    def bib(a,b,c,z,c0,kind=SATIN):
        p=np.array([[-a,b,z],[0,b-7,z+7],[a,b,z],[0,c,z+10]])
        m.fan(p,(0,(b+c)/2,z+16),c0,kind,body_weights)
    bib(49,435,482,36,GOLDEN,GOLD)
    bib(46,435,478,38,'fff3f5')
    for s,k in SIDES:
        m.tube([(s*52,426,21,4),(s*40,447,40,6),(0,477,52,3)],'55478b',SATIN,body_weights)
        m.tube([(s*46,422,26,2),(s*35,443,45,2),(0,469,54,1.5)],GOLDEN,GOLD,body_weights)
    m.gem((0,433,59),18,'Chest')
    m.lathe([(477,58,44),(482,60,45),(501,66,46),(509,69,48),(515,69,48)],
            lambda v,t:ramp(t,(0,'593399'),(.21,'8356e2'),(.52,'ba85fa'),(.85,'7553cb'),(1,'462566')),
            SILK,body_weights,steps=9)
    m.lathe([(504,69,49),(508,71,49)],GOLDEN,GOLD,body_weights)
    m.gem((0,495,56),18,'Spine')
    m.section='Skirt'
    m.bone='Skirt'
    def pleated(a,y):
        return 1+sin(a*16)*(.047+.018*cos(a*2)),cos(16*a)*4+cos(4*a)*3
    m.lathe([(561,90,62),(579,105,76),(594,118,93),(603,130,104),(616,141,112),(622,138,111),
             (622.1,125,100),(616,119,95)],'f6e2ff',SILK,seg=80,pleat=pleated)
    def flared(a,y):
        return 1+.027*cos(a*10),-cos(3*a)*2-6*cos(4*a)
    m.lathe([(502,56,39),(516,72,55),(538,93,73),(564,123,94),(589,140,108),(599,142,111)],
            lambda v,t:ramp(v[...,1],(502,'241938'),(542,'2f2863'),(596,'463e91')),SATIN,seg=70,pleat=flared)
    m.lathe([(583,138,107),(590,142,110)],GOLDEN,GOLD,seg=70,pleat=flared)
    m.lathe([(582,123,89),(598,139,108),(610,124,97),(614,100,78),(605,1,1)],'403570',SATIN,seg=48)
    m.lathe([(594,142,111),(599,144,112),(600,134,97)],'6f63cf',SATIN,seg=70,pleat=flared)
    # The split tabard has separate satin lining, edge piping and a real back.
    for s,k in SIDES:
        def mirrored(path):
            return [(x*s,*r) for x,*r in path]
        b='Ribbon'+k
        m.tube(mirrored([(42,494,-39,2,2),(62,524,-66,27,10),(98,595,-98,38,12),
                         (139,654,-91,28,8),(151,681,-66,.25,.3)]),
               lambda v,t:ramp(t,(0,'47278e'),(.5,'7d55d2'),(1,'be8cfd')),SILK,b,seg=10,steps=13,power=.5)
        m.section='Micro'
        m.tube(mirrored([(55,515,-45,3),(88,569,-75,9),(146,627,-74,8),(176,662,-44,3)]),NAVY,SATIN,b)
        m.gem((s*175,661,-42),13,b,-s*.12,True)
        m.gem((s*99,582,80),14,'Skirt',.1*s,True,tilt=s*.6)
        m.section='Skirt'
        m.tube(mirrored([(53,528,56,2),(37,550,93,2.5),(13,557,105,2.4),(0,558,106,2.2)]),GOLDEN,GOLD,steps=10)
    m.gem((0,535,81),13,'Skirt',0,True)
    m.gem((58,551,99),19,'Skirt',.15)
    # Short bloomers under the skirt keep the silhouette enclosed from all viewpoints.
    m.bone='Hips'
    m.orb((0,551,0),(79,59,61),NAVY,SATIN)
    for s,k in SIDES:
        def mp(path):
            return [(s*x,*r) for x,*r in path]
        def arm(path,c,mat=SATIN,bone=None,**kw):
            m.tube(mp(path),c,mat,bone or 'Sleeve'+k,**kw)
        m.section='Sleeves'
        upper='Arm'+k
        cuff='Sleeve'+k
        hand='Hand'+k
        m.orb((s*56,437,-1),(28,24,26),PEACH,SKIN,upper)
        arm([(49,425,0,16),(72,451,1,24),(93,479,4,22),(110,496,9,16)],PEACH,SKIN,
            lambda v,t:chain(t,[(.54,upper),(.91,cuff)]),seg=14,steps=10)
        arm([(69,449,0,24),(72,453,0,32),(81,466,2,28),(96,485,5,29)],MILK,SILK,upper,seg=14)
        arm([(70,450,0,32),(76,456,1,34)],'a489f6',SILK,upper,seg=16,steps=2)
        # Rings are perpendicular to the forearm throughout the flared cuff,
        # including its inside. A curved end cap would close over the fingers.
        def bell(profile,colour,material,frill=0):
            u=np.arange(28)[None,:]*TAU/28
            t,r=A(profile,float).T[:,:,None]
            d=normalize(A([s*63.,51.,23.]))
            across=normalize(np.cross(d,(0,0,1)))
            front=np.cross(across,d)
            ring=across*sin(u)[...,None]+front*cos(u)[...,None]
            v=A([s*95,482,4])+d*(t+frill*cos(u*7))[...,None]+ring*(r+frill*cos(u*7))[...,None]
            m.grid(v,colour,material,cuff,reverse=True)
        bell([(-13,22),(-7,29),(8,32),(39,37),(62,47),(66,47),(66,41)],NAVY,SATIN)
        bell([(53,44),(59,46)],GOLDEN,GOLD)
        bell([(59,41),(67,42),(74,43),(80,41),(80,36)],MILK,SILK,1.4)
        bell([(79,36),(66,33),(54,26),(45,.5)],'8d7fba',SATIN)
        m.section='Micro'
        m.gem((s*107,492,47),13,cuff,s*.08,True)
        m.section='Hands'
        arm([(138,519,21,14),(157,532,27,15),(180,548,32,19),
             (191,552,32,16),(200,554,32,7),(201,554,32,.3)],PEACH,SKIN,hand,seg=14,steps=14)
        arm([(172,540,34,7),(182,534,39,8),(192,531,39,6.5),(195,533,39,.4)],'ffe0d1',SKIN,hand,seg=9,steps=8)
        arm([(182,544,31,8),(196,546,34,7),(210,550,32,6),(214,551,31,.2)],'ffe1d0',SKIN,hand,seg=10,steps=9)
        for i in range(2):
            arm([(183,551+5*i,29+i*6,7),(196-i*3,556+5*i,29+i*5,7),
                 (204-i*4,560+5*i,29+i*5,.4)],PEACH,SKIN,hand,seg=8,steps=6)
        m.section='Legs'
        thigh='Thigh'+k
        shin='Shin'+k
        foot='Shoe'+k
        x=s*41
        m.tube(mp([(36,548,0,28),(36,593,0,32),(39,650,4,26),(39,667,5,25.5),
                   (41,703,2,24),(42,754,0,20)]),
               lambda v,t:ramp(v[...,1],(558,'d77687'),(607,'f8b6b0'),(647,PEACH),(717,'ffd3c1')),SKIN,
               lambda v,t:chain(v[...,1],[(643,thigh),(679,shin)]),seg=17,steps=16)
        m.lathe([(675,24,24),(678,32,31),(692,33,33),(706,28,29),
                 (713,34,34),(732,30,32),(745,34,34),(762,29,30),(772,25,25)],
                lambda v,t:ramp(v[...,1],(675,'ded1fc'),(690,'fff6fa'),(720,'e6dafa'),(758,'fff4fa'),(775,'dbc8f2')),
                SILK,shin,seg=18,steps=18,x=x)
        m.lathe([(676,32,33),(682,33,34)],MILK,SILK,shin,seg=18,x=x)
        m.section='Micro'
        m.gem((s*62,709,28),11,shin,.12*s,True,s*.42)
        m.section='Shoes'
        m.lathe([(755,20,24,1),(766,30,37,4),(773,35,45,11),(779,37,51,14),
                 (789,38,54,16),(798,38,53,17),(800,37,52,17)],'2a265b',SHOE,foot,seg=24,x=x,power=.79)
        m.lathe([(793,38,54,16),(797,39,55,16),(802,39.5,56,16),(815,39,56,16),
                 (819,37,54,16),(820,33,50,16),(820,1,1,16)],
                lambda v,t:ramp(v[...,0]*s-x*s,(-40,'c27dfb'),(-18,'e8acf6'),(7,'9bb5ff'),(27,'80efff'),(40,'6768f6')),
                JEWEL,foot,seg=24,x=x,power=.8)
        m.lathe([(793,39,55,16),(798,40,56,16)],GOLDEN,GOLD,foot,seg=24,x=x,power=.8)
        m.lathe([(760,32,33,2),(768,34,40,5)],'6254ae',SHOE,foot,seg=22,x=x)
        m.section='Micro'
        m.gem((s*63,767,39),9,foot,.2*s,True,s*.55)
        m.section='Shoes'
        for side in [-1,1]:
            m.tube([(s*64,760,-18,4),(s*82,760+side*6,-22,9),
                    (s*89,760+side*14,-25,.2)],VELVET,SATIN,foot,seg=8,steps=6)


def tail(m):
    m.section='Tail'
    curve=[(0,549,-45,26),(31,599,-104,31),(118,643,-159,38),
           (199,640,-179,41),(268,602,-166,46),(309,529,-145,50),
           (305,476,-128,46),(282,445,-117,37),(250,442,-110,26),(231,459,-98,14),
           (228,473,-92,6),(229,481,-87,.2)]
    def bind(v,t):
        return chain(t,[(0,'Tail'),(.24,'Tail'),(.48,'Tail.1'),(.68,'Tail.2'),(.90,'Tail.3')])
    def fur(v,t,a):
        flow=4*a+t*6
        u=t+.021*sin(flow)+.012*cos(2*flow+.6)
        base=ramp(u,(0,'424ab5'),(.26,'5969d4'),(.54,'647ffe'),(.68,'79a6ff'),
                    (.78,'a58bfd'),(.89,'da94fd'),(1,'ffd2fb'))
        return mix(base,'d5f2ff',np.maximum(0,cos(flow))**2*sin(t*pi)*.22)
    m.tube(curve,BLUE,FUR,bind,seg=24,steps=48,accent=fur)


def create():
    m=Sculpt()
    rig(m)
    face(m)
    hair(m)
    costume(m)
    # Two supplementary panels make room for rising knees. Apply the same
    # weights to the fabric and its ornaments so nothing floats off the hem.
    for (name,_),(v,_,_,_,j,w) in zip(m.sections,m.verts):
        if name not in ('Skirt','Micro') or not np.all(j[:,0]==m.ids['Skirt']): continue
        side=np.clip((v[:,0]+28)/56,0,1)
        power=np.clip((v[:,1]-515)/60,0,1)*np.clip((v[:,2]+57)/95,0,1)
        j[:,1:3]=[m.ids['Hem.R'],m.ids['Hem.L']]
        w[:,1]=np.rint(255*power*(1-side))
        w[:,2]=np.rint(255*power).astype(int)-w[:,1]
        w[:,0]=255-w[:,1].astype(int)-w[:,2]
    tail(m)
    return m
