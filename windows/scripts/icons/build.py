#!/usr/bin/env python3
# Writes src/Design/symbols/*.svg from icons.py and checks them.
#   build.py                  all icons
#   build.py --sheet a.png    also a contact sheet of them (Mac only; names after the file: only those) and the drawing bounds
import os,re,sys,subprocess,tempfile,xml.etree.ElementTree as ET
HERE=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0,HERE); sys.dont_write_bytecode=True
from icons import I
OUT=os.path.normpath(os.path.join(HERE,'..','..','src','Design','symbols'))
TAGS={'svg','path','rect','circle','ellipse','line','polyline','polygon','g'}
ATTRS={'viewBox','fill','stroke','stroke-width','stroke-linecap','stroke-linejoin','d','x','y','width','height','rx','ry','cx','cy','r','transform','fill-rule'}
HEAD='<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="#fff" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round">'
os.makedirs(OUT,exist_ok=True)
for name,body in I.items():
    with open(os.path.join(OUT,name+'.svg'),'w',newline='\n') as f: f.write(HEAD+re.sub(r'\s+([MZ])',r'\1',body)+'</svg>\n')
files=sorted(f for f in os.listdir(OUT) if f.endswith('.svg')); stray=[f for f in files if f[:-4] not in I]
for f in files:
    for e in ET.parse(os.path.join(OUT,f)).iter():
        assert e.tag.split('}')[1] in TAGS,(f,e.tag)
        assert not set(e.attrib)-ATTRS,(f,e.attrib)
        assert all(e.get(q) in(None,'none','#fff') for q in('fill','stroke')),(f,e.attrib)
        assert not re.search(r'nan|inf|e-?\d',e.get('d') or ''),(f,e.get('d'))
print(len(I),'icons,',len(files),'files in',OUT,'· not in icons.py:' if stray else '',*stray)
if '--sheet' in sys.argv:
    a=sys.argv[sys.argv.index('--sheet')+1:]; tool=os.path.join(tempfile.gettempdir(),'amvon-icon-sheet'); src=os.path.join(HERE,'sheet.swift')
    if not os.path.exists(tool) or os.path.getmtime(tool)<os.path.getmtime(src):
        sdk='/Library/Developer/CommandLineTools/SDKs/MacOSX26.5.sdk'
        subprocess.run(['swiftc','-O',*(['-sdk',sdk] if os.path.exists(sdk) else []),src,'-o',tool],check=True)
    names=a[1:] or sorted(I); big=len(names)<=60
    subprocess.run([tool,OUT,a[0],'10' if big else '16','110' if big else '96',*names],check=True)
