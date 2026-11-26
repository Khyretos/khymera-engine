"""A 3D look at a generated dungeon with primitive stand-in boxes, one colour per kit role (task 173).

The Synty meshes are not in the cloud, so the pieces a theme picks are drawn as boxes of their measured size in a
colour by role (floor grey, wall brown, light yellow, plant green, container brown, rock blue-grey, prop cream).
Walls are cut down to 1.6 m so the room can be seen. It writes a Lua script for check_game to run:

    ./kke gen dungeon --seed 7 --mission grammar --dressing crypt --out layout.json
    python3 tools/gen/standin_view.py layout.json out/scripts/main.lua [entrance|all]
    tools/check_game starter_game --scripts out/scripts --shot crypt.jpg --headless
"""
import json
import math
import pathlib
import sys

layout_file, out = sys.argv[1], sys.argv[2]
mode = sys.argv[3] if len(sys.argv) > 3 else 'entrance'
l = json.load(open(layout_file))
kit_file = pathlib.Path(__file__).resolve().parents[2] / 'assets' / 'kits' / (l['packs'][0] if l.get('packs') else 'POLYGON_Dungeon')
kit_file = kit_file.with_name(kit_file.name + '.kit.json')
kit = {p['name']: p for p in json.load(open(kit_file))['pieces']}
colour={'floor':(0.33,0.32,0.30),'wall':(0.42,0.38,0.34),'door':(0.62,0.40,0.18),'light':(1.0,0.78,0.15),'pillar':(0.72,0.72,0.66),
 'rock':(0.48,0.48,0.54),'prop':(0.92,0.9,0.78),'container':(0.55,0.33,0.14),'plant':(0.22,0.62,0.26),'road':(0.28,0.28,0.34),
 'furniture':(0.5,0.3,0.4),'trim':(0.6,0.6,0.6)}
dflt={'light':(0.3,0.9,0.3),'prop':(0.5,0.7,0.5),'container':(0.7,0.6,0.7),'plant':(1.0,1.0,2.0)}
rows=[]
g0=l['grid']; c0=g0['cell']; n0=l['nodes'][0]
SX=(n0['cell'][0]+n0['size'][0]/2-g0['width']/2)*c0; SZ=(n0['cell'][1]+n0['size'][1]/2-g0['height']/2)*c0
for p in l['placements']:
    k=kit.get(p['asset'])
    role=k['role'] if k else 'prop'
    b=k.get('bounds') if k else None
    s=p.get('scale',[1,1,1])
    if b:
        size=[(b[1][i]-b[0][i]) for i in range(3)]
        size=[max(0.15,size[0]*s[0]),max(0.1,size[1]*s[1]),max(0.15,size[2]*s[2])]
        off=[(b[0][0]+b[1][0])/2*s[0],0,(b[0][2]+b[1][2])/2*s[2]]
    else:
        size=[1,1,1]; off=[0,0,0]
    if role=='floor':
        size=[l['grid']['cell']*0.98,0.2,l['grid']['cell']*0.98]; off=[0,0,0]
    if role=='wall': size[1]=min(size[1],1.6)
    size=[min(v,6.0) for v in size]
    c=colour.get(role,(0.6,0.6,0.6))
    if role not in ('floor','wall'): c=tuple(min(1.0,v*1.25) for v in c)
    y=p['pos'][1]+(b[0][1]+b[1][1])/2*s[1] if b else p['pos'][1]+size[1]/2
    if role=='wall': y=p['pos'][1]+size[1]/2
    if role=='floor': y=p['pos'][1]-0.1
    yaw=p['yaw']; a=math.radians(yaw)
    ox=off[0]*math.cos(a)+off[2]*math.sin(a); oz=-off[0]*math.sin(a)+off[2]*math.cos(a)
    rows.append((p['pos'][0]+ox-SX,y,p['pos'][2]+oz-SZ,yaw,size[0],size[1],size[2],c[0],c[1],c[2]))
# camera: over the first node (entrance) or the whole dungeon
g=l['grid']; cell=g['cell']; W,H=g['width'],g['height']
def world(cx,cy): return ((cx+0.5-W/2)*cell,(cy+0.5-H/2)*cell)
n=l['nodes'][0]
mx,mz=0.0,0.0
if mode=='entrance':
    cam=(mx+6,26,mz+24); look=(mx+6,0,mz-2)
else:
    cam=(250,170,80); look=(250,0,-10)
with open(out,'w') as f:
    f.write('local boxes = {\n')
    for r in rows: f.write('  {%s},\n'%','.join('%.3f'%v for v in r))
    f.write('}\nlocal cam, look = Vec(%.2f,%.2f,%.2f), Vec(%.2f,%.2f,%.2f)\n'%(cam+look))
    f.write('''for _, b in ipairs(boxes) do
  physics.box { pos = Vec(b[1], b[2], b[3]), size = Vec(b[5], b[6], b[7]), yaw = b[4], color = Vec(b[8], b[9], b[10]), static = true }
end
hook.Add("Think", "view", function() camera.hold(cam, look, { blend = 0 }) end)
''')
print(len(rows),'boxes', g)
