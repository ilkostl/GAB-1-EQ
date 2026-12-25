#!/usr/bin/env python3
"""Makes index.html, the page inside the plugin, from the web app (web/, unchanged) and the plugin's host.js.
usage: build.py [web app's src folder to take over first]. The few places where the page has to differ are listed in CHANGES; if the
web app changes there, this stops instead of making a page that is wrong."""
import pathlib,re,shutil,sys
d=pathlib.Path(__file__).parent
if len(sys.argv)>1:
    for f in pathlib.Path(sys.argv[1]).iterdir():
        if f.is_file(): shutil.copyfile(f,d/'web'/f.name)
cmake=(d.parent/'CMakeLists.txt').read_text()
version=re.search(r'^project\(GABSAMPLER VERSION ([0-9.]+)\)',cmake,re.M)[1];name=re.search(r'^set\(VISIBLE_NAME "(.+)"\)',cmake,re.M)[1]
CHANGES={
'body.html':[('@VERSION@',version),('GAB-SAMPLER<small',name+'<small')],
'ui.js':[
 # Safari before 16.4 does not know "not after": the same two searches without it
 (r"const hits=[...n.matchAll(/(?<![A-Za-z])([A-Ga-g])([#sb]?)(-[12](?!\d)|-?\d)(?!\d)/g)];",
  r"const hits=[...n.matchAll(/([A-Ga-g])([#sb]?)(-[12](?!\d)|-?\d)(?!\d)/g)].filter(m=>!/[A-Za-z]/.test(n[m.index-1]||''));"),
 (r"const q=[...n.matchAll(/(?<!\d)(\d{2,3})(?!\d)/g)].map(x=>+x[1])", r"const q=(n.match(/\d+/g)||[]).filter(x=>x.length==2||x.length==3).map(x=>+x)"),
 # delays that follow the tempo follow the DAW's
 ("fb:b*.95,tone:c,level:fdb(d),spread:e,", "beats:x.sync?DIVB[Math.round(a*10)]:0,beatsRight:x.sync&&x.t=='sdelay'?DIVB[Math.round(h*10)]:0,fb:b*.95,tone:c,level:fdb(d),spread:e,"),
 # the session is part of the project, so it has to be up to date when the DAW saves
 ("data:keep({st,fx,master,lay})}).catch(()=>{}),500)}", "data:keep({st,fx,master,lay})}).catch(()=>{}),20)}"),
 ("could not be found in this browser's storage. Load ${miss==1?'it':'them'} again.`)", "could not be found${lost.length?', for example '+lost[0]:''}. Put ${miss==1?'it':'them'} back there, or load ${miss==1?'it':'them'} again.`),lost=[]"),
 ("'This browser window could not store the MIDI links, so they will be gone after a reload.'", "'The MIDI links could not be written to the disk.'"),
 ("'Could not save: this browser window has no storage left or does not allow it.'", "'Could not save: the disk is full or does not allow it.'"),
]}
# every character outside plain ASCII is written out, so that no browser can get the page's encoding wrong
def plain(s,n):
    f={'html':lambda c:f'&#{ord(c)};','css':lambda c:f'\\{ord(c):x} '}.get(n.split('.')[-1],lambda c:''.join(f'\\u{int.from_bytes(c.encode("utf-16-be")[i:i+2],"big"):04x}' for i in range(0,len(c.encode('utf-16-be')),2)))
    return re.sub(r'[^\x00-\x7f]',lambda m:f(m[0]),s)
def read(n):
    s=(d/'web'/n).read_text()
    for a,b in CHANGES.get(n,[]):
        if s.count(a)!=1: sys.exit(f'{n}: expected exactly once, found {s.count(a)} times: {a}')
        s=s.replace(a,b)
    if '(?<' in re.sub(r'\(\?<[a-z]','',s) and n.endswith('.js'): sys.exit(n+': a lookbehind is left')
    return plain(s,n)
out=f'''<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>{name}</title>
<style>
{read('style.css')}html,body{{overflow:hidden;-webkit-user-select:none;user-select:none}}/* the plugin's name is longer than the web app's */.head .title{{font-size:18.5px;letter-spacing:.3px;position:relative;top:-3px}}.head .title small{{position:absolute;left:1px;top:21px;margin:0;font-size:9px;line-height:9px}}.head .combo{{width:156px;flex-shrink:1}}.head .grp>*{{flex-shrink:0}}.head .grp>.combo{{flex-shrink:1}}.head>.grp:has(#kit){{flex-shrink:1;min-width:0}}@supports (-webkit-nbsp-mode:space){{.out:not(.hs .out) select{{padding-left:9px}}}}#grip{{position:fixed;right:0;bottom:0;width:18px;height:18px;z-index:99;cursor:nwse-resize;opacity:.45;touch-action:none;background:repeating-linear-gradient(135deg,transparent 0 3px,#8b93a3 3px 4px);clip-path:polygon(100% 25%,100% 100%,25% 100%)}}#grip:hover{{opacity:1}}input{{-webkit-user-select:text;user-select:text}}#bpm[hidden],#tap[hidden],#hbpm[hidden]{{display:none!important}}
</style>
</head>
<body>
<div class="wrap">
{read('body.html')}</div>
<script>
{read('engine.js')}
{read('icons.js')}
{{
{plain((d/'host.js').read_text(),'host.js')}
{read('ui.js')}
{read('sfz.js')}
{read('sf2.js')}
}}
</script>
</body>
</html>
'''
assert out.isascii();(d/'index.html').write_text(out);print(len(out.encode()),'bytes')
