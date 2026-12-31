#!/bin/sh
# Inside the build container, after setup.sh and a simulator build with System and MemoPad (sim.sh): Memo Pad and the
# quick settings on five panel sizes. The picture goes to /work/sweep.png (top: before the settings key, bottom: after).
#   sh tools/docker/run.sh sh /repo/tools/docker/sweep.sh
# app.sh leaves an ARM build of an app in src/, which the simulator cannot run: build the simulator again after it.
cd /work/PumpkinOS
rm -rf /work/sweep; mkdir -p /work/sweep
for p in 600x800 758x1024 1072x1448 1236x1648 1264x1680; do
  sw=${p%x*}; sh=${p#*x}
  # the grid the start script picks, and where the OK of the start warning and the settings key lie
  set -- $(python3 -c "
sw,sh=$sw,$sh
w,h=sw//2,sh//2-64
if h<480: w,h=544*sw//sh,480
s=min(sw/w,sh/(h+64))
print(int((w/2-110)*s), int(((h+64)/2+40)*s), int(0.754*sw), int(sh-26*s), int(sw-191*s), int(sh-83*s), int(0.849*sw))")
  printf '5000 %s %s\n3000 %s %s\n3000 %s %s\n4000 %s %s\n' $1 $2 $3 $4 $5 $6 $7 $4 > /tmp/taps.txt
  rm -rf vfs/app_storage vfs/app_install /tmp/sim /tmp/sim.log; mkdir -p vfs/app_storage vfs/app_install vfs/app_card/PALM /tmp/sim
  cp src/*/*.prc vfs/app_install/; : > vfs/app_card/PALM/dockrow; rm -f vfs/app_card/PALM/rotate
  ( sleep 14; cp "$(ls -t /tmp/sim/*.pgm | head -1)" /work/sweep/$p-1.pgm; sleep 5; cp "$(ls -t /tmp/sim/*.pgm | head -1)" /work/sweep/$p-2.pgm ) 2>/dev/null &
  SIM_PANEL=$p SIM_TAPS=/tmp/taps.txt LD_LIBRARY_PATH=$PWD/bin timeout 24 ./pumpkin -d 1 -f /tmp/sim.log -s libscriptlua ./script/pumpkin_sim.lua >/work/sweep/$p.out 2>&1
  wait
  echo "$p: $(grep -h 'pixel style' /work/sweep/$p.out /tmp/sim.log | head -1 | sed 's/.*pixel style: //') exit-ok=$(grep -c 'pilot_main "Launcher" returned' /tmp/sim.log) crashes=$(grep -c -i 'segmentation\|signal 11' /tmp/sim.log)"
done
python3 - <<'P'
from PIL import Image, ImageDraw
P='600x800 758x1024 1072x1448 1236x1648 1264x1680'.split()
H=600; rows=[]
for i in (1,2):
    ims=[]
    for p in P:
        try: im=Image.open(f'/work/sweep/{p}-{i}.pgm').convert('L')
        except Exception: im=Image.new('L',(600,800),0)
        ims.append(im.resize((im.width*H//im.height,H), Image.LANCZOS))
    rows.append(ims)
W=sum(x.width+16 for x in rows[0])
c=Image.new('L',(W,2*H+40),110); y=0
for ims in rows:
    x=0
    for im in ims: c.paste(im,(x,y)); x+=im.width+16
    y+=H+40
c.save('/work/sweep.png')
P
