"""The frame rate over the tours of tools/play/tour (12 far apart points of a level,
the view turning), out of build/vita/fps_LEVEL: run.txt (vita_deploy.py run with
--watchdog 172 --clean and FrameTimeLog 1), frametime.log and d3d8.log. Frames over
100 ms are listed apart. Last: the backend's ms by the draws of a frame.

    python3 -I tools/tour_fps.py
"""
import glob
import os
import re
import statistics as s
R=[];O={}
for D in sorted(glob.glob("build/vita/fps_*")):
    if not os.path.exists(D+"/frametime.log"): continue
    log=open(D+"/run.txt",errors="replace").read(); m=re.search(r"script: ([\d.]+) s, section 1",log); sec=float(m[1])
    F=[(float(a),float(b),c) for a,b,c in re.findall(r"(?m)^ *([\d.]+) +([\d.]+) ms:(.*)$",open(D+"/frametime.log",errors="replace").read())]
    T=172.;G=[]
    for t,ms,p in reversed(F): G.append((T-sec,ms,p)); T-=ms/1000
    G.reverse(); Z=[g for g in G if 34<=g[0]<=100]; H=[g for g in Z if g[1]>100]; N=sorted(g[1] for g in Z if g[1]<=100)
    q=lambda p:N[int(p*(len(N)-1))]
    # by whole seconds: the worst 2 s
    sec2=[len([1 for g in Z if a<=g[0]<a+2 and g[1]<=100])/max(.2,sum(g[1] for g in Z if a<=g[0]<a+2 and g[1]<=100)/1000) for a in range(34,99) if sum(a<=g[0]<a+2 and g[1]<=100 for g in Z)>=50]
    l=D.split("fps_")[1]; O[l]=dict(fps=round(1000*len(N)/sum(N),1),low=round(min(sec2)),late=round(100*sum(x>20 for x in N)/len(N),1),p95=q(.95),stops=[(round(g[0],1),round(g[1])) for g in H])
    print(l,"fps %.1f, worst 2 s %.0f, late %.1f%%, p50 %.1f p95 %.1f p99 %.1f |"%(O[l]["fps"],min(sec2),O[l]["late"],q(.5),q(.95),q(.99))," ".join("%.1fs:%.0fms"%(g[0],g[1]) for g in H))
    d=None
    for x in open(D+"/d3d8.log",errors="replace"):
        a=re.match(r"\d+ per frame: draws (\d+)",x); b=re.search(r"backend ([\d.]+), waiting",x)
        if a: d=int(a[1])
        if b and d and d>100: R.append((l,d,float(b[1]))); d=None
for lo in range(200,1800,200):
    w=[r[2] for r in R if lo<=r[1]<lo+200]
    if w: print("draws %d-%d: backend ms median %.1f max %.1f, n %d, over 16.7: %d"%(lo,lo+200,s.median(w),max(w),len(w),sum(x>16.7 for x in w)))
