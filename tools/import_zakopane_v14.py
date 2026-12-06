"""Bake the supplied Zakopane 3666 v14 hill into the playable profile and winter scene.

Run: py tools/import_zakopane_v14.py path/to/Zakopane-HS140-POL-3666-v14.xml
Requires NumPy for packing the static glTF mesh.
"""
import argparse
from bisect import bisect_right
from functools import cache
import json
import math
from pathlib import Path
import re
import struct
import xml.etree.ElementTree as ET

import numpy as np

HILLS = Path(__file__).resolve().parents[1] / "data/hills"


def number(node, key, default=0):
    return float(node.get(key, default))


def point(x, y, slope, width):
    return dict(x=round(x, 9), y=round(y, 9), width=round(width, 8), slope=round(slope, 10))


def sample(rows, x):
    xs = [p["x"] for p in rows]
    i = max(0, min(len(rows) - 2, bisect_right(xs, x) - 1))
    a, b = rows[i:i + 2]
    dx = b["x"] - a["x"]
    t = min(1., max(0., (x - a["x"]) / dx))
    sec = (b["y"] - a["y"]) / dx
    corr = (1-t)*(a["slope"]-sec) + t*(sec-b["slope"])
    return a["y"] + t*dx*(sec + (1-t)*corr), a["width"] + t*(b["width"]-a["width"])


def sport(root, hill):
    ir = root.find("inrun/profile")
    gate = root.find("inrun/startgate")
    dh = root.find("dhill/profile")
    def d(k): return number(dh, k)
    def angle(k): return math.radians(d(k))
    # Circular fits to the independently specified tangent angles and arc lengths.
    kx, ky = d("n"), -d("h")
    bp, bk, bl = map(angle, ("beta-p", "beta", "beta-l"))
    def arc(theta, radius):
        return kx + radius*(math.sin(bk)-math.sin(theta)), ky + radius*(math.cos(bk)-math.cos(theta))
    rp, rl = d("l1")/(bp-bk), d("l2")/(bk-bl)
    px, py = arc(bp, rp)
    lx, ly = arc(bl, rl)
    ux, uy = lx+d("r2x"), ly-d("r2y")
    def width(x):
        if x <= kx: return d("b0") + (d("bk")-d("b0"))*x/kx
        return d("bk") + (d("ba")-d("bk"))*min(1., (x-kx)/(ux-kx))
    landing = [point(0, -number(ir, "s"), -math.tan(angle("alpha")), width(0))]
    for start, end, radius in [(bp,bk,rp), (bk,bl,rl)]:
        for theta in np.linspace(start, end, 5):
            x, y = arc(theta, radius)
            if abs(landing[-1]["x"]-x) > .000001:
                landing.append(point(x, y, -math.tan(theta), width(x)))
    landing.append(point(ux, uy, 0, width(ux)))
    # Flat runout, circular entry into the backslope, then a common tangent
    # reaching the authored rise at the end of the outrun.
    end = ux + d("a")
    start = ux + d("ar")
    run, rise, radius = end-start, d("hr"), d("nr")
    theta = math.atan2(rise-radius, run) + math.asin(radius/math.hypot(run, rise-radius))
    outrun = [landing[-1], point(start, uy, 0, d("ba"))]
    for t in np.linspace(0, theta, 5)[1:]:
        outrun.append(point(start+radius*math.sin(t), uy+radius*(1-math.cos(t)), math.tan(t), d("ba")))
    outrun.append(point(end, uy+rise, math.tan(theta), d("ba")))
    # Work backwards from the table lip through the R1 arc and upper straight.
    gamma = math.radians(number(ir, "gamma"))
    alpha = math.radians(number(ir, "alpha"))
    r1, table, track = (number(ir,key) for key in ("r1","t","b1"))
    tx, ty = -table*math.cos(alpha), table*math.sin(alpha)
    def inrun_arc(t):
        return (tx+r1*(math.sin(alpha)-math.sin(t)),
                ty+r1*(math.cos(alpha)-math.cos(t)))
    ex, ey = inrun_arc(gamma)
    straight = number(ir,"e")-table-r1*(gamma-alpha)
    hill["inrun"] = [point(ex-straight*math.cos(gamma),ey+straight*math.sin(gamma),-math.tan(gamma),track)]
    for t in np.linspace(gamma,alpha,13):
        x,y = inrun_arc(t)
        hill["inrun"].append(point(x,y,-math.tan(t),track))
    hill["inrun"].append(point(0,0,-math.tan(alpha),track))
    # The XML uses horizontal gate spacing; the simulation stores arc lengths.
    top = int(gate.get("max"))
    hill["gates"] = [dict(number=i, sInrunMeters=round((top-i)*number(gate,"step")/math.cos(gamma),9))
                     for i in range(1,top+1)]
    hill["defaultStartGate"] = int(gate.get("default"))
    hill["landing"], hill["outrun"] = landing, outrun
    hill["reference"]["fallLineX"] = round(ux, 9)
    hill["measuredMarkers"] = [dict(x=round(x,9), distanceMeters=dist)
                               for x,dist in [(px,105),(kx,int(d("k"))),(lx,int(d("hs")))]]
    hill["revision"] = "dsj4-3666-v14"
    hill["source"] = ("Zakopane-HS140-POL-3666-v14.xml, Patryk Szajer; judge tower and stands by "
                      "Marcin Przybyła. Competition factors from FIS 105/POL. See docs/hills/zakopane.md.")
    return hill


class Mesh:
    def __init__(self):
        self.faces = []
        self.colors = []

    def tri(self, a, b, c, color):
        self.faces.append((a,b,c))
        self.colors.append(color)

    def quad(self, a, b, c, d, color):
        self.tri(a,b,c,color)
        self.tri(a,c,d,color)

    def save(self, path, hill):
        faces = np.array(self.faces, dtype="<f4")
        normals = np.cross(faces[:,1]-faces[:,0], faces[:,2]-faces[:,0])
        lengths = np.linalg.norm(normals, axis=1)
        keep = lengths > 1e-8
        # The XML includes the summer mat substructure under the winter snow.
        # Cull only faces entirely buried inside the sports surface.
        xs, inv = np.unique(faces[:,:,0],return_inverse=True)
        surface = np.array([sample(hill["landing"] if x<hill["outrun"][0]["x"] else hill["outrun"],float(x)) for x in xs])
        heights,widths = surface[inv.reshape(faces.shape[:2])].transpose(2,0,1)
        buried = (faces[:,:,0]>=7) & (faces[:,:,0]<=hill["outrun"][-1]["x"]) & (np.abs(faces[:,:,2])<widths/2-.02) & (faces[:,:,1]<heights-.03)
        keep &= ~buried.all(axis=1)
        pos = faces[keep].reshape(-1,3)
        normal = np.repeat(normals[keep]/lengths[keep,None],3,axis=0)
        rgb = np.repeat(np.array(self.colors, dtype="<u4")[keep],3)
        color = np.stack([(rgb >> shift) & 255 for shift in (16,8,0)],axis=1)
        vertices, idx = np.unique(np.column_stack((pos,normal,color)).astype("<f4"), axis=0, return_inverse=True)
        indices = idx.astype("<u4").tobytes()
        packed = np.zeros(len(vertices),dtype=[("pn","<f4",6),("rgb","u1",3),("pad","u1")])
        packed["pn"], packed["rgb"] = vertices[:,:6], vertices[:,6:]
        data = packed.tobytes()+indices
        views = [dict(buffer=0,byteLength=packed.nbytes,byteStride=28,target=34962),
                 dict(buffer=0,byteOffset=packed.nbytes,byteLength=len(indices),target=34963)]
        access = [dict(bufferView=0,byteOffset=offset,componentType=5126,count=len(vertices),type="VEC3")
                  for offset in (0,12,24)]
        access[0].update(min=pos.min(0).tolist(),max=pos.max(0).tolist())
        access[2].update(componentType=5121,normalized=True)
        access.append(dict(bufferView=1,componentType=5125,count=idx.size,type="SCALAR"))
        model = dict(asset=dict(version="2.0",generator="NordLeap Zakopane v14 importer"),scene=0,
                     scenes=[dict(nodes=[0])],nodes=[dict(mesh=0)],buffers=[dict(byteLength=len(data))],
                     bufferViews=views,accessors=access,meshes=[dict(primitives=[
                         dict(attributes=dict(POSITION=0,NORMAL=1,COLOR_0=2),indices=3)])])
        header = json.dumps(model,separators=(",",":")).encode()
        header += b" "*(-len(header)%4)
        path.write_bytes(struct.pack("<4sIII4s",b"glTF",2,28+len(header)+len(data),len(header),b"JSON")
                         +header+struct.pack("<I4s",len(data),b"BIN\0")+data)


def attr(e, *keys, default=0):
    return next((e.get(k) for k in keys if k in e.attrib),default)


class Venue:
    def __init__(self, root, hill):
        self.hill = hill
        self.mesh = Mesh()
        self.drop = -hill["landing"][0]["y"]
        self.origins = {"dhill":0, "inrun":hill["inrun"][0]["x"]}
        for e in root.findall("refx"):
            self.origins[e.get("id")] = self.origins[e.get("refx")]+number(e,"value")
        self.profiles = {p.get("id"):p for p in root.findall("profile")}

    @cache
    def profile_points(self, name):
        p = self.profiles[name]
        rows = []
        for n in p:
            if n.tag not in ("start","line","arc"): continue
            origin = self.origins.get(n.get("refx",p.get("refx")),0)
            x = origin+number(n,"x")
            refx = origin+number(n,"refyx",n.get("x"))
            y = number(n,"y")+self.level(n.get("refy"),refx)
            if n.tag == "arc" and rows:
                ax, ay = rows[-1]
                dx, dy = x-ax, y-ay
                chord = math.hypot(dx,dy)
                r = number(n,"r")
                if 0 < chord <= 2*abs(r):
                    off = math.copysign(math.sqrt(max(0,r*r-chord*chord/4)), r)
                    cx, cy = (x+ax)/2-dy*off/chord, (y+ay)/2+dx*off/chord
                    a = math.atan2(ay-cy, ax-cx)
                    turn = 2*math.asin(chord/(2*r))
                    for f in np.linspace(0,1,13)[1:-1]:
                        rows.append((cx+abs(r)*math.cos(a+f*turn),cy+abs(r)*math.sin(a+f*turn)))
            rows.append((x,y))
        rows.sort()
        return [r[0] for r in rows],[r[1] for r in rows]

    def level(self, name, x):
        if not name: return 0
        if name == "inrun-top": return sample(self.hill["inrun"],x)[0]+self.drop
        if name in ("dhill-top","terrain"):
            return self.surface(x)[0]+self.drop if x>=0 else self.level("inrun-top",x)-2
        if name in ("dhill-left","dhill-right"):
            return self.surface(x)[1]*(.5 if name=="dhill-left" else -.5)
        if name in ("inrun-left","inrun-right") and name not in self.profiles:
            return 1.3 if name=="inrun-left" else -1.3
        xs, ys = self.profile_points(name)
        return float(np.interp(x,xs,ys))

    @cache
    def surface(self,x):
        key = "landing" if x <= self.hill["landing"][-1]["x"] else "outrun"
        return sample(self.hill[key],x)

    def endpoint(self,e,i):
        x = self.origins.get(attr(e,"refx"+i,"refx"),0)+float(attr(e,"x"+i,"x"))
        y = self.level(attr(e,"refy"+i,"refy",default=None),x)+float(attr(e,"y"+i,"y"))-self.drop
        z = self.level(attr(e,"refz"+i,"refz",default=None),x)+float(attr(e,"z"+i,"z"))
        return np.array([x,y,-z])

    def beam(self,e,a,b,c):
        axis = b-a
        length = np.linalg.norm(axis)
        if length < 1e-6: return
        axis /= length
        up = np.array([number(e,"n_x"),number(e,"n_y",1),-number(e,"n_z")])
        side = np.cross(axis,up)
        if np.linalg.norm(side)<1e-6: side=np.cross(axis,[1,0,0])
        side /= np.linalg.norm(side)
        up = np.cross(side,axis)
        edges = int(e.get("edges",4))
        square = e.get("rect")=="true" and edges==4
        profile = [(math.cos(t),math.sin(t)) for t in np.linspace(0,2*math.pi,edges,endpoint=False)]
        if square: profile = [(1,1),(-1,1),(-1,-1),(1,-1)]
        rings = []
        for i,centre in [("1",a),("2",b)]:
            rad = float(attr(e,"r"+i,"r",default=.05))
            rb = float(attr(e,"r"+i+"b","rb",default=rad))
            rings.append([centre+side*(u*rad)+up*(v*rb) for u,v in profile])
        for j in range(edges):
            k=(j+1)%edges
            self.mesh.quad(rings[0][j],rings[0][k],rings[1][k],rings[1][j],c)
            if e.get("end1")=="true": self.mesh.tri(a,rings[0][k],rings[0][j],c)
            if e.get("end2")=="true": self.mesh.tri(b,rings[1][j],rings[1][k],c)

    def pillar(self,e,c):
        a,b = (self.endpoint(e,i)[0] for i in ("1","2"))
        for index in range(int(e.get("count",1))):
            offset=index*number(e,"step")
            # Longitudinal members must follow the curved running surface.
            follows_profile = any("refy" in k or "refz" in k or "reflz" in k or "refrz" in k for k in e.attrib)
            spans=max(1,math.ceil(abs(b-a)/.65)) if follows_profile else 1
            last=None
            for j in range(spans+1):
                f=j/spans
                x=a+(b-a)*f+offset
                ring=[]
                for height,side in [("b","r"),("b","l"),("t","l"),("t","r")]:
                    def coord(prefix,axis,base):
                        common=float(attr(e,prefix+axis,axis))
                        v1=number(e,prefix+axis+"1",common)
                        v2=number(e,prefix+axis+"2",common)
                        return self.level(base,x)+v1+(v2-v1)*f
                    y=coord(height,"y",attr(e,height+"refy","refy",default=None))-self.drop
                    y+=number(e,"ntop" if height=="t" else "nbottom")
                    z=coord(side,"z",attr(e,height+"ref"+side+"z","ref"+side+"z","refz",default=None))
                    ring.append((x,y,-z))
                if last is None:
                    if e.get("rear") != "false": self.mesh.quad(*ring,c)
                else:
                    for k,face in enumerate(("bottom","left","top","right")):
                        if e.get(face) != "false":
                            self.mesh.quad(last[k],last[(k+1)%4],ring[(k+1)%4],ring[k],c)
                last=ring
            if e.get("front") != "false": self.mesh.quad(*reversed(last),c)

    def group_endpoint(self,e,i,centre,offset):
        x=centre[0]+offset[0]
        refy=attr(e,"refy"+i,"refy",default=None)
        y=(self.level(refy,x)+float(attr(e,"y"+i,"y"))-self.drop if refy else centre[1])+offset[1]
        refz=attr(e,"refz"+i,"refz",default=None)
        z=(self.level(refz,x)+float(attr(e,"z"+i,"z")) if refz else centre[2])+offset[2]
        return np.array([x,y,z])

    def models(self,root):
        models={model.get("id"):model for model in root.findall("model")}
        for instance in root.findall("model-instance"):
            model=models.get(instance.get("id"))
            if model is None: continue
            translation=np.array([number(instance,"x"),number(instance,"y")-self.drop,-number(instance,"z")])
            for batch in model.findall("batch"):
                vertices={v.get("id"):(np.array([number(v,"x"),number(v,"y"),-number(v,"z")]),
                                       int(v.get("diffuse","0xcccccc"),0)) for v in batch.findall("vertex")}
                for face in batch.findall("face"):
                    corners=[vertices[face.get(k).split("/")[0]] for k in ("v1","v2","v3")]
                    self.mesh.tri(*(translation+corner[0] for corner in corners),corners[0][1])

    def structures(self,root):
        for e in root:
            if e.tag not in ("beam","beamgroup","pillar","railing"): continue
            if e.tag == "railing" and e.get("refy") == "p-zero" and number(e,"h") < 0:
                continue
            c=int(e.get("c","0xcccccc"),0)
            a,b=(self.endpoint(e,i) for i in ("1","2"))
            if e.tag=="beam": self.beam(e,a,b,c)
            elif e.tag=="pillar": self.pillar(e,c)
            elif e.tag=="beamgroup":
                if (e.get("refy")=="inrun-top" and "dz" in e.attrib
                        and "z1" not in e.attrib and "z2" not in e.attrib):
                    a[2]=b[2]=0
                span=b-a
                length=np.linalg.norm(span)
                step=number(e,"step")
                if step<=0 or length<1.e-6: continue
                count=max(1,round(length/step)) if e.get("fitstep")=="true" else int(length/step)
                offsets=[np.array([float(attr(e,"dx"+i,"dx")),float(attr(e,"dy"+i,"dy")),
                                   -float(attr(e,"dz"+i,"dz"))]) for i in ("1","2")]
                for j in range(count+1):
                    centre=a+span*(j/count if e.get("fitstep")=="true" else j*step/length)
                    self.beam(e,self.group_endpoint(e,"1",centre,offsets[0]),
                              self.group_endpoint(e,"2",centre,offsets[1]),c)
            else:
                h=number(e,"h")
                last=None
                for f in np.linspace(0,1,max(2,math.ceil(abs(b[0]-a[0])/.4)+1)):
                    x,y,z=a+(b-a)*f
                    ry=e.get("refy")
                    if ry: y=self.level(ry,x)-self.drop+(1-f)*float(attr(e,"y1","y"))+f*float(attr(e,"y2","y"))
                    low=self.level(e.get("brefy"),x)-self.drop if e.get("brefy") else y
                    high=self.level(e.get("trefy"),x)-self.drop if e.get("trefy") else y+h+(number(e,"h2",h)-h)*f
                    row=[(x,low,z),(x,high,z)]
                    if last: self.mesh.quad(last[0],last[1],row[1],row[0],c)
                    last=row

    def winter(self,root):
        anchors = self.hill["measuredMarkers"]
        distance = [0]+[a["distanceMeters"] for a in anchors]
        stations = [0]+[a["x"] for a in anchors]
        def x_at(d):
            i = min(len(distance)-2,max(0,bisect_right(distance,d)-1))
            return stations[i]+(d-distance[i])*(stations[i+1]-stations[i])/(distance[i+1]-distance[i])
        def snow(x,z):
            return (x,self.surface(x)[0]+.018,-z)
        # Reuse the author's outlined numerals for the metre plates on both sides.
        digits = {}
        for i,name in enumerate("zero one two three four five six seven eight nine".split()):
            batch=root.find(f"model[@id='font2-{name}']/batch")
            vertices={v.get("id"):(number(v,"z"),number(v,"y")) for v in batch.findall("vertex")}
            digits[str(i)]=[[vertices[f.get(k).split("/")[0]] for k in ("v1","v2","v3")] for f in batch.findall("face")]
        for marker in root.findall("dhill/distance-marker"):
            side=1 if marker.get("refz")=="dhill-left" else -1
            first,last=map(int,marker.get("distances").split("-"))
            for d in range(first,last+1):
                if d % 5: continue
                x=x_at(d)+number(marker,"dx")
                y,width=self.surface(x)
                z=side*width/2+number(marker,"dz")
                size=number(marker,"font-size")
                base=y+number(marker,"ny")+number(marker,"dy")
                def plate(u,v,offset=0):
                    return (x-side*u,base+v,-z+side*offset)
                radius=number(marker,"r")
                corners=[plate(radius*math.cos(t),radius*math.sin(t)) for t in (0,math.pi/2,math.pi,3*math.pi/2)]
                self.mesh.quad(*corners,int(marker.get("color"),0))
                text=str(d)
                for j,digit in enumerate(text):
                    for face in digits[digit]:
                        vertices=[plate((j-(len(text)-1)/2)*size*.62+(u-.0625)*size/.125,
                                        v*size/.125-size*.5,.008) for u,v in face]
                        self.mesh.tri(*vertices,int(marker.get("font-color"),0))
        for e in root.find("dhill/custom-markings/winter"):
            if "f" in (e.get("refd"),e.get("refd1"),e.get("refd2")):
                continue  # No absolute fall-line station supplied in this XML.
            if e.tag=="banner":
                x1,x2=x_at(number(e,"d1")),x_at(number(e,"d2"))
                for side in (-1,1):
                    prev=None
                    for x in np.linspace(x1,x2,math.ceil(x2-x1)+1):
                        z=side*self.surface(x)[1]/2
                        row=[snow(x,z),snow(x,z-side*number(e,"w"))]
                        if prev: self.mesh.quad(*prev,row[1],row[0],int(e.get("c"),0))
                        prev=row
                continue
            for j in range(int(e.get("count",1))):
                ends=[]
                for i in ("1","2"):
                    x=x_at(float(attr(e,"d"+i,"d"))+j*number(e,"step"))
                    side={"left":1,"right":-1,None:0}[e.get("refz"+i)]
                    ends.append(np.array([x,number(e,"z"+i)+side*self.surface(x)[1]/2]))
                a,b=ends
                if e.tag=="spray":
                    w=number(e,"w")/2
                    self.mesh.quad(snow(a[0]-w,a[1]),snow(a[0]+w,a[1]),
                                   snow(b[0]+w,b[1]),snow(b[0]-w,b[1]),int(e.get("c"),0))
                elif e.tag=="twigs":
                    size=number(e,"size")/2
                    count=max(1,round(np.linalg.norm(b-a)/number(e,"space")))
                    for i in range(count):
                        x,z=a+(b-a)*((i+.5)/count)
                        self.mesh.quad(snow(x-size,z),snow(x,z+size),snow(x+size,z),
                                       snow(x,z-size),0x254532)

        fence=root.find("dhill/fence")
        for side in (-1,1):
            last=None
            for x in np.linspace(number(fence,"d0"), self.hill["outrun"][-1]["x"],64):
                y,w=self.surface(x)
                row=[(x,y,side*w/2),(x,y+number(fence,"h"),side*w/2)]
                if last: self.mesh.quad(*last,row[1],row[0],int(fence.get("c"),0))
                last=row


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("xml",type=Path)
    args=parser.parse_args()
    root=ET.parse(args.xml).getroot()
    path=HILLS/"zakopane.json"
    hill=sport(root,json.loads(path.read_text(encoding="utf-8")))
    venue=Venue(root,hill)
    venue.structures(root)
    venue.models(root)
    venue.winter(root)
    venue.mesh.save(HILLS/"environments"/"zakopane-v14.glb",hill)
    # Keep one station per line so the generated course is easy to review.
    lines=json.dumps(hill,indent=2,ensure_ascii=False).splitlines()
    content=re.sub(r"    \{\n((?:      [^\n]+\n)+)    \}",
                   lambda m:"    { "+ " ".join(line.strip() for line in m[1].splitlines())+" }",
                   "\n".join(lines))
    path.write_text(content+"\n",encoding="utf-8")


if __name__=="__main__":
    main()
