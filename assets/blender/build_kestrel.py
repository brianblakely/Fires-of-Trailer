"""Rebuild Kestrel 07. Run from project root in a fresh, background Blender.
./nix-develop -c blender -b --factory-startup -P assets/blender/build_kestrel.py
Add -- portraits to render the two inspection views.
"""
from math import sin, cos, pi
from mathutils import Vector as V
from mathutils.bvhtree import BVHTree
from pathlib import Path
from random import Random
import bpy
import bmesh
import sys

if not bpy.app.background or bpy.data.filepath:
    raise RuntimeError("Run in a fresh background process")
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = 'METRIC'
scene.unit_settings.scale_length = .01
out = Path('assets/artcraft/Mech')
out.mkdir(exist_ok=True, parents=True)

I, S, B, M, R, Y, E, H, W, O, G = range(11)
palette = dict(Ivory="9f9e93", Slate="383f47", Black="191e24", Metal="777c86",
               Red="ae3829", Yellow="e69b39", Eye="ff1d16", Heat="ff6721",
               Burn="c1340a", Oxide="653e31", Bronze="a78054")
materials = []
for name, rgb in palette.items():
    m = bpy.data.materials.new(name)
    if m.node_tree is None:
        m.use_nodes = True
    bsdf = next(n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
    color = tuple((v/255)**2.2 for v in bytes.fromhex(rgb)) + (1,)
    m.diffuse_color = color
    bsdf.inputs['Base Color'].default_value = color
    bsdf.inputs['Metallic'].default_value = .88 if name == "Metal" else .36
    bsdf.inputs['Roughness'].default_value = .31 if name == "Metal" else .55
    if name in ('Eye','Heat','Burn'):
        bsdf.inputs['Emission Color'].default_value = color
        bsdf.inputs['Emission Strength'].default_value = {'Eye':8,'Heat':2,'Burn':.5}[name]
    else:
        # Position relative to each moving limb keeps paint chips in place.
        nodes, links = m.node_tree.nodes, m.node_tree.links
        coord = nodes.new('ShaderNodeTexCoord')
        coord.location = (-1090,80)
        def sample(scale,y):
            n = nodes.new('ShaderNodeTexNoise')
            n.location = (-890,y)
            n.inputs['Scale'].default_value=scale
            n.inputs['Detail'].default_value=5
            links.new(coord.outputs['Object'],n.inputs['Vector'])
            return n.outputs['Fac']
        def ramp(source, stops, y):
            n = nodes.new('ShaderNodeValToRGB')
            n.location = (-610,y)
            links.new(source,n.inputs[0])
            items = n.color_ramp.elements
            items.remove(items[-1])
            for i,(pos,rgb) in enumerate(stops):
                item = items.new(pos) if i else items[0]
                item.position = pos
                item.color = tuple(rgb)+(1,)
            return n.outputs[0]
        grime, wear = sample(.044,380), sample(.55,-100)
        tint = lambda amt: tuple(c*amt for c in color[:3])
        paint = ramp(grime,[(.24,tint(.19)),(.36,tint(.46)),(.54,tint(.88)),(.73,tint(1.24))],380)
        chips = ramp(wear,[(.25,(.18,.17,.16)),(.29,(.52,.55,.52)),(.45,(.78,.76,.75)),(.67,(1,1,1))],70)
        mix = nodes.new('ShaderNodeMixRGB')
        mix.location = (-300,350)
        mix.blend_type = 'MULTIPLY'
        mix.inputs[0].default_value = 1
        links.new(paint,mix.inputs[1])
        links.new(chips,mix.inputs[2])
        links.new(mix.outputs[0],bsdf.inputs['Base Color'])
        bump = nodes.new('ShaderNodeBump')
        bump.location=(-295,-70)
        bump.inputs['Distance'].default_value=.13
        bump.inputs['Strength'].default_value=.41
        links.new(chips,bump.inputs['Height'])
        links.new(bump.outputs[0],bsdf.inputs['Normal'])
    materials.append(m)

parts, objects = {}, {}
def pivot(name, parent, x, y, z):
    global mesh, origin
    origin = V((x, y, z))
    mesh = bmesh.new()
    parts[name] = (parent, origin, mesh)

def loft(rings, skin, cap=None):
    """Join section profiles, allowing material changes along a part."""
    def face(vs, mat):
        f = mesh.faces.new(vs)
        f.material_index = mat
    profiles = [[mesh.verts.new(V(p)-origin) for p in ring] for ring in rings]
    for row, (a,b) in enumerate(zip(profiles, profiles[1:])):
        for i in range(len(a)):
            face([a[i-1], a[i], b[i], b[i-1]], skin if isinstance(skin,int) else skin[row])
    if cap is None:
        cap = skin if isinstance(skin,int) else skin[-1]
    face(profiles[0][::-1],cap)
    face(profiles[-1],cap)

def rect(w, h, c):
    w, h = w/2, h/2
    if not c:
        return [(-w,-h), (w,-h), (w,h), (-w,h)]
    c = min(c,w*.88,h*.88)
    return [(-w+c,-h),(w-c,-h),(w,-h+c),(w,h-c),(w-c,h),(-w+c,h),(-w,h-c),(-w,-h+c)]

def xplate(mat, c, *profiles):
    loft([[(x,y+j,z+k) for j,k in rect(w,h,c)] for x,y,z,w,h in profiles],mat)

def zplate(mat, c, *profiles):
    loft([[(x+i,y+j,z) for i,j in rect(w,d,c)] for x,y,z,w,d in profiles],mat)

def box(mat,p,size,c=0):
    x,y,z = p
    w,d,h = size
    q = min(c*.38,w*.2,d*.2,h*.25)
    if q:
        zplate(mat,c,(x,y,z-h/2,w-2*q,d-2*q),(x,y,z-h/2+q,w,d),
               (x,y,z+h/2-q,w,d),(x,y,z+h/2,w-2*q,d-2*q))
    else:
        zplate(mat,0,(x,y,z-h/2,w,d),(x,y,z+h/2,w,d))

def frame(a,b):
    d = (V(b)-V(a)).normalized()
    u = d.cross(V((0,0,1)) if abs(d.z)<.99 else V((1,0,0))).normalized()
    return u, d.cross(u)

def rod(mat,a,b,r,n=10,end=None):
    u,v = frame(a,b)
    arc = [u*cos(2*pi*i/n) + v*sin(2*pi*i/n) for i in range(n)]
    loft([[V(p)+e*s for e in arc] for p,s in [(a,r),(b,end or r)]],mat)

def bar(mat,a,b,w,h=None):
    u,v = frame(a,b)
    loft([[V(p)+u*i+v*j for i,j in rect(w,h or w,0)] for p in (a,b)],mat)

def ram(a,b,r):
    t=lambda k: V(a).lerp(V(b),k)
    rod(M,a,b,r*.62)
    rod(B,t(.02),t(.57),r)
    for s in (.04,.47,.54,.9):
        rod(S if s!=.47 else Y,t(s),t(s+.045),r*1.12)

def axle(x,y,z,span,r):
    s = 1 if y>0 else -1
    def disc(start,end,size,mat,n=12):
        rod(mat,(x,y+s*start*span,z),(x,y+s*end*span,z),r*size,n)
    disc(-.5,.42,1,B)
    disc(.28,.48,.86,S)
    disc(.48,.52,.65,M)
    disc(.52,.55,.54,B)
    disc(.55,.59,.33,S,6)

def eye(x,y,z,r,light=E):
    for t,k,m in [(0,1.35,B),(.4,1.14,M),(.6,1,S),(.75,.86,B),(.84,.6,light)]:
        rod(m,(x+t*r,y,z),(x+(t+.45)*r,y,z),k*r,12)

def grate(x,y,z,w,h,n,side=-1):
    box(B,(x,y,z),(6,w,h))
    for i in range(n):
        box(S,(x+side*4,y,z+h*((i+.5)/n-.5)),(7,w-4,h*.48/n))

def cable(a,b,c,r=4):
    """A short sleeve following a quadratic spline between hard points."""
    a,b,c = V(a),V(b),V(c)
    points=[]
    for i in range(9):
        t=i/8
        points.append(a*((1-t)**2)+b*(2*t*(1-t))+c*(t**2))
    rings=[]
    for i,p in enumerate(points):
        u,v=frame(points[max(0,i-1)],points[min(8,i+1)])
        if i:
            d=u.cross(v)
            v=d.cross(prev).normalized()
            u=v.cross(d)
        prev=u
        rings.append([p+(u*cos(k*pi/3)+v*sin(k*pi/3))*r for k in range(6)])
    loft(rings,[S,B,B,B,S,B,B,S])

# Weight-bearing universal joint and the overlapping hip skirts.
pivot('Hip','Root',-25,0,455)
box(B,(-31,0,459),(137,181,85),18)
rod(S,(-20,0,466),(-20,0,555),68,14)
for z in (489,500,517,533):
    rod(M,(-20,0,z),(-20,0,z+4),66 if z==489 else 72,16)
xplate(S,15,(27,0,463,112,82),(69,0,444,94,90),(92,0,426,45,49))
for s in (-1,1):
    axle(-25,s*80,455,119,44)
    zplate(S,9,(-76,108*s,494,122,44),(-97,122*s,470,133,40),(-134,138*s,384,90,25))
    zplate(I,8,(39,65*s,496,63,72),(61,74*s,474,56,87),(99,99*s,391,31,53))
    box(B,(-120,s*52,455),(64,78,84),12)
    grate(-153,52*s,462,63,48,5)
    box(R,(-155,52*s,432),(7,47,6))
    # Swing-out tool case flanking the hip joint.
    zplate(S,6,(-122,145*s,453,77,26),(-126,149*s,431,85,32),(-154,149*s,371,76,28))
    bar(B,(-164,146*s,438),(-196,146*s,382),30,13)
    for k in range(3):
        bar(Y,(-175-7*k,135*s,432-12*k),(-180-7*k,157*s,423-12*k),6,5)
    bar(M,(-69,143*s,454),(-93,170*s,432),9)
    bar(M,(-93,170*s,432),(-149,169*s,432),8)
    rod(B,(-147,149*s,432),(-147,173*s,432),7)
    cable((-75,s*96,435),(-73,s*134,336),(-125,s*36,438),6)

for s,side in ((-1,'L'),(1,'R')):
    # Knee projects forward, heel actuator runs down the reverse slope.
    pivot('Thigh'+side,'Hip',-25,80*s,455)
    zplate(B,15,(-25,80*s,461,88,92),(18,92*s,351,88,85),(75,109*s,260,67,64))
    zplate(S,16,(4,80*s,438,88,105),(41,96*s,378,113,116),(78,105*s,303,72,89))
    zplate(I,9,(48,82*s,436,33,90),(86,97*s,378,42,110),(109,111*s,321,20,75))
    zplate(R,7,(95,99*s,368,34,110),(100,101*s,354,31,105))
    for offset in (-32,32):
        ram((-54,80*s+offset,439),(51,109*s+offset,255),11)
    ram((-5,130*s,413),(65,159*s,272),10)
    for q in (-17,17):
        ram((-27,s*80+q,399),(11,s*98+q,284),8)
    box(B,(107,97*s,387),(11,58,30),4)
    box(S,(113,97*s,387),(6,47,21))
    box(Y,(117,97*s,387),(3,20,4))
    axle(75,109*s,260,105,46)
    pivot('Shin'+side,'Thigh'+side,75,109*s,260)
    zplate(B,10,(73,109*s,264,82,75),(11,125*s,161,91,81),(-30,130*s,65,67,77))
    zplate(I,14,(110,109*s,306,69,100),(126,110*s,259,83,121),(76,117*s,199,62,94))
    zplate(S,9,(114,109*s,318,30,76),(164,111*s,261,19,83),(103,118*s,211,24,64))
    zplate(S,12,(61,116*s,223,77,87),(44,124*s,167,88,102),(11,130*s,74,55,82))
    for k in range(3):
        box(B,(87-5*k,s*125,180-13*k),(16,68,6))
    zplate(S,13,(12,113*s,236,68,90),(-58,123*s,175,118,110),(-59,126*s,118,81,92))
    zplate(I,8,(-10,115*s,229,46,93),(-91,123*s,176,66,113),(-84,127*s,141,56,101))
    zplate(R,5,(-82,122*s,188,60,111),(-95,123*s,174,65,114))
    box(B,(-97,125*s,143),(39,66,41),6)
    grate(-117,125*s,141,55,32,3)
    # Auxiliary calf thrusters and the protector vanes.
    rod(B,(-77,125*s,173),(-152,125*s,129),27,12,31)
    rod(M,(-122,125*s,147),(-134,125*s,140),31,12)
    rod(S,(-152,125*s,129),(-163,125*s,123),29,12)
    rod(B,(-163,125*s,123),(-166,125*s,121),25,12)
    rod(H,(-166,125*s,121),(-169,125*s,119),17,12)
    rod(B,(-169,125*s,119),(-172,125*s,117),10,12)
    for k in (-1,1):
        y=125*s+k*42
        zplate(S,4,(-77,y,193,35,12),(-127,y,151,85,14),(-152,y,95,39,7))
        rod(B,(-89,y,149),(-89,y+9*k,149),10)
        rod(M,(-89,y+9*k,149),(-89,y+11*k,149),6,6)
    box(S,(-52,180*s,169),(58,17,48),7)
    bar(B,(-77,191*s,188),(-40,191*s,138),6)
    axle(106,161*s,248,18,29)
    ram((102,164*s,240),(45,181*s,159),8)
    box(S,(79,127*s,135),(38,58,41),6)
    grate(99,127*s,136,48,35,4,1)
    box(I,(78,127*s,111),(33,57,9))
    bar(B,(163,88*s,276),(163,126*s,276),6,8)
    bar(Y,(168,94*s,273),(168,120*s,273),4,5)
    for k in (-1,1):
        ram((40,115*s+k*51,223),(-31,130*s+k*51,64),10)
    axle(-30,130*s,65,122,38)
    pivot('Foot'+side,'Shin'+side,-30,130*s,65)
    for x,w in ((-75,119),(69,158)):
        box(B,(x,130*s,12),(w,114,24),9)
        for i in range(4):
            box(S,(x+w*(i-1.5)/4,130*s,11),(w*.14,119,14))
    box(S,(-32,130*s,36),(155,98,50),13)
    xplate(S,9,(-142,130*s,39,98,41),(-75,130*s,50,110,59),(-45,130*s,39,73,50))
    for k in (-1,1):
        y=130*s+k*29
        xplate(I,8,(1,y,44,50,50),(48,y,49,56,60),(144,y,34,52,31),(155,y,26,42,13))
    bar(B,(28,130*s,79),(111,130*s,50),75,9)
    for k in range(4):
        box(M,(39+18*k,130*s,84-k*6),(7,79,7))
    axle(31,175*s,44,28,21)
    box(Y,(-143,130*s,41),(4,54,7))

# Armoured pilot pod with a breast-mounted ranging cluster.
pivot('Torso','Hip',-20,0,507)
zplate(B,27,(-20,0,517,139,146),(-24,0,592,183,191),(-37,0,713,208,255),(-34,0,778,187,239))
box(S,(-11,0,712),(139,374,115),26)
xplate(S,23,(2,0,684,261,196),(84,0,685,229,175),(162,0,659,120,107),(190,0,641,91,59))
xplate(I,17,(29,0,751,166,83),(96,0,733,136,97),(175,0,691,88,67),(197,0,669,77,31))
xplate(B,8,(14,0,573,76,69),(125,0,598,94,73),(192,0,624,70,55))
eye(189,-10,628,17)
eye(191,21,632,7)
eye(191,19,612,5)
# Access lid and its pair of recessed latches.
bar(B,(69,0,794),(181,0,726),63,9)
bar(I,(74,0,796),(166,0,740),57,8)
for s in (-1,1):
    bar(B,(117,24*s,774),(139,24*s,761),7,7)
    bar(M,(118,24*s,776),(134,24*s,767),4,7)
    rod(S,(160,14*s,743),(160,14*s,739),4,6)
bar(R,(154,-9,752),(154,9,752),5)
for s in (-1,1):
    for k in range(3):
        bar(S,(47,74*s,544+k*27),(131,51*s,583+k*25),54,16)
    xplate(I,14,(-82,s*103,749,110,108),(26,s*120,742,95,121),(134,s*86,681,53,84))
    xplate(B,8,(63,99*s,689,70,97),(153,s*72,648,54,55))
    grate(154,s*72,648,45,37,4,1)
    axle(139,98*s,678,27,20)
    bar(B,(40,131*s,785),(102,109*s,744),15,8)
    for xx in range(4):
        bar(M,(39+15*xx,(126-5*xx)*s,790-10*xx),(43+15*xx,(141-5*xx)*s,785-10*xx),5)
    ram((-23,82*s,540),(-63,145*s,692),14)
    # Twin vectored engines and radiator shoulders.
    box(B,(-136,97*s,681),(119,118,186),16)
    xplate(S,14,(-103,97*s,644,133,149),(-204,97*s,642,146,131),(-241,97*s,621,129,98))
    box(I,(-175,97*s,721),(139,110,107),16)
    box(S,(-179,97*s,774),(68,94,21),7)
    grate(-246,97*s,734,84,59,6)
    box(B,(-244,97*s,693),(9,94,14))
    box(E,(-250,97*s,694),(5,52,5))
    for xx in (-156,-206):
        box(B,(xx,97*s,720),(9,115,117))
    for y in (38,155):
        ram((-119,y*s,756),(-231,y*s,648),10)
    def bell(a,b,r,t,mat):
        rod(mat,(a,97*s,620),(b,97*s,620),r,24,t)
    bell(-180,-241,63,61,B)
    bell(-224,-242,60,64,M)
    bell(-242,-267,57,57,S)
    bell(-267,-271,58,59,M)
    bell(-271,-273,55,54,B)
    bell(-273,-274,46,43,H)
    bell(-274,-276,37,36,B)
    bell(-276,-278,31,26,S)
    bell(-278,-279,23,22,H)
    for j in range(12):
        a=j*pi/6
        def vane(r,x,delta=0):
            return (x,97*s+r*sin(a+delta),620+r*cos(a+delta))
        loft([ [vane(r,x,-d),vane(r+thick,x,-d),vane(r+thick,x,d),vane(r,x,d)]
               for r,x,d,thick in [(56,-236,.24,5),(55,-269,.24,11),
                                   (47,-293,.22,10),(43,-302,.21,5)] ],[S,B,S],M)
        bar(M,vane(62,-265),vane(54,-294),6)
        bar(B,vane(15,-282,-.18),vane(37,-276,.12),4)
    bell(-279,-285,14,9,B)
    # Breather conduits, fasteners and serial rail.
    for i in (-1,1):
        cable((-197,(93+i*27)*s,774),(-270,(97+i*64)*s,818),(-242,(97+i*53)*s,668),5)
        rod(M,(-245,(97+i*46)*s,754),(-252,(97+i*46)*s,754),4,6)
        rod(M,(-245,(97+i*46)*s,709),(-252,(97+i*46)*s,709),4,6)
        for j in (0,1):
            box(S,(-249,(97+i*(36+9*j))*s,694),(7,4,10))
    box(B,(-208,159*s,734),(51,11,57),5)
    for x in (-226,-214,-202,-190):
        bar(M,(x,165*s,756),(x+5,165*s,715),5)
    # External feed lines, armoured collars and engine guards.
    bar(S,(-102,139*s,628),(-217,170*s,547),36,44)
    ram((-70,116*s,546),(-235,157*s,565),12)
    rod(M,(-151,30*s,765),(-195,31*s,816),8)
    rod(M,(-195,31*s,816),(-209,63*s,769),8)
box(S,(-173,0,691),(103,75,245),14)
box(B,(-207,0,699),(68,58,195),9)
grate(-243,0,741,46,86,8)
box(R,(-243,0,678),(13,55,24))
box(E,(-251,0,676),(5,37,9))
for k in (-1,1):
    ram((-238,19*k,664),(-124,19*k,498),9)

# Six-round over-shoulder cassette and twin long-range whip antennae.
bar(B,(-162,-102,717),(-117,-193,867),73,71)
axle(-112,-169,836,151,39)
xplate(S,10,(-257,-193,857,104,91),(-215,-193,862,133,105),(50,-193,862,130,97))
box(B,(56,-193,860),(21,123,94),7)
for y in (-232,-193,-154):
    for z in (840,880):
        rod(M,(65,y,z),(70,y,z),17,12)
        rod(B,(70,y,z),(74,y,z),14,12)
        rod(R,(74,y,z),(79,y,z),10,10,5)
        rod(S,(-250,y,z),(-263,y,z),15,12)
        rod(B,(-263,y,z),(-266,y,z),11,10)
for x in (-194,-32):
    box(B,(x,-193,859),(18,141,110),4)
    for y in (-139,-247):
        box(M,(x,y,910),(24,17,7))
        rod(B,(x,y,912),(x,y,914),6,6)
for y in (-265,-121):
    box(S,(-108,y,858),(143,9,75),4)
    box(R,(-110,y,842),(128,12,11))
    for i in range(6):
        bar(B,(-164+19*i,y,884),(-174+19*i,y,855),14,7)
    box(M,(-207,y,842),(33,14,17),4)
    box(Y,(-207,y,842),(20,16,7))
for y in (-253,-133):
    bar(B,(-184,y,800),(-231,y,840),10,21)
    ram((-92,y,785),(-177,y,831),8)
for y in (-233,-193,-153):
    box(B,(-113,y,914),(122,20,.8))
for y in (72,131):
    rod(B,(-169,y,767),(-180,y,803),9)
    rod(S,(-180,y,803),(-216,y,914 if y==72 else 876),3,6,1.5)

pivot('Head','Torso',45,0,799)
rod(B,(45,0,741),(45,0,830),42)
xplate(S,14,(-22,0,818,80,61),(31,0,824,119,96),(102,0,809,107,66),(127,0,805,75,40))
xplate(B,8,(89,0,810,85,60),(127,0,801,79,49))
eye(126,0,804,14)
for s in (-1,1):
    xplate(I,6,(-32,41*s,840,29,64),(41,49*s,843,36,64),(126,40*s,827,23,38),(144,36*s,809,15,17))
    eye(128,25*s,799,5)
    rod(B,(19,59*s,835),(-19,72*s,908),5,6,1.5)
    axle(28,48*s,818,51,25)
xplate(I,5,(-21,0,853,57,24),(57,0,864,68,32),(144,0,831,67,17))
box(B,(-19,0,829),(25,76,47),6)
grate(-33,0,831,64,28,4)
for s in (-1,1):
    bar(S,(3,s*53,865),(98,s*48,845),9,7)
    bar(B,(63,s*17,879),(113,s*17,858),13,8)
    box(B,(107,s*60,826),(39,7,20),4)
    for j in (0,1,2):
        box(M,(95+j*11,s*65,826),(4,5,14))
    bar(B,(121,s*27,782),(144,s*34,817),10,8)
    box(E,(141,s*33,810),(6,9,5))

def stencil(x,y,z,d):
    """Fleet number, guides and a serial field on the outer plate."""
    def mark(u,v,w,h,m=I):
        box(m,(x+d*u,y,z+v),(w,1.4,h))
    for v in (-15,15):
        mark(-12,v,18,4)
    for u in (-21,-3):
        mark(u,0,4,34)
    mark(13,15,19,4)
    bar(I,(x+21*d,y,z+13),(x+8*d,y,z-16),1.5,4)
    mark(-29,0,2,34,R)
    for i in range(4):
        mark(-43,14-5*i,16 if i<2 else 10,2)
    mark(-42,-12,19,6,Y)

for s,side in ((-1,'L'),(1,'R')):
    pivot('Arm'+side,'Torso',0,s*201,714)
    axle(0,187*s,714,132,53)
    zplate(B,11,(1,208*s,725,90,92),(12,216*s,646,72,68),(35,225*s,578,60,58))
    zplate(S,8,(36,215*s,688,61,91),(59,220*s,644,52,84),(63,225*s,591,36,64))
    for k in (-1,1):
        ram((-36,211*s+32*k,715),(14,224*s+30*k,576),10)
    axle(35,225*s,578,102,34)
    # Asymmetric cowlings. The left shoulder clears the launch box.
    xplate(S,18,(-113,235*s,717,96,82),(-67,228*s,730,145,112),
           (75,228*s,724,138,117),(162,228*s,677,106,82))
    xplate(I,15,(-114,236*s,746,106,54),(-58,229*s,767,141,61),
           (65,229*s,759,140,66),(174,232*s,702,98,49),(184,232*s,682,87,26))
    xplate(S,8,(-105,292*s,706,33,78),(-59,294*s,720,39,101),
           (65,294*s,705,39,92),(129,278*s,672,24,62))
    # Side access plate with a hydraulic latch and exposed recessed bolts.
    box(S,(5,314*s,726),(115,7,66),6)
    stencil(11,318*s,726,-s)
    for x in (-45,55):
        for z in (702,750):
            rod(B,(x,317*s,z),(x,321*s,z),3.7,6)
    axle(-77,s*299,688,32,23)
    xplate(B,8,(110,234*s,695,91,79),(174,231*s,655,80,59))
    grate(177,230*s,658,63,30,3,1)
    box(B,(-101,s*236,702),(48,90,76),7)
    grate(-126,236*s,706,78,44,4)
    box(E,(-128,259*s,674),(8,23,5))
    for y in (196,272):
        box(S,(1,s*y,794),(68,9,12))
    # Identification bands swept along the plating.
    xplate(R,17,(74,s*229,754,140,66),(92,s*230,745,133,64))
    xplate(R,17,(100,s*230,741,130,63),(107,s*230,738,127,62))
    # Forward sensor rail, lifting eyes and crossed shoulder tie-bars.
    bar(B,(111,232*s,767),(174,232*s,729),54,8)
    for k in range(6):
        bar(M if k in (0,5) else S,(115+10*k,211*s,769-6*k),
            (115+10*k,253*s,769-6*k),5,5)
    box(B,(184,232*s,681),(14,74,25),3)
    for k in (215,247):
        eye(190,k*s,681,5,H if s>0 else E)
    rod(S,(-123,279*s,735),(-134,279*s,735),14)
    rod(M,(-134,279*s,735),(-136,279*s,735),9,6)
    bar(M,(-94,178*s,679),(-121,179*s,726),10)
    bar(B,(-82,265*s,648),(-122,271*s,721),12)
    cable((6,242*s,596),(-117,239*s,582),(-91,241*s,674),7)
    cable((-8,257*s,617),(-111,257*s,589),(-76,257*s,685),5)
    if s>0:
        # Sweep antenna on a hinged, counterweighted mast.
        box(B,(-36,245,793),(93,89,24),8)
        bar(S,(-41,245,780),(-82,245,863),44,41)
        axle(-48,253,802,90,24)
        xplate(S,7,(-173,245,857,75,28),(-126,245,857,83,51),(5,245,852,67,47),(43,245,851,51,31))
        box(B,(39,245,850),(14,56,32),5)
        eye(44,235,850,9)
        eye(44,259,850,5)
        grate(-176,245,856,52,22,3)
        for k in range(5):
            bar(B,(-125+15*k,285,840),(-132+15*k,285,869),6,9)
        box(R,(-26,245,852),(19,78,51),4)
        box(E,(-170,245,877),(11,22,4))
        box(S,(-168,245,873),(13,28,6))
        bar(M,(-67,274,817),(-147,274,837),8)
        bar(M,(-67,221,817),(-147,221,837),8)
        cable((-52,230,803),(-190,199,768),(-154,238,853))
    pivot('Fore'+side,'Arm'+side,35,s*225,578)
    xplate(B,10,(24,s*225,578,74,61),(78,s*227,559,86,77),(176,s*229,521,55,43))
    xplate(S,12,(16,s*247,578,79,74),(55,s*248,580,115,99),(131,s*244,550,99,87),(160,s*233,530,79,61))
    xplate(I,9,(21,s*253,599,86,55),(47,s*257,605,106,68),(134,s*252,566,85,62),(160,s*246,543,55,48))
    for k in range(4):
        box(B,(54+17*k,310*s-3*k*s,606-8*k),(9,11,22))
    xplate(S,6,(11,251*s,609,33,41),(101,247*s,613,47,38),(132,246*s,591,44,21))
    bar(M,(26,s*251,630),(111,s*247,624),16,7)
    box(Y,(50,251*s,635),(18,17,7))
    box(B,(77,251*s,634),(23,17,6))
    ram((8,s*191,574),(158,s*200,510),9)
    rod(B,(138,231*s,534),(197,231*s,505),32,12)
    rod(M,(153,231*s,526),(169,231*s,519),35,12)
    box(S,(198,230*s,505),(60,72,59),10)
    if s==-1:
        # Insulated demolition gauntlet folds over the winch drive.
        xplate(S,9,(-64,-324,538,23,41),(-2,-324,570,51,132),
               (91,-324,549,52,118),(156,-323,517,33,71),(174,-323,484,20,26))
        xplate(I,7,(-56,-340,550,14,29),(16,-347,584,22,111),
               (89,-346,562,18,93),(163,-337,510,15,52))
        xplate(R,7,(-11,-345,570,23,88),(9,-347,582,23,108))
        xplate(R,7,(-28,-345,563,22,68),(-21,-345,565,23,75))
        axle(43,-351,581,31,32)
        for k in range(4):
            bar(B,(93+13*k,-351+2*k,574-8*k),(81+13*k,-351+2*k,539-8*k),14,7)
        bar(B,(-46,-333,519),(59,-335,494),22,14)
        bar(M,(59,-335,494),(161,-322,480),16,12)
        ram((-38,-299,552),(94,-264,515),12)
        # Folding pincers. Three armoured hooked digits and an opposed thumb.
        for y in (-257,-235,-213):
            axle(218,y,518,18,12)
            bar(S,(218,y,518),(253,y,490),18,22)
            axle(253,y,490,17,11)
            bar(M,(253,y,490),(246,y,451),14,18)
            axle(246,y,450,16,9)
            bar(B,(246,y,450),(222,y,432),13,14)
            rod(S,(222,y,432),(202,y,426),10,6,3)
            bar(M,(216,y,531),(255,y,502),9,5)
        bar(B,(188,-204,502),(166,-211,464),25)
        axle(166,-211,464,32,15)
        bar(S,(166,-211,464),(182,-221,437),21,19)
        rod(S,(182,-221,437),(205,-225,432),12,7,3)
        # Winch cable and cutting lamp.
        axle(39,-284,570,68,37)
        eye(223,-218,520,6,H)
        box(Y,(191,-267,508),(26,4,10))
    else:
        for i in range(4):
            box(B,(174+i*16,235,484),(14,74,37),3)
        # Long industrial nail cannon. Underbarrel recoil system and feed box.
        xplate(B,11,(-33,250,476,58,54),(37,250,483,72,105),
               (163,250,481,74,90),(307,250,488,57,73))
        xplate(S,7,(-63,250,478,58,66),(-32,250,478,69,87),
               (108,250,478,87,84),(144,250,478,73,74))
        grate(-64,250,479,47,53,5)
        box(R,(-11,250,479),(26,90,88),6)
        xplate(S,5,(-48,289,480,19,47),(-31,291,481,28,65),
               (83,291,480,28,67),(115,288,470,20,37))
        stencil(19,305.4,480,-1)
        bar(M,(-52,275,511),(-19,275,543),9)
        bar(B,(-19,275,543),(74,275,543),12)
        bar(M,(74,275,543),(101,275,506),9)
        axle(126,279,471,51,29)
        box(S,(84,250,400),(84,78,114),8)
        for j in range(4):
            box(B,(54+j*19,290,405),(9,6,72))
        box(Y,(84,250,364),(84,81,9))
        grate(41,250,396,63,37,4)
        box(B,(84,250,346),(95,87,17),5)
        ram((151,288,461),(184,289,435),9)
        ram((151,211,461),(184,212,435),9)
        box(M,(218,250,478),(105,80,60),9)
        xplate(S,9,(237,250,493,91,80),(317,250,493,87,89),(388,250,490,63,64))
        for j in range(7):
            box(B,(251+j*14,293,493),(7,9,51))
        box(B,(318,250,529),(138,35,19))
        for j in range(10):
            box(M,(257+j*12,250,541),(6,29,7))
        rod(B,(377,250,488),(576,250,488),22,14)
        for yy in (225,275):
            rod(M,(361,yy,488),(508,yy,488),5,8)
        for x in (395,409,423,437):
            rod(S,(x,250,488),(x+7,250,488),28,12)
        xplate(S,10,(501,250,488,66,61),(533,250,488,84,73),(575,250,488,76,65))
        for x in (531,548,565):
            box(B,(x,289,488),(10,10,39))
        rod(M,(575,250,488),(582,250,488),28,12)
        rod(B,(582,250,488),(585,250,488),21,12)
        box(R,(528,250,488),(13,83,73),8)
        rod(S,(387,250,487),(398,250,487),36,12)
        ram((190,250,430),(439,250,451),12)
        box(Y,(278,250,452),(42,92,10))

# Field conversion. These are modular bolt-ons, on the same rigid pivots.
def refit(name):
    global origin,mesh
    _,origin,mesh=parts[name]

def rivet(p,normal,r=4):
    p,n=V(p),V(normal).normalized()
    rod(B,p-n*3,p+n,r,8)
    rod(M,p+n,p+n*3,r*.71,6)
    rod(B,p+n*3,p+n*3.4,r*.27,6)

def fin(mat, a,b,w,h,c=4):
    u,v=frame(a,b)
    pts=[]
    for t,f in ((0,.64),(.14,1),(.74,.82),(1,.23)):
        pts.append([V(a).lerp(V(b),t)+u*i+v*j for i,j in rect(w*f,h*f,c)])
    loft(pts,mat)

def hydraulic(a,b,r):
    p=lambda k: V(a).lerp(V(b),k)
    ram(a,b,r)
    for t in (.24,.39,.53,.89):
        rod(G if t==.53 else B,p(t),p(t+.03),r*1.15,12)

refit('Hip')
for s in (-1,1):
    # Debris skirt with articulated dust seals, catch plates and radiator flaps.
    for j in range(3):
        x=-127-8*j
        z=491-38*j
        xplate(S if j!=1 else B,7,(x+24,s*69,z,78,35),(x-17,s*62,z-12,103,32),
               (x-38,s*58,z-27,78,8))
        rod(M,(x-12,s*19,z-3),(x-12,s*115,z-3),4,8)
    bar(O,(-153,s*30,486),(-180,s*29,384),12,16)
    cable((-97,125*s,473),(-234,141*s,530),(-179,117*s,394),5)
    cable((-89,141*s,472),(-224,158*s,481),(-153,122*s,390),7)
    zplate(B,7,(50,65*s,495,55,65),(90,77*s,437,48,83),(117,91*s,360,38,63))
    zplate(S,6,(73,68*s,492,31,50),(106,85*s,447,44,71),(138,92*s,374,12,57))
    bar(G,(97,60*s,458),(125,73*s,411),6,9)
    rivet((128,s*91,445),(1,0,0))

for s,side in ((-1,'L'),(1,'R')):
    refit('Thigh'+side)
    box(S,(24,134*s,396),(79,43,89),15)
    axle(5,s*151,409,18,35)
    bar(B,(-13,168*s,432),(65,166*s,363),32,21)
    for j in range(4):
        v=19*j
        bar(S,(v-23,176*s,428-v),(v+8,176*s,455-v),7)
    cable((-19,115*s,429),(-105,162*s,309),(38,142*s,300),8)
    cable((-23,87*s,420),(-104,123*s,311),(44,110*s,286),5)
    hydraulic((-52,70*s,420),(63,56*s,263),8)
    rod(G,(10,138*s,321),(67,167*s,283),12,10)
    bar(B,(66,168*s,286),(89,164*s,251),29)
    refit('Shin'+side)
    # Forked breaching knee. Long backward shin blade protects the foot jets.
    zplate(B,11,(121,113*s,352,38,55),(162,117*s,277,45,87),(94,125*s,183,33,70))
    zplate(S,9,(149,116*s,354,24,73),(182,117*s,274,40,103),(116,122*s,203,30,61))
    zplate(M,6,(137,117*s,326,69,34),(189,117*s,278,36,42),(145,122*s,222,19,27))
    for k in (-1,1):
        fin(S,(122,s*120+k*47,248),(126,s*110+k*44,340),27,27)
        rod(O,(183,s*117+k*28,292),(194,s*117+k*28,279),8,8)
        rivet((193,s*117+k*28,281),(1,0,.1),6)
    axle(94,165*s,252,31,40)
    hydraulic((113,177*s,248),(55,194*s,114),8)
    bar(B,(54,182*s,121),(-5,150*s,96),24,18)
    for j in range(3):
        fin(S if j!=1 else O,(100-j*11,127*s,207-j*27),
            (132-j*15,130*s,174-j*25),63-6*j,23)
    zplate(B,9,(-38,150*s,227,97,83),(-118,151*s,170,106,91),(-161,148*s,152,54,81))
    zplate(S,11,(-59,159*s,252,65,64),(-135,152*s,189,132,93),(-168,149*s,157,81,71))
    fin(I,(-15,167*s,206),(-199,161*s,240),55,41)
    fin(S,(-19,180*s,180),(-200,177*s,208),51,32)
    box(B,(-123,189*s,197),(54,20,29),6)
    bar(R,(-141,201*s,197),(-113,201*s,199),5)
    axle(-59,175*s,203,33,26)
    cable((-43,192*s,170),(-124,221*s,66),(-155,172*s,133),5)
    cable((-29,178*s,162),(-89,218*s,60),(-133,176*s,129),7)
    for k in (-1,1):
        bar(M,(-150,125*s+38*k,145),(-178,125*s+24*k,107),7)
    refit('Foot'+side)
    # Sawtooth ground anchors and overlapping metal toe caps.
    for k in (-1,1):
        y=s*130+k*34
        xplate(S,6,(72,y,49,56,48),(134,y,43,59,47),(182,y,15,48,24))
        xplate(M,3,(162,y,25,46,32),(193,y,8,44,13))
        box(B,(112,y,63),(54,30,13),4)
        for j in range(4):
            box(S,(89+j*12,y,73-2*j),(6,41,9))
        xplate(B,6,(-94,y,32,48,49),(-151,y,30,47,47),(-177,y,13,41,23))
        bar(M,(-132,y,58),(-168,y,27),26,12)
        fin(S,(-97,y,34),(-121,y,88),22,29)
    axle(-97,s*179,39,30,29)
    bar(B,(-92,181*s,20),(77,181*s,20),24,22)
    for x in (-64,-28,8,44):
        box(M,(x,192*s,21),(8,9,25))

refit('Torso')
# Raised pilot mantlet. Axial, split armour projects beyond the chest.
xplate(S,9,(69,0,700,127,99),(133,0,692,133,97),(203,0,660,84,53),
       (234,0,645,72,34))
xplate(B,6,(124,0,630,95,68),(216,0,626,93,58),(247,0,631,63,29))
eye(246,0,630,10)
box(M,(237,0,648),(14,59,8))
for s in (-1,1):
    xplate(S,11,(-6,s*117,749,114,109),(65,s*117,736,122,107),
           (175,s*90,662,69,95),(205,s*69,606,54,54))
    xplate(B,7,(71,s*78,715,47,92),(197,s*63,669,36,61),(226,s*51,627,24,31))
    bar(M,(66,s*90,776),(175,s*69,699),21,9)
    rivet((166,s*69,707),(1,0,1),7)
    xplate(I if s<0 else S,7,(-1,146*s,770,73,72),(49,157*s,759,73,84),
           (131,125*s,710,48,52),(196,93*s,639,23,29))
    box(B,(201,69*s,616),(23,38,63),5)
    grate(214,69*s,618,32,53,5,1)
    hydraulic((19,139*s,618),(181,98*s,587),11)
    bar(B,(94,75*s,517),(181,85*s,595),47,37)
    cable((179,94*s,612),(92,147*s,477),(-14,113*s,577),9)
    cable((172,107*s,627),(75,167*s,500),(-31,119*s,579),6)
    # Layered engine fairing. Aggressively sloped, with exposed heat braid.
    xplate(S,12,(-73,150*s,663,79,145),(-211,172*s,659,66,168),(-267,159*s,611,36,103))
    for j in range(3):
        y=s*(190+j*5)
        xplate(B if j==0 else S,6,(-64,y,707-41*j,27,47),(-175,y,724-41*j,40,71),
            (-273,s*185,679-35*j,19,25))
    cable((-117,154*s,742),(-242,253*s,805),(-253,165*s,602),8)
    cable((-126,166*s,721),(-247,229*s,751),(-254,166*s,569),5)
    hydraulic((-142,214*s,687),(-256,201*s,602),10)
    axle(-166,199*s,658,55,41)
    bar(B,(-191,s*140,569),(-232,s*164,517),55,78)
    rod(M,(-211,173*s,556),(-249,175*s,520),37,12,32)
    rod(B,(-243,174*s,527),(-256,175*s,514),37,12,42)
    rod(H,(-256,175*s,514),(-259,175*s,511),31,12)
    rod(B,(-259,175*s,511),(-262,175*s,508),19,12)
    for j in range(10):
        t=pi*j/5
        bar(S,(-235+22*cos(t),175*s+32*sin(t),532-22*cos(t)),
            (-266+26*cos(t),175*s+37*sin(t),507-26*cos(t)),9)
    # Vent covers and armoured cable ferrules above the turbine.
    fin(I if s<0 else S,(-204,101*s,768),(-278,104*s,751),100,25)
    bar(B,(-274,101*s,718),(-274,101*s,761),61,16)
    for x in (75,85,95,105,115,125):
        bar(M,(-276,s*x,761),(-255,s*x,713),6,6)
    for j in (-1,1):
        y=99*s+47*j
        bar(S,(-259,y,728),(-264,y,683),8)
        rivet((-262,y,711),(-1,0,0),4)
        cable((-255,y,689),(-295,y+j*12,800),(-165,y+j*10,760),6)
    for y in (20,40):
        cable((-234,s*y,685),(-324,s*y,647),(-208,s*y,504),6)
    box(B,(-250,23*s,587),(34,36,87),7)
    for j in range(4):
        box(G,(-271,23*s,561+17*j),(12,21,5))
    hydraulic((-261,56*s,585),(-171,42*s,481),8)

# Shoulder missile cassette recoil buffer, protective rails and flex feed.
for y in (-133,-253):
    bar(M,(-237,y,902),(41,y,902),13,8)
    bar(B,(-244,y,819),(54,y,819),14,9)
    for x in (-214,-52,20):
        rivet((x,y,906),(0,0,1))
    fin(S,(-284,y,857),(-218,y,852),32,98)
for k in (-1,1):
    cable((-211,-90+k*13,717),(-348,-171,836),(-247,-205+k*29,849),8)
box(B,(-105,-188,912),(116,74,4))
for j in range(9):
    box(S,(-155+12*j,-188,914),(6,67,1))

refit('Head')
# Narrow hood over the ranging lens, residual optics on the jaw and fins.
xplate(S,5,(-47,0,850,88,53),(27,0,868,91,56),(97,0,851,84,43),(157,0,821,78,21))
xplate(B,5,(57,0,821,91,56),(122,0,814,89,41),(149,0,810,75,27))
eye(149,-9,807,10)
eye(150,13,810,6)
eye(151,24,804,4)
for s in (-1,1):
    xplate(S,5,(-29,57*s,839,31,64),(42,68*s,829,48,89),
           (103,64*s,805,28,51),(159,46*s,785,17,31))
    xplate(M,3,(52,54*s,849,26,18),(157,41*s,814,13,9))
    axle(29,79*s,828,33,25)
    cable((3,79*s,830),(-65,99*s,796),(9,38*s,776),6)
    fin(S,(68,70*s,854),(-73,96*s,899 if s>0 else 875),23,29)
    bar(B,(-53,46*s,814),(-54,52*s,852),16,24)
    box(E,(-65,51*s,838),(6,12,5))
    bar(B,(40,70*s,845),(57,80*s,881),9)
    rod(M,(56,s*80,875),(18,s*87,906),2,6)

for s,side in ((-1,'L'),(1,'R')):
    refit('Arm'+side)
    # The right pauldron is swept further back to clear the recoiling rifle.
    xplate(B,14,(-164,311*s,724,82,54),(-96,304*s,740,115,126),
           (65,304*s,711,123,118),(157,299*s,679,70,66))
    xplate(S,13,(-174,312*s,762,66,45),(-84,313*s,777,89,113),
           (44,316*s,758,111,117),(122,311*s,707,74,91),(213,287*s,634,36,31))
    xplate(I if s<0 else S,9,(-157,327*s,769,76,67),(-88,343*s,803,83,92),
           (35,351*s,771,75,109),(155,336*s,689,54,78),(220,299*s,623,21,31))
    xplate(B,8,(-205,277*s,708,66,65),(-103,283*s,731,75,114),
           (22,287*s,747,53,116))
    grate(-208,277*s,705,53,47,5)
    # Forward ram shield with separated louvres and heavy locking trunnion.
    xplate(S,7,(74,188*s,728,49,110),(153,194*s,689,68,107),(211,193*s,639,47,70))
    grate(214,193*s,649,42,51,5,1)
    xplate(B,6,(109,248*s,708,77,98),(182,243*s,681,81,83),(209,233*s,625,63,52))
    xplate(S,4,(98,228*s,759,59,39),(183,232*s,700,55,44),(225,227*s,649,51,29))
    for j in range(4):
        x=120+j*18
        bar(M,(x,210*s,769-j*13),(x+5,248*s,766-j*13),7)
    bar(M,(218,208*s,655),(224,248*s,650),8)
    box(S,(203,235*s,625),(24,35,38),5)
    eye(210,235*s,625,11,H if s>0 else E)
    bar(O,(126,164*s,751),(197,158*s,664),12,9)
    for j in (-1,1):
        p=223+j*18
        rivet((223,p*s,650),(1,0,0),5)
    # Side service bay. Stamp plates carry the unit ID at true reading size.
    box(B,(-8,375*s,724),(124,35,88),10)
    box(S,(-9,395*s,726),(114,12,69),6)
    stencil(-8,401.4*s,726,-s)
    for x in (-57,40):
        for z in (703,749):
            rivet((x,401*s,z),(0,s,0))
    axle(-107,359*s,745,65,52)
    axle(82,360*s,707,54,38)
    hydraulic((-97,375*s,696),(103,365*s,668),8)
    cable((-124,333*s,726),(-129,405*s,565),(51,349*s,676),7)
    cable((-99,355*s,723),(-71,412*s,547),(53,339*s,678),5)
    cable((-126,268*s,705),(-205,318*s,547),(7,235*s,632),8)
    bar(B,(-143,288*s,674),(-173,268*s,760),20,21)
    box(S,(-166,293*s,673),(38,50,15),4)
    box(E,(-186,293*s,673),(12,36,6))
    for j in range(3):
        fin(S if j!=2 else R,(-57,366*s,818-16*j),(59,370*s,788-16*j),22,12)
    if s<0:
        fin(B,(-177,-329,793),(-193,-361,889),44,39)
        fin(S,(-122,-333,802),(-178,-334,890),70,35)
        rod(B,(-139,-342,824),(-164,-348,881),12)
        fin(S,(21,-367,752),(173,-356,673),24,28)
        hydraulic((-166,-338,826),(-81,-382,769),9)
    else:
        fin(S,(-77,336,773),(-278,328,820),82,84)
        fin(M,(-109,343,756),(-294,302,789),39,28)
        cable((-184,245,758),(-284,206,804),(-202,329,809),6)
        rod(M,(-92,315,843),(-43,302,816),12)
    refit('Fore'+side)
    cable((38,295*s,619),(81,367*s,630),(193,287*s,494),8)
    hydraulic((4,292*s,596),(148,277*s,551),12)
    cable((7,175*s,563),(61,159*s,472),(153,207*s,497),6)
    axle(33,300*s,578,36,35)

refit('ForeL')
# Pile shear rails run on either side of the utility claw.
xplate(B,8,(-88,-352,548,25,41),(1,-361,571,40,128),(163,-351,537,35,91),(213,-332,493,34,37))
for y in (-311,-382):
    xplate(S if y==-382 else O,6,(-73,y,553,29,49),(44,y,558,41,94),
           (158,y,526,39,77),(289,y,453,24,32),(337,y,413,13,16))
    bar(M,(159,y,510),(347,y,396),15,19)
    bar(B,(114,y,517),(266,y,463),22,28)
    rod(M,(206,y,474),(333,y,415),8)
    hydraulic((21,y,577),(221,y,499),14)
    fin(M,(297,y,441),(350,y,384),25,21)
    box(Y,(25,y,561),(49,47,9))
axle(29,-386,562,51,46)
box(S,(161,-338,526),(41,83,32),5)
bar(B,(59,-272,544),(94,-366,537),41)
fin(S,(53,-385,613),(259,-386,506),29,41)
bar(R,(114,-404,583),(138,-404,569),8)
cable((94,-297,600),(143,-444,669),(221,-365,473),7)
refit('ForeR')
# Heat bleed sleeves on the accelerator and a recessed incandescent bore.
for j in range(9):
    x=383+j*13
    rod(W,(x,250,488),(x+7,250,488),29,16)
    rod(B,(x+7,250,488),(x+10,250,488),32,16)
for k in (-1,1):
    y=250+34*k
    xplate(S,6,(272,y,491,19,68),(348,y,489,29,81),(443,y,496,21,59),(494,y,489,16,39))
    for j in range(7):
        x=334+j*19
        bar(B,(x,y+13*k,469),(x+11,y+13*k,512),9,8)
        bar(W,(x+2,y+17*k,477),(x+8,y+17*k,501),4)
    bar(B,(355,y,452),(533,y,453),12,16)
    bar(M,(375,y,527),(492,y,527),12,10)
    xplate(B,4,(498,y,490,26,72),(542,y,490,39,99),(581,y,490,23,74))
    box(S,(554,y+k*15,489),(66,21,70),5)
    for x in (530,549,568):
        bar(B,(x,y+k*26,467),(x+8,y+k*26,514),8,9)
    rod(G,(487,y,488),(503,y,488),8)
rod(W,(584,250,488),(586,250,488),18,18)
rod(B,(586,250,488),(587,250,488),14,18)
box(B,(305,250,541),(176,46,16),6)
for j in range(12):
    box(M,(229+j*13,250,551),(7,44,7))
axle(281,302,485,46,39)
axle(65,295,439,31,31)
hydraulic((-50,294,451),(213,305,456),12)
cable((89,295,431),(221,387,352),(256,291,459),11)
cable((81,285,443),(193,397,307),(263,286,478),7)
fin(S,(61,292,365),(-63,294,402),34,51)
box(S,(47,311,413),(90,28,53),8)
for i in range(5):
    bar(G,(15+i*14,327,428),(8+i*14,327,396),7)
bar(B,(27,312,522),(-158,299,488),28,41)
bar(M,(-34,319,479),(-161,302,471),16)
grate(-159,291,477,43,37,5)

def distress(bm, name):
    """Physical paint loss on exposed edges and recessed panel borders."""
    rng = Random(name)
    tree = BVHTree.FromBMesh(bm)
    for f in list(bm.faces):
        area = f.calc_area()
        if area < 550 or f.material_index not in (S, I, R, B):
            continue
        n = f.normal.copy()
        ctr = f.calc_center_median()
        if tree.ray_cast(ctr + n*.7,n,50)[0] is not None:
            continue
        mat = f.material_index
        fragile = mat in (I,R)
        if not fragile and rng.random() < .53:
            continue
        def wedge(a,b,c,material,lift):
            # Flat-topped chips with a sunk vertex to anchor each in the panel.
            vs = [bm.verts.new(p+n*lift) for p in (a,b,c)]
            vs.append(bm.verts.new((a+b+c)/3-n*1.2))
            for corners in ((0,1,2),(0,1,3),(0,2,3),(1,2,3)):
                bm.faces.new([vs[i] for i in corners]).material_index=material
        edges = sorted(f.edges,key=lambda e:e.calc_length(),reverse=True)
        for e in edges[:2 if fragile else 1]:
            a,b = (v.co.copy() for v in e.verts)
            u = (b-a).normalized()
            v = n.cross(u)
            if v.dot(ctr-a)<0:
                v.negate()
            length = (b-a).length
            if length<25 or abs(n.dot(b-a))>1:
                continue
            for k in range(rng.randint(1,3 if fragile else 2)):
                p = a.lerp(b,rng.uniform(.14,.75))+v*rng.uniform(.15,1.1)
                end = p+u*rng.uniform(2,length*.19)
                q = p+u*rng.uniform(-1,2)+v*rng.uniform(.45,2.2)
                wedge(p,end,q,S if fragile and k%2==0 else M,.36)
        if area > 2450 and len(f.verts)==4 and not any(abs(n.dot(v.co-ctr))>.6 for v in f.verts):
            # Panel break with a bonded cap at one end.
            a,b = (v.co.copy() for v in edges[0].verts)
            u = (b-a).normalized()
            v = n.cross(u)
            if v.dot(ctr-a)<0:
                v.negate()
            p = a.lerp(b,.14)+v*4
            q = a.lerp(b,.88)+v*4
            t = p.lerp(q,.12)
            wedge(p,q,p+v*1.6,B,.43)
            wedge(q,q+v*1.6,p+v*1.6,B,.43)
            wedge(t,t+u*5,t+v*4,M,.59)
            if mat in (S,I) and n.z<.92 and rng.random()<.61:
                # A glancing round strips a path through enamel and rolls
                # back the edge of the steel around its entry point.
                scar=ctr+u*rng.uniform(-4,6)
                center=scar+origin
                teeth=[(u*cos(a*pi/5)+v*sin(a*pi/5))*rng.uniform(5.,9.) for a in range(10)]
                loft([[center+k*d+n*z for d in teeth]
                      for k,z in ((1.15,-1.),(1.,.7),(.69,2.8),(.5,1.1))],
                      [O,M,B],B)
                for j in range(5):
                    p=scar+v*rng.uniform(-4,4)
                    wedge(p,p+u*rng.uniform(12,29)+v*rng.uniform(-8,2),p+v*rng.uniform(.7,2.3),O if j%2 else M,.8)

# Make pivots editable locally. Triangulate an export copy only.
summary = []
total = 0
for name,(parent,location,bm) in parts.items():
    mesh,origin=bm,location
    local = location - parts[parent][1] if parent in parts else location
    summary.append(f'{name} {parent} {local.x:g} {local.y:g} {local.z:g}\n')
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    bm.normal_update()
    distress(bm,name)
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    assert all(e.is_manifold for e in bm.edges), name
    data = bpy.data.meshes.new(name)
    bm.to_mesh(data)
    for m in materials:
        data.materials.append(m)
    ob = bpy.data.objects.new(name,data)
    scene.collection.objects.link(ob)
    ob.parent = objects.get(parent)
    ob.location = local
    objects[name] = ob
    bmesh.ops.triangulate(bm,faces=list(bm.faces))
    bm.normal_update()
    # One position and normal per unique face corner including hard edges.
    indices,groups = {},{}
    for f in bm.faces:
        assert f.calc_area()>.001, (name, f.calc_area())
        face = []
        for v in f.verts:
            key=tuple(round(k,4) for k in v.co)+tuple(round(k,6) for k in f.normal)
            face.append(indices.setdefault(key,len(indices)+1))
        groups.setdefault(f.material_index,[]).append(face)
    total += len(bm.faces)
    print(f"{name} : {len(indices)} corners, {len(bm.faces)} tris")
    bm.free()
    with (out/(name+'.obj')).open('w') as fp:
        for start,tag in [(0,'v'),(3,'vn')]:
            for k in indices:
                fp.write(tag+' '+' '.join(str(x) for x in k[start:start+3])+'\n')
        for mat,faces in groups.items():
            fp.write(f"usemtl {materials[mat].name}\n")
            for face in faces:
                fp.write('f '+' '.join(f'{i}//{i}' for i in face)+'\n')
(out/'parts.txt').write_text(''.join(summary))
print(f"Total {total} triangles")

for area in bpy.context.screen.areas:
    if area.type == 'VIEW_3D':
        view = area.spaces.active
        view.region_3d.view_location = (0,0,451)
        view.region_3d.view_distance = 1730
        view.region_3d.view_rotation = V((-1,.7,-.23)).to_track_quat('-Z','Y')
        view.clip_end = 50000
        view.shading.color_type = 'MATERIAL'
        view.shading.show_cavity = True
        view.overlay.show_floor = False
# Separate studio cameras for inspecting the silhouette without game lighting.
def studio():
    scene.render.engine = 'CYCLES'
    scene.cycles.samples = 32
    scene.cycles.use_denoising = True
    scene.render.resolution_x = 1440
    scene.render.resolution_y = 1350
    scene.render.resolution_percentage = 100
    scene.world = bpy.data.worlds.new('World')
    world=scene.world
    world.color = (.18,.22,.29)
    if world.node_tree is None:
        world.use_nodes = True
    nodes, links = world.node_tree.nodes, world.node_tree.links
    nodes.clear()
    background = nodes.new('ShaderNodeBackground')
    output = nodes.new('ShaderNodeOutputWorld')
    output.location=(255,0)
    coord=nodes.new('ShaderNodeTexCoord')
    coord.location=(-975,0)
    sep=nodes.new('ShaderNodeSeparateXYZ')
    sep.location=(-755,0)
    remap=nodes.new('ShaderNodeMapRange')
    remap.location=(-540,0)
    remap.inputs['From Min'].default_value=-.34
    remap.inputs['From Max'].default_value=.34
    color=nodes.new('ShaderNodeValToRGB')
    color.location=(-300,0)
    color.color_ramp.elements[0].color=(.018,.025,.036,1)
    color.color_ramp.elements[1].color=(.42,.5,.6,1)
    links.new(coord.outputs['Normal'],sep.inputs[0])
    links.new(sep.outputs['Z'],remap.inputs[0])
    links.new(remap.outputs[0],color.inputs[0])
    links.new(color.outputs[0],background.inputs[0])
    links.new(background.outputs[0],output.inputs[0])
    rig=bpy.data.collections.new('Studio')
    scene.collection.children.link(rig)
    def helper(name,data,pos):
        ob=bpy.data.objects.new(name,data)
        rig.objects.link(ob)
        ob.location=pos
        ob.hide_set(True)
        return ob
    for pos,energy,tint in [
        ((650,-700,1500),2.5e7,(1,.88,.75)),
        ((-1200,-200,1500),3.8e7,(.7,.83,1)),
        ((0,1000,600),1.4e7,(.84,.96,1)),
        ((300,-950,320),.65e7,(.70,.83,1)),
    ]:
        light=helper('Softbox',bpy.data.lights.new('Softbox','AREA'),pos)
        light.rotation_euler=(V((0,0,500))-light.location).to_track_quat('-Z','Y').to_euler()
        light.data.energy=energy
        light.data.color=tint
        light.data.size=700
    for label,pos,target in [('front',(1790,-1110,524),(64,39,455)), ('rear',(-1670,1110,865),(21,0,451))]:
        camera=helper(label,bpy.data.cameras.new(label),pos)
        camera.data.clip_end=5000
        camera.data.lens=62
        camera.rotation_euler=(V(target)-camera.location).to_track_quat('-Z','Y').to_euler()
    scene.camera=rig.objects['front']
    return rig

studio_rig=studio()
bpy.ops.wm.save_as_mainfile(filepath=str(Path('assets/blender/Kestrel07.blend').resolve()),compress=True)
if '--' in sys.argv and 'portraits' in sys.argv:
    scene.cycles.samples=7
    scene.render.resolution_percentage=75
    for label in ('front','rear'):
        scene.camera=studio_rig.objects[label]
        scene.render.filepath=f"/tmp/mech_{label}.png"
        bpy.ops.render.render(write_still=True)

