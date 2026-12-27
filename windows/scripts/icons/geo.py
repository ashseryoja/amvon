import math
def n(v):
    s=f"{v:.2f}".rstrip('0').rstrip('.'); return '0' if s in('-0','') else s
def pt(p): return f"{n(p[0])} {n(p[1])}"
def pol(cx,cy,r,a): a=math.radians(a); return (cx+r*math.cos(a), cy+r*math.sin(a))
def rot(pts,a,cx=12,cy=12):
    c,s=math.cos(math.radians(a)),math.sin(math.radians(a))
    return [(cx+(x-cx)*c-(y-cy)*s, cy+(x-cx)*s+(y-cy)*c) for x,y in pts]
# ---- elements
def P(d,extra=''): return f'<path d="{d}"{extra}/>'
def W(d,w): return f'<path d="{d}" stroke-width="{n(w)}"/>'
def S(d): return f'<path d="{d}" fill="#fff" stroke="none"/>'
def E(d): return f'<path d="{d}" fill="#fff" fill-rule="evenodd" stroke="none"/>'
def C(x,y,r): return f'<circle cx="{n(x)}" cy="{n(y)}" r="{n(r)}"/>'
def D(x,y,r=1.1): return f'<circle cx="{n(x)}" cy="{n(y)}" r="{n(r)}" fill="#fff" stroke="none"/>'
def R(x0,y0,x1,y1,r): return f'<rect x="{n(x0)}" y="{n(y0)}" width="{n(x1-x0)}" height="{n(y1-y0)}" rx="{n(r)}"/>'
def RS(x0,y0,x1,y1,r): return f'<rect x="{n(x0)}" y="{n(y0)}" width="{n(x1-x0)}" height="{n(y1-y0)}" rx="{n(r)}" fill="#fff" stroke="none"/>'
def G(t,*inner): return f'<g transform="{t}">{"".join(inner)}</g>'
# ---- path strings
def pl(*p,close=False): return 'M'+' L'.join(pt(q) for q in p)+('Z' if close else '')
def arc(cx,cy,r,a0,a1,move=True):
    p,q=pol(cx,cy,r,a0),pol(cx,cy,r,a1); big=int(abs(a1-a0)>180); sw=int(a1>a0)
    return (f"M{pt(p)} " if move else '')+f"A{n(r)} {n(r)} 0 {big} {sw} {pt(q)}"
def circ(cx,cy,r): return f"M{pt((cx-r,cy))} A{n(r)} {n(r)} 0 1 1 {pt((cx+r,cy))} A{n(r)} {n(r)} 0 1 1 {pt((cx-r,cy))}Z"
def head(x,y,a,s=3.7,spread=45):
    p=pol(x,y,s*1.414,a+180-spread); q=pol(x,y,s*1.414,a+180+spread); return pl(p,(x,y),q)
def arcarrow(cx,cy,r,a0,a1,s=3.4,lean=None):
    sg=1 if a1>a0 else -1; tip=pol(cx,cy,r,a1)
    lean=math.degrees(s/2/r)*1.1 if lean is None else lean
    return arc(cx,cy,r,a0,a1)+' '+head(*tip,a1+sg*90-sg*lean,s)
def corner(p,v,q,r):
    ax,ay=p[0]-v[0],p[1]-v[1]; bx,by=q[0]-v[0],q[1]-v[1]; la,lb=math.hypot(ax,ay),math.hypot(bx,by)
    ax/=la;ay/=la;bx/=lb;by/=lb; th=math.acos(max(-1,min(1,ax*bx+ay*by)))
    t=min(r/math.tan(th/2),la*.5,lb*.5); r=t*math.tan(th/2)
    return (v[0]+ax*t,v[1]+ay*t),(v[0]+bx*t,v[1]+by*t),r,int((ax*by-ay*bx)<0),math.pi-th
def rp(pts,r,close=True):
    N=len(pts); rs=r if isinstance(r,(list,tuple)) else [r]*N; d=[]
    if not close: d.append('M'+pt(pts[0]))
    for i in (range(N) if close else range(1,N-1)):
        a,b,rr,sw,_=corner(pts[i-1],pts[i],pts[(i+1)%N],rs[i])
        d.append(('M' if not d else 'L')+pt(a)+(f" A{n(rr)} {n(rr)} 0 0 {sw} {pt(b)}" if rr>.01 else ''))
    return ' '.join(d)+('Z' if close else ' L'+pt(pts[-1]))
def grow(pts,d):
    N=len(pts); A=sum(pts[i][0]*pts[(i+1)%N][1]-pts[(i+1)%N][0]*pts[i][1] for i in range(N)); s=1 if A>0 else -1; L=[]
    for i in range(N):
        (x0,y0),(x1,y1)=pts[i],pts[(i+1)%N]; l=math.hypot(x1-x0,y1-y0); nx,ny=s*(y1-y0)/l,-s*(x1-x0)/l
        L.append(((x0+nx*d,y0+ny*d),(x1-x0,y1-y0)))
    out=[]
    for i in range(N):
        (p,u),(q,v)=L[i-1],L[i]; k=u[0]*v[1]-u[1]*v[0]; t=((q[0]-p[0])*v[1]-(q[1]-p[1])*v[0])/k
        out.append((p[0]+u[0]*t,p[1]+u[1]*t))
    return out
def solid(pts,r): # outer edge of the stroked rounded polygon
    return rp(grow(pts,.8),[q+.8 for q in r] if isinstance(r,(list,tuple)) else r+.8)
def cap(pts,w=1.7): # outline of a round-capped polyline, for cut-outs
    h=w/2; segs=list(zip(pts,pts[1:])); 
    def nm(s): (x0,y0),(x1,y1)=s; l=math.hypot(x1-x0,y1-y0); return (-(y1-y0)/l*h,(x1-x0)/l*h)
    def side(ss):
        o=[]
        for i,s in enumerate(ss):
            m=nm(s); a=(s[0][0]+m[0],s[0][1]+m[1]); b=(s[1][0]+m[0],s[1][1]+m[1])
            if i==0:o.append('L'+pt(a))
            if i+1<len(ss):
                k=nm(ss[i+1]); cr=m[0]*k[1]-m[1]*k[0]; v=s[1]
                if cr>0: # turning towards this side: inner
                    f=2*h*h/((m[0]+k[0])**2+(m[1]+k[1])**2)*1; o.append('L'+pt((v[0]+(m[0]+k[0])*f,v[1]+(m[1]+k[1])*f)))
                else: o.append('L'+pt(b)+f" A{n(h)} {n(h)} 0 0 0 {pt((v[0]+k[0],v[1]+k[1]))}")
            else: o.append('L'+pt(b))
        return o
    f=side(segs); b=side([(q,p) for p,q in reversed(segs)])
    f[0]='M'+f[0][1:]; b0=b[0][1:]; start=f[0][1:].split(' A')[0]
    return ' '.join(f)+f" A{n(h)} {n(h)} 0 0 0 {b0} "+' '.join(b[1:])+f" A{n(h)} {n(h)} 0 0 0 {start}Z"
def xcut(cx,cy,l,w=1.7,a=45):
    h=w/2; q=rot([(cx+x,cy+y) for x,y in [(h,-h),(l,-h),(l,h),(h,h),(h,l),(-h,l),(-h,h),(-l,h),(-l,-h),(-h,-h),(-h,-l),(h,-l)]],a,cx,cy)
    A=f" A{n(h)} {n(h)} 0 0 1 "
    return f"M{pt(q[0])} L{pt(q[1])}{A}{pt(q[2])} L{pt(q[3])} L{pt(q[4])}{A}{pt(q[5])} L{pt(q[6])} L{pt(q[7])}{A}{pt(q[8])} L{pt(q[9])} L{pt(q[10])}{A}{pt(q[11])}Z"
# ---- cubic segments, to interrupt outlines near something in front
def Lc(p,q): return (p,(p[0]+(q[0]-p[0])/3,p[1]+(q[1]-p[1])/3),(p[0]+(q[0]-p[0])*2/3,p[1]+(q[1]-p[1])*2/3),q)
def Ac(cx,cy,r,a0,a1,ry=None):
    ry=ry or r; k=max(1,math.ceil(abs(a1-a0)/60)); o=[]; st=(a1-a0)/k; h=4/3*math.tan(math.radians(st)/4)
    for i in range(k):
        a,b=math.radians(a0+st*i),math.radians(a0+st*(i+1)); p=(cx+r*math.cos(a),cy+ry*math.sin(a)); q=(cx+r*math.cos(b),cy+ry*math.sin(b))
        o.append((p,(p[0]-h*r*math.sin(a),p[1]+h*ry*math.cos(a)),(q[0]+h*r*math.sin(b),q[1]-h*ry*math.cos(b)),q))
    return o
def Rc(x0,y0,x1,y1,r): return Pc([(x0,y0),(x1,y0),(x1,y1),(x0,y1)],r)
def Pc(pts,r,close=True):
    N=len(pts); o=[]; last=None; first=None
    if not close: last=pts[0]
    for i in (range(N) if close else range(1,N-1)):
        a,b,rr,sw,turn=corner(pts[i-1],pts[i],pts[(i+1)%N],r); v=pts[i]
        if last: o.append(Lc(last,a))
        else: first=a
        t=math.dist(a,v); k=4/3*math.tan(turn/4)*rr/t if t>1e-6 else 0
        o.append((a,(a[0]+(v[0]-a[0])*k,a[1]+(v[1]-a[1])*k),(b[0]+(v[0]-b[0])*k,b[1]+(v[1]-b[1])*k),b)); last=b
    o.append(Lc(last,first if close else pts[-1])); return o
def at(s,t): u=1-t; return tuple(u**3*s[0][i]+3*u*u*t*s[1][i]+3*u*t*t*s[2][i]+t**3*s[3][i] for i in(0,1))
def sub(s,a,b):
    def split(s,t):
        L=lambda p,q:(p[0]+(q[0]-p[0])*t,p[1]+(q[1]-p[1])*t)
        a,b,c=L(s[0],s[1]),L(s[1],s[2]),L(s[2],s[3]); d,e=L(a,b),L(b,c); f=L(d,e); return (s[0],a,d,f),(f,e,c,s[3])
    if b<1: s=split(s,b)[0]
    if a>0: s=split(s,a/b)[1]
    return s
def cut(segs,keep):
    out=[]
    for s in segs:
        N=160; ok=[keep(at(s,i/N))>=0 for i in range(N+1)]; i=0
        while i<=N:
            if not ok[i]: i+=1; continue
            j=i
            while j<N and ok[j+1]: j+=1
            def ref(good,bad):
                for _ in range(30):
                    m=(good+bad)/2
                    if keep(at(s,m))>=0: good=m
                    else: bad=m
                return good
            a=0 if i==0 else ref(i/N,(i-1)/N); b=1 if j==N else ref(j/N,(j+1)/N)
            if b-a>1e-4: out.append(sub(s,a,b))
            i=j+1
    runs=[]
    for s in out:
        if runs and math.dist(runs[-1][-1][3],s[0])<1e-3: runs[-1].append(s)
        else: runs.append([s])
    if len(runs)>1 and math.dist(runs[-1][-1][3],runs[0][0][0])<1e-3: runs[0]=runs.pop()+runs[0]
    d=''
    for r in runs:
        if sum(math.dist(s[0],s[3]) for s in r)<.5: continue
        d+=('' if not d else ' ')+'M'+pt(r[0][0])
        for s in r:
            m=at(s,.5); q=((s[0][0]+s[3][0])/2,(s[0][1]+s[3][1])/2)
            d+=(' L'+pt(s[3])) if math.dist(m,q)<.004 else f" C{pt(s[1])} {pt(s[2])} {pt(s[3])}"
        if len(runs)==1 and math.dist(r[0][0],r[-1][3])<1e-3: d+='Z'
    return d
def off_circle(cx,cy,r): return lambda p: math.dist(p,(cx,cy))-r
def off_box(x0,y0,x1,y1,g):
    def f(p):
        dx=max(x0-p[0],p[0]-x1); dy=max(y0-p[1],p[1]-y1)
        return (math.hypot(max(dx,0),max(dy,0)) if dx>0 or dy>0 else max(dx,dy))-g
    return f
def off_line(p,q,g):
    l=math.dist(p,q); return lambda z: abs((q[0]-p[0])*(z[1]-p[1])-(q[1]-p[1])*(z[0]-p[0]))/l-g
def off_seg(p,q,g):
    l2=math.dist(p,q)**2
    def f(z):
        t=max(0,min(1,((z[0]-p[0])*(q[0]-p[0])+(z[1]-p[1])*(q[1]-p[1]))/l2)); return math.dist(z,(p[0]+t*(q[0]-p[0]),p[1]+t*(q[1]-p[1])))-g
    return f
def meet(a,ra,b,rb): # the two points where two circles cross
    d=math.dist(a,b); x=(ra*ra-rb*rb+d*d)/2/d; h=math.sqrt(ra*ra-x*x); u=((b[0]-a[0])/d,(b[1]-a[1])/d)
    return [(a[0]+u[0]*x-u[1]*h*s,a[1]+u[1]*x+u[0]*h*s) for s in(1,-1)]
def spark(x,y,r): # four-pointed star
    k=r*.2; m=r*.62
    q=lambda *v:' '.join(pt((x+a,y+b)) for a,b in v)
    return f"M{q((0,-r))} C{q((k*.7,-m*.75),(m*.75,-k*.7),(r,0))} C{q((m*.75,k*.7),(k*.7,m*.75),(0,r))} C{q((-k*.7,m*.75),(-m*.75,k*.7),(-r,0))} C{q((-m*.75,-k*.7),(-k*.7,-m*.75),(0,-r))}Z"
