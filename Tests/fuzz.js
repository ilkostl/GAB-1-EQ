/* A long random performance on the web app's engine: every effect, compressor, high cut, ring, round robin, blends, pedals, bends, filters,
   loops, mono, channels, outputs. usage: OUT=folder SEED=1 WEB=web/src node -r ./record.js fuzz.js */
const fs=require('fs'),W=process.env.WEB+'/',E=new Function(fs.readFileSync(W+'engine.js','utf8')
 /* version 17 can miss a hit after round robin was switched off and on; the plugin does not */
 .replace('if(!b||!b.length||b.n!=n)','if(!b||!b.length||b.n!=n||b.length==1&&b[0]==last)')
 /* after PANIC a note that began within those 30 ms keeps a shimmer that nobody plays any more; the plugin gives it a new one */
 .replace('v.fd&&!v.st.left);this.sets=','v.fd&&!v.st.left);for(const v of this.v)v.gw=null;this.sets=')+';return soundEngine()')();
const h=fs.readFileSync(W+'host.js','utf8'),cut=(a,b)=>h.slice(h.indexOf(a),h.indexOf(b));
const H=new Function('E','DSP',cut('function builtIn','const host=')+cut('function character','async function decode')+cut('/* two samples blended in one hit','/* the built-in sounds')+';const meta=new Map(),got={},status=()=>{},host={send:m=>got[m.id]=m};return {builtIn,study,got,pairOf}')(E,E);
let s=+process.env.SEED||1;const R=()=>{s=s*48271%2147483647;return s/2147483647},pick=a=>a[Math.floor(R()*a.length)],U=(a,b)=>a+R()*(b-a),I=(a,b)=>Math.floor(U(a,b+1)),yes=p=>R()<p;
const SR=pick([44100,48000,96000]);let r=s;const e=new E.Engine(SR,()=>(r=r*16807%2147483647)/2147483647);
const names=['kick.s','kick.h','snare.s','snare.h','snare.i','hhc','hho','tom1','tom2','floor','crash','ep.h.60','ep.s.36'];
/* a stereo recording as well, with a loop */
const st=(n)=>{const N=Math.round(SR*n),f=U(80,900),a=new Float32Array(N),b=new Float32Array(N);for(let i=0;i<N;i++){const x=Math.exp(-i/N*3);a[i]=.4*x*Math.sin(i*f/SR*6.283)+.05*x*(R()-.5);b[i]=.35*x*Math.sin(i*f*1.003/SR*6.283)+.05*x*(R()-.5)}return [a,b]};
for(const n of names){H.study(n,H.builtIn(n,SR),null,SR);e.msg(H.got[n]);__line({b:n,sr:SR,l:__put(H.got[n].l),x:{...H.got[n],l:0,be:0}})}
for(const n of ['x','y']){const [a,b]=st(1.5);H.study(n,a,b,SR,n=='y'?{sr:SR/2,ls:4000,le:20000}:{});e.msg(H.got[n]);__line({s:n,sr:SR,l:__put(a),r:__put(b),x:{...H.got[n],l:0,r:0,be:0}});names.push(n)}
for(const [a,b] of [['snare.h','snare.i'],['kick.s','kick.h'],['x','y'],['tom1','x']])__line({pair:[a,b],sr:SR,x:H.pairOf(a,b)});
const eq=()=>[[90,1],[350,1],[2500,1],[9000,1]].map(([f])=>({f:Math.min(20000,f*2**U(-1.5,1.5)),g:yes(.4)?U(-15,15):0,q:.3*30**R(),...yes(.2)&&{b:true},...yes(.15)&&{off:true}}));
const FX=()=>[0,1,2].map(()=>{const type=pick(['room','hall','plate','delay','sdelay','mod']);return type=='mod'?{type,mode:I(0,2),rate:.05*160**R(),depth:R(),fb:R(),tone:R(),level:R()}:/delay/.test(type)?{type,time:.02*60**R(),right:type=='sdelay'&&yes(.5)?U(.05,.8):undefined,fb:R()*.95,tone:yes(.3)?1:R(),level:U(0,1.5),spread:R(),low:yes(.5)?0:20*50**R()}:{type,pre:yes(.5)?0:.2*R(),size:R(),decay:.2*40**R(),tone:R()*1.2,thin:yes(.5)?1:U(1,6),level:U(0,1.5),low:yes(.5)?0:20*50**R()}});
const P=i=>i<5?{lay:'drum',ch:0,tr:0,on:!yes(.08),g:U(.2,1.3),pan:U(-1,1),f1:R()*.6,f2:R()*.6,f3:R()*.6,out:pick([0,0,0,1,2,5]),tune:pick([0,0,U(-12,12)]),atk:pick([.5,.5,R()]),att:0,rel:.2,cut:20000,poly:true,choke:pick(['','','1','2']),rr:yes(.8),rrn:I(2,4),ring:yes(.5)?R()*.3:0,buzz:i==1,mode:i==4?'range':'single',from:60,to:72,eqOn:yes(.7),eq:eq(),hc:{on:yes(.5),f:500*40**R(),slope:U(3,15)},comp:{on:yes(.6),thr:U(-50,0),att:1e-4*1000**R(),rel:.02*50**R(),mix:R()}}
 :{lay:'inst',ch:pick([0,0,1,2]),tr:pick([0,0,-12,7]),on:true,g:U(.2,1),pan:U(-1,1),f1:R()*.5,f2:R()*.5,f3:R()*.5,out:pick([0,0,1]),tune:pick([0,U(-2,2)]),atk:.5,att:pick([0,0,.05,.4]),rel:pick([.05,.2,1]),cut:pick([20000,20000,400*50**R()]),low:yes(.6)?0:20*60**R(),poly:yes(.7),choke:'',rr:false,rrn:4,ring:0,mode:'range',from:21,to:108,eqOn:yes(.5),eq:eq(),fix:yes(.15)?I(1,127):0,
  rot:{mode:pick(['A','A','B']),on:yes(.3),fast:yes(.5),drive:yes(.3)?0:R()*1.1,slow:U(.3,2),quick:U(4,9),ramp:.2*40**R(),width:yes(.3)?1:R(),mix:yes(.5)?1:R()},hold:{on:yes(.4),auto:yes(.6),a:U(0,.6),b:U(.4,1),x:.05+.95*R(),m:yes(.5)?1:R(),f:yes(.5)?0:R()*3},
  pad:i==5&&yes(.8)?{fade:.1*40**R(),...yes(.8)&&{fin:.1*40**R()},...yes(.8)&&{lv:R()},no5:yes(.3)}:undefined,sh:yes(i==5?.7:.35)&&!process.env.NOSH?{v:R(),t:.5*20**R(),tone:R(),mo:yes(.5)?0:R(),...yes(.7)&&{fi:R()},fo:yes(.4)?0:.3*20**R()}:undefined};
const Z=i=>{if(i<5){const set=[['kick.s','kick.h'],['snare.h','snare.i'],['hhc'],['hho','x','y'],['tom1','x']][i],split=yes(.4)&&set.length>1,S=set.map(id=>({id,lv:pick([0,U(-6,3)]),tn:pick([0,U(-3,3)])})),L=split?[{a:1,b:70,s:[S[0]]},{a:71,b:127,s:S.slice(1)}]:[{a:1,b:127,s:S,pr:S.length==2?H.pairOf(S[0].id,S[1].id):undefined}];for(const l of L)if(l.s.length==2&&!l.pr)l.pr=H.pairOf(l.s[0].id,l.s[1].id);
  return {all:S.map(x=>({...x,a:1,b:127,lo:0,hi:127,rt:60,of:pick([0,200])})),keys:[[35,36],[38],[42],[46],[]][i],off:[],layers:L}}
 const all=[];for(let k=24;k<108;k+=12)for(const [a,b] of yes(.5)?[[1,127]]:[[1,80],[60,127]]){const id=pick(['ep.h.60','ep.s.36','x','y']);all.push({id,a,b,lo:k,hi:k+11,rt:k+5,lv:U(-9,3),tn:U(-.2,.2),...yes(.3)&&{pn:U(-1,1)},...yes(.3)&&{ds:U(3,60),dh:U(0,.2),dd:U(.1,3),hk:U(-50,50),dk:U(-50,50)},...yes(.3)&&{fc:U(300,12000),fq:U(0,12)},...yes(.3)&&{fi:[{t:pick(['lpf_1p','lpf_2p','lpf_4p','lpf_6p','hpf_1p','hpf_2p','bpf_2p','brf_2p','peq','lsh','hsh']),c:U(100,9000),v:U(0,6200),k:U(0,100),r:U(0,15),...yes(.2)&&{x:600}}].map(f=>/peq|sh/.test(f.t)?{...f,g:U(-12,12)}:f)},...yes(.3)&&{pe:[{i:I(1,3),f:U(50,9000),g:U(-9,9),w:U(.3,3),vg:U(-6,6),...yes(.3)&&{t:pick(['lshelf','hshelf'])}}]},...yes(.2)&&{lm:pick(['no_loop','one_shot','loop_continuous','loop_sustain'])},...yes(.2)&&{xc:I(1,2)},...yes(.2)&&{vt:U(-1,1)},...yes(.2)&&{of:I(0,3000)},...yes(.2)&&{kt:U(0,1.5)},...yes(.2)&&{sn:2,sp:I(1,2)},...yes(.2)&&{bw:[1200,-200,100]},...yes(.1)&&{g:1,ob:1}})}
 for(const z of all)if(z.of){/* the page scales offsets to the engine's rate, the plugin's engine does it itself */z.of0=z.of;z.of*=H.got[z.id].rt}
 return {all,keys:[],off:yes(.3)?[61,63]:[],layers:[]}};
const N=8,live=[...Array(N).keys()],gone=new Set();for(const i of live)e.msg({t:'strip',id:'s'+i,p:P(i),z:Z(i),x:null});e.msg({t:'fx',fx:FX()});
const o=Array.from({length:8},()=>new Float32Array(128)),down=[];let t=0;
for(const end=SR*(+process.env.SEC||20);t<end;t+=128){
 if(yes(.03)){const n=pick([35,36,38,42,46,60,65,72]);e.msg({t:'on',lay:'drum',n,v:I(1,127)})}
 if(yes(.02)){const n=I(30,100),ch=pick([undefined,1,2]);e.msg({t:'on',lay:'inst',n,v:I(1,127),ch});down.push([n,ch])}
 if(down.length&&yes(.02+.01*down.length)){const [n,ch]=down.splice(I(0,down.length-1),1)[0];e.msg({t:'off',lay:'inst',n,ch})}
 if(yes(.004))e.msg({t:'sus',on:yes(.4),ch:pick([undefined,1,2])});if(yes(.004))e.msg({t:'bend',x:pick([0,U(-2,2)]),ch:pick([undefined,1,2])});
 if(yes(.004))e.msg({t:'wheel',id:'s'+I(5,N-1),...yes(.6)&&{x:pick([0,U(-2,2)])},...yes(.6)&&{mod:I(0,127)}});if(yes(.002))e.msg({t:'cc',n:1,v:I(0,127),ch:pick([undefined,1])});
 if(yes(.01)){const i=I(0,N-1),x=gone.delete(i);e.msg({t:'strip',id:'s'+i,p:P(i),z:x||yes(.3)?Z(i):null,...x&&{x:null}})}
 if(yes(.004))e.msg({t:'fx',fx:FX()});if(yes(.004))e.msg({t:'master',g:U(.2,2)});if(yes(.006)&&e.st.get('s5')?.p.pad)e.msg({t:'pad',id:'s5',root:yes(.2)?null:I(0,11),oct:I(-1,1),...yes(.2)&&{T:R()*3}});if(yes(.0007))e.msg({t:'panic',all:true});
 if(yes(.0012)){e.msg({t:'swap',g:U(.3,1.2)});if(yes(.7))e.msg({t:'padgo',T:U(.1,3)});for(const i of live)if(yes(.9)){gone.delete(i);e.msg({t:'strip',id:'s'+i,p:P(i),z:Z(i),x:null})}else gone.add(i);e.msg({t:'fx',fx:FX()});if(yes(.5)){const n=pick(names.slice(0,11));e.msg({t:'free',id:n});if(yes(.7))e.msg(H.got[n])}}
 if(yes(.001))e.msg({t:'panic',ch:pick([undefined,1])});
 if(yes(.001)){const i=I(0,N-1);e.msg({t:'drop',id:'s'+i});if(yes(.5))e.msg({t:'strip',id:'s'+i,p:P(i),z:Z(i),x:null});else gone.add(i)}
 if(yes(.003))e.msg({t:'slot',id:'s'+I(0,N-1),i:0,v:100});if(yes(.003))e.msg({t:'slotoff'});if(yes(.002))e.msg({t:'hit',id:'s'+I(0,4),v:I(1,127)});
 e.process(o,128)}
