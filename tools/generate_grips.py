"""Build original animated grip models from primitives. No SDK assets or imports."""
# SPDX-License-Identifier: AGPL-3.0-or-later
from math import sin, cos, tau
from pathlib import Path
from struct import pack

OUT = Path(__file__).resolve().parents[1] / 'assets' / 'grips'
COLORS = [(37,49,66),(74,101,123),(15,25,42),(0,191,198),(245,152,48),(189,211,219)]

def make(side, sign):
    vertices, indices, motion = [], [], []
    def point(x,y,z): return (sign*x/1000,y/1000,z/1000)
    def ring_part(origin, axis, rings, color, moves=None):
        # Profile from bottom to top, local dimensions in mm.
        def basis(x,y,z):
            if axis=='front': return x,z,-y
            if axis=='side': return y,-x,z
            return x,y,z
        n=32
        start=len(vertices)
        for j,(height,w,d) in enumerate(rings):
            before,after=rings[max(0,j-1)],rings[min(j+1,len(rings)-1)]
            dy=after[0]-before[0]
            for i in range(n):
                a=tau*i/n
                xyz=basis(w*cos(a),height,d*sin(a))
                pos=point(*(p+q for p,q in zip(origin,xyz)))
                normal=basis(dy*cos(a),-(after[1]-before[1])*cos(a)**2-(after[2]-before[2])*sin(a)**2,dy*sin(a))
                length=sum(x*x for x in normal)**.5
                normal=(sign*normal[0]/length,normal[1]/length,normal[2]/length)
                vertices.append((*pos,(color+.5)/len(COLORS),.5,*normal))
                motion.append(moves or {})
                if j:
                    b=start+(j-1)*n
                    u,v=b+i,b+(i+1)%n
                    for tri in [(u,u+n,v),(v,u+n,v+n)]:
                        indices.extend(tri if sign==1 else tri[::-1])
    ring_part((0,0,26),'top',[(-105,0,0),(-104,10,11),(-99,14,15),(-33,13,16),(-22,16,18),(-9,15,17),(-7,0,0)],0)
    ring_part((0,0,26),'top',[(-98,14,15),(-95,14.2,15.2),(-94,14,15)],3)
    ring_part((2,0,0),'top',[(-24,0,0),(-22,16,22),(-10,24,31),(-4,26,30),(-1,23,28),(-1,0,0)],1)
    ring_part((2,0,0),'top',[(-4,26.1,30.1),(-3,25.2,29.6)],3)
    ring_part((2,0,0),'top',[(-1,23,28),(0,22,27),(0,0,0)],0)
    def cap(center,axis,r,h,moves,color):
        ring_part(center,axis,[(-h,r*.82,r*.82),(-.85,r,r),(-.25,r,r),(0,r*.93,r*.93),(0,0,0)],color,moves)
    cap((4.9,4.9,9.1),'top',6,5,{0:(0,-.002,0)},2)
    cap((15.5,7,-3.3),'top',6,7,{1:(0,-.002,0)},2)
    cap((-11.4,2.4,10.8),'top',5.3,3,{2:(0,-.001,0)},2)
    stick={3:(.003,0,0),4:(-.003,0,0),5:(0,0,-.003),6:(0,0,.003)}
    ring_part((-6.4,0,-7.2),'top',[(0,4,4),(9,4,4)],5,stick)
    cap((-6.4,11,-7.2),'top',7.8,3,stick,2)
    cap((13,-16,-33),'front',15,17,{7:(0,0,.004)},4)
    cap((18,-28.7,26),'side',12,9,{8:(-.003*sign,0,0)},2)
    data=bytearray(pack('<4s4I',b'RQCM',2,len(vertices),len(indices),9))
    for v in vertices: data.extend(pack('<8f',*v))
    data.extend(pack('<%dI'%len(indices),*indices))
    for k in range(9):
        for v,m in zip(vertices,motion):
            delta=m.get(k,(0,0,0))
            data.extend(pack('<6f',*(v[i]+delta[i] for i in range(3)),*v[5:]))
    (OUT/f'grip-{side}.rqcm').write_bytes(data)
    tex=pack('<4s3I',b'RQCT',1,len(COLORS),1)+b''.join(bytes((*c,255)) for c in COLORS)
    (OUT/f'grip-{side}.rqct').write_bytes(tex)

if __name__=='__main__':
    OUT.mkdir(exist_ok=True)
    make('left',1)
    make('right',-1)
