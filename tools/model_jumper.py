"""Build the original, metre-scale ski jumper GLB. Requires NumPy; the game ships the baked asset."""
import json
import math
import struct
from pathlib import Path

import numpy as np

OUT = Path(__file__).resolve().parents[1] / "data/models/jumper.glb"
names = ["Pelvis", "Head"]
pivots = [[0, 1.01, 0], [0, 1.55, 0]]
parents = [-1, 0]
for side, label in [(-1, "Left"), (1, "Right")]:
    first = len(names)
    names.extend(label + part for part in ("Thigh", "Shin", "Boot", "Ski", "Arm", "Forearm"))
    pivots.extend([[0, 1.01, side*.14], [0, .56, side*.14], [0, .13, side*.14],
                   [0, .04, side*.14], [0, 1.50, side*.195], [0, 1.268, side*.369]])
    parents.extend([0, first, first+1, first+2, 0, first+4])
pivots = np.asarray(pivots)
positions, triangles, colors, joints, weights = [], [], [], [], []


def append(points, faces, rgb, bones, amounts):
    start = len(positions)
    triangles.extend(np.asarray(faces, dtype=int) + start)
    positions.extend(points)
    colors.extend(np.broadcast_to(rgb, (len(points), 3)))
    joints.extend(np.broadcast_to(bones, (len(points), 4)))
    weights.extend(np.broadcast_to(amounts, (len(points), 4)))


def smooth(a, b, x):
    t = np.clip((x-a)/(b-a), 0, 1)
    return t*t*(3-2*t)


def union(a, b, width):
    h = np.clip(.5+.5*(b-a)/width, 0, 1)
    return (1-h)*b+h*a-width*h*(1-h)


def section(h, x, z, rings):
    # Tailored elliptical sections with independent front/back offsets and half widths.
    y, offset, depth, width = np.array(rings).T
    dx = (x-np.interp(h,y,offset))/np.interp(h,y,depth)
    dz = z/np.interp(h,y,width)
    radial = (np.sqrt(dx*dx+dz*dz)-1)*np.interp(h,y,depth)
    return np.maximum.reduce((radial,y[0]-h,h-y[-1]))


def garment(points):
    x,y,z = points.T
    side = np.abs(z)
    torso = section(y,x,z,[(.905,-.026,.061,.092),(.95,-.027,.107,.15),(1.016,-.025,.126,.177),
                            (1.11,-.014,.116,.169),(1.22,-.004,.095,.15),(1.33,.002,.118,.181),
                            (1.43,.008,.135,.205),(1.495,-.007,.102,.204),(1.535,-.009,.064,.125),
                            (1.56,0,.052,.061)])
    leg = section(y,x,side-.14,[(.16,.0,.054,.053),(.25,-.012,.063,.065),(.36,-.022,.082,.073),
                                (.48,-.005,.074,.073),(.56,.015,.077,.075),(.63,.012,.08,.079),
                                (.75,.014,.101,.091),(.88,-.002,.11,.103),(1.015,-.018,.092,.093)])
    # Sleeves follow the A-pose, so the exported skeleton is editable directly in Blender.
    dy, dz = 1.50-y, side-.195
    along = .8*dy+.6*dz
    across = -.6*dy+.8*dz
    arm = section(along,x,across,[(-.028,0,.045,.045),(.025,-.006,.082,.079),(.105,-.003,.070,.065),
                                 (.20,.003,.064,.058),(.285,0,.051,.052),(.34,.006,.057,.055),
                                 (.45,.006,.048,.045),(.535,0,.037,.036)])
    return union(union(torso,leg,.044),arm,.043), torso, leg, arm, along


def suit():
    # Surface nets give the suit a single continuous surface through crotch, shoulders and elbows.
    spacing = .014
    axes = [np.arange(a,b,spacing) for a,b in [(-.22,.22),(.12,1.60),(-.60,.60)]]
    grid = np.stack(np.meshgrid(*axes,indexing="ij"),axis=-1)
    f = garment(grid.reshape(-1,3))[0].reshape(grid.shape[:3])
    cells = tuple(n-1 for n in f.shape)
    accum = np.zeros((*cells,3))
    count = np.zeros(cells,dtype=int)
    for axis in range(3):
        others = [d for d in range(3) if d!=axis]
        for a,b in [(0,0),(0,1),(1,0),(1,1)]:
            lo=np.zeros(3,dtype=int); lo[others]=[a,b]
            hi=lo.copy(); hi[axis]+=1
            def values(index):
                return f[tuple(slice(int(k),int(k+n)) for k,n in zip(index,cells))]
            v,w=values(lo),values(hi)
            crosses=(v<0)!=(w<0)
            t=np.divide(v,v-w,out=np.zeros_like(v),where=crosses)
            accum+=crosses[...,None]*lo
            accum[...,axis]+=t
            count+=crosses
    idx=np.argwhere(count>0)
    active=tuple(idx.T)
    points=grid[active]+spacing*accum[active]/count[active][:,None]
    lookup=np.full(cells,-1); lookup[active]=np.arange(len(points))
    faces=[]
    for d in range(3):
        j,k=(d+1)%3,(d+2)%3
        for anchor in np.argwhere(np.diff(f<0,axis=d)):
            corners=[]
            for u,v in [(-1,-1),(0,-1),(0,0),(-1,0)]:
                q=anchor.copy();q[j]+=u;q[k]+=v
                corners.append(lookup[tuple(q)])
            if f[tuple(anchor)]>=0: corners.reverse()
            a,b,c,e=corners
            faces.extend([[a,b,c],[a,c,e]])
    _,torso,leg,arm,t=garment(points)
    x,y,z=points.T
    # Smooth joint weights across the knee, hip, shoulder and elbow creases.
    wa=1-smooth(-.025,.045,arm-np.minimum(torso,leg))
    wl=(1-wa)*(1-smooth(.94,1.06,y))
    shin=1-smooth(.49,.63,y)
    fore=smooth(.238,.342,t)
    first=np.where(z<0,2,8)
    influences=np.column_stack([1-wa-wl,wl*(1-shin),wl*shin,wa*(1-fore),wa*fore])
    ids=np.column_stack([np.zeros(len(x),int),first,first+1,first+4,first+5])
    order=np.argsort(-influences)[:,:4]
    w=np.take_along_axis(influences,order,axis=1)
    # Ink, woven side panels, cuffs and a white competition bib printed on the suit.
    rgb=np.tile([.021,.067,.135],(len(x),1))
    flank=(np.abs(z)>.142)&(np.abs(x)<.062)
    rgb[flank]=[.033,.125,.23]
    rgb[(wa>.45)&(t<.22)]=[.43,.033,.039]
    rgb[(wa>.45)&(t>.46)]=[.012,.025,.048]
    bib=(wa<.55)&(y>1.196)&(y<1.484)
    rgb[bib]=[.84,.85,.82]
    rgb[bib&(y<1.226)]=[.60,.045,.047]
    # Number 17 on chest and back.
    for digit,offset in [(["010","110","010","010","111"],-.064),
                         (["111","001","010","010","010"],.007)]:
        for row,line in enumerate(digit):
            for col,ink in enumerate(line):
                if ink=="1":
                    letter=(z>offset+col*.020)&(z<offset+(col+1)*.020)&(y<1.426-row*.024)&(y>1.426-(row+1)*.024)
                    rgb[bib&letter&(np.abs(x)>.065)]=[.016,.031,.053]
    append(points,faces,rgb,np.take_along_axis(ids,order,axis=1),w/w.sum(axis=1)[:,None])


def shell(bone, rings, color, axis="y", exponent=1., segments=28):
    """Sculpt a closed item with asymmetric cross-sections; rings: station, offsets, two radii."""
    pts=[]; faces=[]; tint=[]
    for h,u,v,ru,rv in rings:
        for i in range(segments):
            theta=2*math.pi*i/segments
            a,b=math.cos(theta),math.sin(theta)
            a=u+ru*math.copysign(abs(a)**exponent,a)
            b=v+rv*math.copysign(abs(b)**exponent,b)
            pts.append([a,h,b] if axis=="y" else [h,a,b])
            tint.append(color(h,theta) if callable(color) else color)
    for j in range(len(rings)-1):
        for i in range(segments):
            a=j*segments+i;b=j*segments+(i+1)%segments
            faces.extend([[a,a+segments,b],[b,a+segments,b+segments]])
    for r in [0,len(rings)-1]:
        ids=list(range(r*segments,(r+1)*segments))
        if r!=0: ids.reverse()
        ci=len(pts);pts.append(np.mean(np.array(pts)[ids],axis=0));tint.append(tint[ids[0]])
        faces.extend([[ci,ids[k],ids[(k+1)%segments]] for k in range(segments)])
    # Radial winding depends on the sweep axis. Test an exterior side face.
    test=np.array(pts)[faces[0]]
    ref=np.array([1,0,0] if axis=="y" else [0,1,0])
    if np.dot(np.cross(test[1]-test[0],test[2]-test[0]),ref)<0: faces=np.asarray(faces)[:,::-1]
    append(pts,faces,tint,[bone,0,0,0],[1.,0,0,0])


def equipment():
    # Full-face liner, jaw/chin, tip of the nose, helmet shell and wrapped goggle lens.
    shell(1,[(1.52,0,0,.059,.058),(1.57,0,0,.064,.066),(1.605,.004,0,.067,.071)], [.022,.030,.04])
    skin=[.52,.288,.18]
    shell(1,[(1.568,.04,0,.041,.045),(1.59,.033,0,.068,.066),(1.626,.015,0,.087,.078),
             (1.676,.004,0,.097,.083),(1.714,0,0,.083,.073)],skin)
    shell(1,[(1.622,.091,0,.013,.018),(1.638,.100,0,.018,.019),(1.655,.091,0,.011,.012)],skin)
    def helmet(h,a):
        if h<1.676:return [.018,.03,.046]
        if abs(math.sin(a))<.17:return [.46,.031,.037]
        return [.80,.83,.84]
    shell(1,[(1.659,-.012,0,.09,.093),(1.675,-.005,0,.108,.103),(1.702,-.007,0,.114,.105),
             (1.748,-.014,0,.104,.099),(1.782,-.016,0,.074,.076),(1.799,-.015,0,.025,.032)],helmet)
    def goggles(h,a):
        if math.cos(a)<.16 or h<1.643 or h>1.675:return [.014,.023,.030]
        return [.045+.18*(h-1.64)/.04,.118,.135]
    shell(1,[(1.640,.046,0,.064,.084),(1.648,.035,0,.082,.093),(1.672,.027,0,.089,.098),
             (1.680,.021,0,.083,.091)],goggles,exponent=.84)
    for s,first in [(-1,2),(1,8)]:
        z=s*.14
        shell(first+2,[(.048,.038,z,.147,.061),(.067,.041,z,.15,.062),(.10,.033,z,.14,.063),
                       (.14,-.003,z,.098,.061),(.20,-.010,z,.066,.059),(.237,-.006,z,.062,.060)],
              lambda h,a:[.025,.034,.045] if h<.08 or h>.196 else [.22,.142,.077],exponent=.65)
        shell(first+3,[(-1.025,.032,z,.009,.038),(-.96,.030,z,.013,.055),(-.38,.030,z,.014,.05),
                       (.17,.031,z,.016,.051),(.91,.033,z,.013,.055),(1.22,.039,z,.011,.057),
                       (1.34,.060,z,.009,.050),(1.413,.103,z,.008,.034),(1.425,.111,z,.006,.014)],
              lambda h,a:[.033,.053,.077] if math.cos(a)<.25 else (
                  [.78,.12,.033] if h>.84 or h<-.84 else [.64,.70,.70]),axis="x",exponent=.39)
        for xb in [-.10,.145]:
            shell(first+3,[(.046,xb,z,.032,.066),(.068,xb,z,.031,.064),(.082,xb,z,.021,.054)],
                  [.037,.046,.057],exponent=.5,segments=16)
        # Gloves continue the forearm in its A-pose. Back of hand, knuckles and thumb.
        zw=s*.525
        shell(first+5,[(.981,-.015,zw+s*.031,.026,.027),(1.004,-.010,zw+s*.028,.045,.038),
                       (1.05,.001,zw,.051,.038),(1.09,.002,zw-s*.019,.041,.033)],
              lambda h,a:[.040,.049,.063] if h<1.057 else [.086,.105,.115],exponent=.76)
        shell(first+5,[(1.012,.038,zw,.018,.017),(1.041,.044,zw,.021,.018),(1.064,.027,zw,.018,.016)],
              [.038,.047,.063],segments=16)


def export():
    p=np.asarray(positions,dtype="<f4");ix=np.asarray(triangles,dtype="<u4")
    n=np.zeros_like(p)
    face=np.cross(p[ix[:,1]]-p[ix[:,0]],p[ix[:,2]]-p[ix[:,0]])
    valid=np.linalg.norm(face,axis=1)>1.e-10
    ix,face=ix[valid],face[valid]
    for k in range(3):np.add.at(n,ix[:,k],face)
    n/=np.maximum(np.linalg.norm(n,axis=1)[:,None],1.e-12)
    blob=bytearray();views=[];accessors=[]
    def accessor(arr,typ,component,bounds=False):
        while len(blob)%4:blob.append(0)
        data=np.ascontiguousarray(arr).tobytes()
        views.append(dict(buffer=0,byteOffset=len(blob),byteLength=len(data)));blob.extend(data)
        item=dict(bufferView=len(views)-1,componentType=component,count=len(arr),type=typ)
        if bounds:item.update(min=arr.min(axis=0).tolist(),max=arr.max(axis=0).tolist())
        accessors.append(item);return len(accessors)-1
    attr=dict(POSITION=accessor(p,"VEC3",5126,True),NORMAL=accessor(n,"VEC3",5126),
              COLOR_0=accessor(np.array(colors,"<f4"),"VEC3",5126),
              JOINTS_0=accessor(np.array(joints,"<u2"),"VEC4",5123),
              WEIGHTS_0=accessor(np.array(weights,"<f4"),"VEC4",5126))
    indices=accessor(ix.flatten(),"SCALAR",5125)
    inv=np.tile(np.eye(4,dtype="<f4"),(len(names),1,1))
    inv[:,3,:3]=-pivots
    ib=accessor(inv,"MAT4",5126)
    nodes=[]
    for i,name in enumerate(names):
        translation=pivots[i]-(pivots[parents[i]] if parents[i]>=0 else 0)
        node=dict(name=name,translation=translation.tolist())
        children=[j for j,parent in enumerate(parents) if parent==i]
        if children:node["children"]=children
        nodes.append(node)
    nodes.append(dict(name="Competition jumper",mesh=0,skin=0))
    doc=dict(asset=dict(version="2.0",generator="Skoki athlete modelling tool"),scene=0,
             scenes=[dict(nodes=[0,len(nodes)-1])],nodes=nodes,
             skins=[dict(joints=list(range(len(names))),skeleton=0,inverseBindMatrices=ib)],
             meshes=[dict(primitives=[dict(attributes=attr,indices=indices)])],
             buffers=[dict(byteLength=len(blob))],bufferViews=views,accessors=accessors)
    metadata=json.dumps(doc,separators=(",",":")).encode()
    metadata+=b" "*(-len(metadata)%4);blob+=b"\x00"*(-len(blob)%4)
    OUT.write_bytes(struct.pack("<4sII",b"glTF",2,28+len(metadata)+len(blob))+
                    struct.pack("<I4s",len(metadata),b"JSON")+metadata+
                    struct.pack("<I4s",len(blob),b"BIN\0")+blob)
    print(f"{OUT.name}: {len(p)} vertices, {len(ix)} triangles, {len(names)} joints")


if __name__=="__main__":
    suit()
    equipment()
    export()
