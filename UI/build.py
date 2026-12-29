#!/usr/bin/env python3
"""Makes index.html, the page inside the plugin, from the web app (web/, unchanged) and the plugin's host.js.
usage: build.py [web app's src folder to take over first]. The few places where the page has to differ are listed in CHANGES; if the
web app changes there, this stops instead of making a page that is wrong."""
import pathlib,re,shutil,sys
d=pathlib.Path(__file__).parent
if len(sys.argv)>1:
    for f in pathlib.Path(sys.argv[1]).iterdir():
        if f.is_file() and f.name!='VERSION': shutil.copyfile(f,d/'web'/f.name)
cmake=(d.parent/'CMakeLists.txt').read_text()
version=re.search(r'^project\(GABSAMPLER VERSION ([0-9.]+)\)',cmake,re.M)[1];name=re.search(r'^set\(VISIBLE_NAME "(.+)"\)',cmake,re.M)[1]
CHANGES={
'body.html':[('<div class="title">GAB-SoundCrate','<div class="title">'+name)],
'ui.js':[
 # Safari before 16.4 does not know "not after": the same two searches without it
 (r"const hits=[...n.matchAll(/(?<![A-Za-z])([A-Ga-g])([#sb]?)(-[12](?!\d)|-?\d)(?!\d)/g)];",
  r"const hits=[...n.matchAll(/([A-Ga-g])([#sb]?)(-[12](?!\d)|-?\d)(?!\d)/g)].filter(m=>!/[A-Za-z]/.test(n[m.index-1]||''));"),
 (r"const q=[...n.matchAll(/(?<!\d)(\d{2,3})(?!\d)/g)].map(x=>+x[1])", r"const q=(n.match(/\d+/g)||[]).filter(x=>x.length==2||x.length==3).map(x=>+x)"),
 # delays that follow the tempo follow the DAW's
 ("fb:b*.95,tone:c,level:fdb(d),spread:e,", "beats:x.sync?DIVB[Math.round(a*10)]:0,beatsRight:x.sync&&x.t=='sdelay'?DIVB[Math.round(h*10)]:0,fb:b*.95,tone:c,level:fdb(d),spread:e,"),
 # the session is part of the project, so it has to be up to date when the DAW saves
 ("data:keep({st,fx,master,lay})}).catch(()=>{}),500)}", "data:keep({st,fx,master,lay})}).catch(()=>{}),20)}"),
 ("could not be found in this browser's storage. `", "could not be found. `"),
 ("'This browser window could not store the MIDI links, so they will be gone after a reload.'", "'The MIDI links could not be written to the disk.'"),
 ("'Could not save: this browser window has no storage left or does not allow it.'", "'Could not save: the disk is full or does not allow it.'"),
],
'live.js':[
 ("'This browser window could not store the set list, so it will be gone after a reload.'", "'The set list could not be written to the disk.'"),
 ("stepper('bpm','TEMPO',st.bpm,", "stepper('bpm','TEMPO',songBpm(),"),
],
'files.js':[
 ("async function saveAs(name,ext,make){let h=null;", "const saveAs=(...a)=>host.saveAs(...a);async function saveAsWeb(name,ext,make){let h=null;"),
 (" await Promise.all(saving);const all=[],missing=[]", " ks=await host.modern(ks);const all=[],missing=[]"),
 ("blob:new Blob([PACK.mark,u32(PACK.format),u32(j.length),j,...b.map(s=>s.blob)],{type:'application/octet-stream'})", "blob:host.packed(j,b)"),
 ("sizeOf.set(id,n)},16);", "sizeOf.set(id,n)},400);"),
 # kits are files here, so the window can say where
 (" return `<b>WHERE THEY ARE</b>", " return `<b>WHERE THEY ARE</b> Your ${pl(n('inst'),'preset')} and ${pl(n('drum'),'kit')} (${wait?'…':fsize(sum)}, samples included) are files on this computer, in <i>${esc(plug.info.folder)}</i>. <button class=\"btn\" data-reveal>SHOW</button> Samples you loaded stay where they are, so do not move them, and keep a BACKUP.`;return `<b>WHERE THEY ARE</b>"),
 ("const b=await s.blob.arrayBuffer();\n   if(/^[0-9a-f]{40}$/.test(s.id)&&crypto.subtle&&[...new Uint8Array(await crypto.subtle.digest('SHA-1',b))].map(x=>x.toString(16).padStart(2,'0')).join('')!=s.id)throw bad('damaged');\n   await store.put('samples',{key:s.id,blob:new Blob([b])});", "const e=await host.take(s);if(e)throw bad(e);"),
 ("does not fit: this browser has no storage left. Nothing", "does not fit: the disk is full. Nothing"),
 ("console.warn(e);toast('The file could not be written. Is there enough room on the disk?')", "console.warn(e);toast(e.sample?`The file was not written: the sample \"${e.sample.split(/[\\\\/]/).pop()}\" has been changed or removed since it was loaded.`:'The file could not be written. Is there enough room on the disk?')"),
],
'missing.js':[
 ("shaOf=async b=>[...new Uint8Array(await crypto.subtle.digest('SHA-1',b))].map(x=>x.toString(16).padStart(2,'0')).join('')", "shaOf=b=>host.sha(b)"),
 ("put=async(id,buf)=>{try{await store.put('samples',{key:id,blob:new Blob([buf])})}", "put=async(id,buf)=>{try{await store.put('samples',{key:id,blob:buf})}"),
 ("const b=await (await f.file()).arrayBuffer();return {b,h:await shaOf(b)}", "const b=await raw(await f.file());return {b,h:await shaOf(b)}"),
 ("const b=await x.arrayBuffer(),h=await shaOf(b);", "const b=await raw(x),h=await shaOf(b);"),
 ("const b=await (await f.file()).arrayBuffer();await store.put('samples',{key:h,blob:new Blob([b])});", "const b=await raw(await f.file());await store.put('samples',{key:h,blob:b});"),
 ("if(full)toast('This browser has no storage left for more samples.')}", "if(full)toast('The disk is full.')}"),
 ("console.warn(e);toast('This browser has no storage left for more samples.')}", "console.warn(e);toast('The disk is full.')}"),
 ("const asEntry=f=>({name:f.name,path:f.webkitRelativePath||f.path||f.name,file:async()=>f});", "const asEntry=f=>f.disk!=null?Object.assign(f,{path:f.webkitRelativePath||f.path||f.name}):({name:f.name,path:f.webkitRelativePath||f.path||f.name,file:async()=>f});"),
 (" linked again and kept in the app.</p>", " linked again.</p>"),
]}
# the setup window: the sound card is the plugin's business (host.js)
def setup(s):
    a=s.index("${host.canOut()?`<div class=\"sr2\">");b=s.index("</section>",a);s=s[:a]+"${host.html()}"+s[b:]
    a="${h.run?`Latency ${h.lat} ms`:esc(h.snd)}";assert s.count(a)==1;return s.replace(a,"${esc(host.head())}")
# every character outside plain ASCII is written out, so that no browser can get the page's encoding wrong
def plain(s,n):
    f={'html':lambda c:f'&#{ord(c)};','css':lambda c:f'\\{ord(c):x} '}.get(n.split('.')[-1],lambda c:''.join(f'\\u{int.from_bytes(c.encode("utf-16-be")[i:i+2],"big"):04x}' for i in range(0,len(c.encode('utf-16-be')),2)))
    return re.sub(r'[^\x00-\x7f]',lambda m:f(m[0]),s)
def read(n):
    s=(d/'web'/n).read_text()
    for a,b in CHANGES.get(n,[]):
        if s.count(a)!=1: sys.exit(f'{n}: expected exactly once, found {s.count(a)} times: {a}')
        s=s.replace(a,b)
    if n=='setup.js': s=setup(s)
    if '(?<' in re.sub(r'\(\?<[a-z]','',s) and n.endswith('.js'): sys.exit(n+': a lookbehind is left')
    return plain(s,n)
out=f'''<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>{name}</title>
<style>
{read('style.css')}{plain((d/'plugin.css').read_text(),'plugin.css')}</style>
</head>
<body>
<div class="wrap">
{read('body.html')}</div>
<script>
{read('engine.js')}
{read('icons.js')}
{{
{plain((d/'host.js').read_text().replace('@VERSION@',version),'host.js')}
{chr(10).join(read(n+'.js') for n in ['ui','live','files','share','missing','learn','panel','lights','setup','sfz','sf2'])}
}}
</script>
</body>
</html>
'''
assert out.isascii();(d/'index.html').write_text(out);print(len(out.encode()),'bytes')
