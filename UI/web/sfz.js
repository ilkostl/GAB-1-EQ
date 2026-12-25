/* SFZ files: reads the text into regions for the sample list. Checked against the opcode list at sfzformat.com (December 2026);
   where players differ, Sforzando and sfizz are the reference. A region's plain settings go into its slot. Modulation and conditions
   go into a table shared by all regions (slot.mi points into it), in the form the engine reads (see "SFZ modulation" in engine.js).
   Every command that is read is ticked off, so what is left over is exactly what the app does not use. */
const SFZ_QUIET=/^(sample|default_path|note_offset|octave_offset|(sw|group|region|master|global)_label|label_(cc|key|output)\d*|hint_.*|image.*|md5|curve_index)$/;
const SFZ_TO={pitch:'p',tune:'p',volume:'v',gain:'v',amplitude:'a',pan:'pan',width:'wid',position:'pos',cutoff:'c1',cutoff2:'c2',resonance:'r1',resonance2:'r2'};
for(let i=1;i<10;i++)for(const [a,b] of [['gain','g'],['freq','f'],['bw','w']])SFZ_TO[`eq${i}_${a}`]=SFZ_TO[`eq${i}${a}`]=`e${i}${b}`;
const FTYPE=/^([lh]pf_[1246]p(_sv)?|b[pr]f_[12]p(_sv)?|lsh|hsh|peq)$/;
/* names that mean the same: today's SFZ 2 and ARIA spellings of older commands */
const SFZ_SAME={loopmode:'loop_mode',loopstart:'loop_start',loopend:'loop_end',loopcount:'count',loop_count:'count',offby:'off_by',polyphony_group:'group',fil1_type:'fil_type',fil1_keytrack:'fil_keytrack',fil1_veltrack:'fil_veltrack',fil1_keycenter:'fil_keycenter',cutoff1:'cutoff',resonance1:'resonance',amp_attack:'ampeg_attack',pitch:'tune',bendup:'bend_up',benddown:'bend_down'};
const zero=V=>!V||!V[0]&&!V[1]&&!V[2];
function sfzRegion(raw,ctl,skip,table){
 const seen=new Set(),x={},cc={};
 /* sort controller commands by what they act on: cutoff_oncc1, cutoff_cc1, eq1_gaincc7, cutoff_curvecc1, cutoff_chanaft ... */
 for(const k0 in raw){let k=k0.replace(/hdcc(\d)/,'cc$1'),m;const hd=k!=k0?127:1;
  if((m=k.match(/^(?!(?:on_|xf(?:in|out)_|start_|stop_|reverse_|sustain_)?(?:lo|hi)cc|set_|label_)(.+?)_?(on|curve|smooth|step)?cc(\d+)$/))||(m=k.match(/^(.+?)_?(chanaft|polyaft)$/))&&!/^(lo|hi)$/.test(m[1])){
   const aft=m[2]=='chanaft'?129:m[2]=='polyaft'?130:0,b=SFZ_SAME[m[1]]||m[1],q=((cc[b]??={})[aft||m[3]]??={src:[]}),v=+raw[k0];q.src.push(k0);q[aft||!m[2]||m[2]=='on'?'amt':m[2]]=isFinite(v)?v:0}
  else x[SFZ_SAME[k]||k]=[raw[k0],k0,hd]}
 const S=k=>{const q=x[k];if(!q)return;seen.add(q[1]);return q[0]},N=(k,d=0)=>{const v=S(k);return v!=null&&v!==''&&isFinite(+v)?+v:d},K=k=>{const v=S(k),n=v==null?null:sfzKey(v);return n==null?null:n+ctl.no};
 const CC=k=>{const q=cc[k];if(!q)return null;const l=[];for(const n in q){q[n].src.forEach(s=>seen.add(s));if(q[n].amt)l.push([+n,q[n].amt,q[n].curve||0,q[n].smooth||0,q[n].step||0])}return l.length?l:null};
 const V=(k,d=0,vel)=>[N(k,d),vel?N(vel):0,CC(k)],nz=V=>zero(V)?undefined:V;
 const m={},put=(k,v)=>{if(v!=null&&v!==0&&!(Array.isArray(v)&&!v.length))m[k]=v};
 /* when it plays */
 const trig=(S('trigger')||'attack').toLowerCase();if(trig!='attack')m.tr=trig;
 const range=(re,to)=>{const o={};for(const k in x){const q=k.match(re);if(!q)continue;seen.add(x[k][1]);(o[q[2]]??=[+q[2],0,127])[q[1]=='lo'?1:2]=+x[k][0]*x[k][2]}return Object.values(o).filter(q=>q[1]>0||q[2]<127)};
 put('if',range(/^(lo|hi)cc(\d+)$/));put('oc',range(/^on_(lo|hi)cc(\d+)$/));if(m.oc)m.tr='cc';
 const pair=(a,b,lo,hi)=>{const p=N(a,lo),q=N(b,hi);return p>lo||q<hi?[p,q]:null};
 put('ch',pair('lochan','hichan',1,16));put('bd',pair('lobend','hibend',-8192,8192));put('bpm',pair('lobpm','hibpm',0,500));
 const ca=pair('lochanaft','hichanaft',0,127),pa=pair('lopolyaft','hipolyaft',0,127);if(ca)(m.if??=[]).push([129,...ca]);if(pa)(m.if??=[]).push([130,...pa]);
 const sw={},sl=K('sw_last'),s1=K('sw_lolast'),s2=K('sw_hilast'),lo0=K('sw_lokey'),hi0=K('sw_hikey'),def=K('sw_default');
 if(sl!=null||s1!=null||s2!=null){sw.l=[s1??sl??s2,s2??sl??s1];if(def!=null)sw.d=def}
 for(const [k,a] of [['sw_down','dn'],['sw_up','up'],['sw_previous','pv']]){const v=K(k);if(v!=null)sw[a]=v}
 if(Object.keys(sw).length)m.sw=sw;if(sw.l)ctl.sw.push(lo0!=null||hi0!=null?[lo0??0,hi0??127]:[...sw.l]);
 if(S('sw_vel')=='previous')m.vp=1;
 /* where it sits */
 const key=K('key'),one=x.lokey?.[0]=='-1'||x.hikey?.[0]=='-1';let lo=K('lokey')??key??0,hi=K('hikey')??key??127;const rt=K('pitch_keycenter')??(S('pitch_keycenter')=='sample'?null:key)??60,cl=v=>Math.max(21,Math.min(108,v));
 if(m.oc)lo=hi=cl(rt);if(one&&!m.oc||hi<21||lo>108||hi<lo)return null;
 const amp=['amplitude','global_amplitude','master_amplitude','group_amplitude'].reduce((a,k)=>a*Math.abs(N(k,100))/100,1),vol=N('volume')+N('gain')+N('global_volume')+N('master_volume')+N('group_volume')+(amp>0?20*Math.log10(amp):-144);
 const y={a:Math.max(1,N('lovel',1)),b:Math.min(127,N('hivel',127)),lo:cl(lo),hi:cl(hi),rt,lv:Math.max(-144,Math.min(48,vol)),tn:N('transpose')+N('tune')/100,vt:Math.max(-1,Math.min(1,N('amp_veltrack',100)/100)),att:N('ampeg_attack'),rel:N('ampeg_release')*6.9/8};
 if(y.b<y.a)return null;
 const sn=N('seq_length',1),sp=N('seq_position',1);if(sn>1){y.sn=sn;y.sp=sp;y.q=1}
 if(x.lorand||x.hirand){y.r0=N('lorand');y.r1=N('hirand',1)}
 const kt=N('pitch_keytrack',100);if(kt!=100)y.kt=kt/100;
 const g=N('group'),ob=N('off_by'),om=S('off_mode'),ot=N('off_time',.006);if(g)y.g=g;if(ob){y.ob=ob;if(om&&om!='fast')y.om=om;if(ot!=.006){y.ot=ot;y.om??='time'}}
 const bu=N('bend_up',200),bd=N('bend_down',-200),bst=N('bend_step',1);if(bu!=200||bd!=-200||bst>1)y.bw=[bu,bd,bst>1?bst:0];
 put('np',N('note_polyphony'));put('po',N('polyphony'));if(S('sustain_sw')=='off')m.ns=1;
 /* the sample */
 const of=N('offset');if(of)y.of=of;put('ox',N('offset_random'));put('of',nz([0,0,CC('offset')]));
 const end=N('end',0);if(end<0)m.mute=1;else if(end>0)m.end=end;put('ct',N('count'));const dir=S('direction');if(dir=='reverse')m.rev=1;
 const lm=S('loop_mode'),ls=N('loop_start',-1),le=N('loop_end',-1);if(lm)y.lm=lm;if(ls>=0)y.ls=ls;if(le>0){y.le=le;y.lm??='loop_continuous'}
 put('dl',nz(V('delay')));put('dr',N('delay_random'));
 /* level, pan and pitch when the note starts */
 const kc=(k,d=60)=>K(k)??d;
 put('ak',N('amp_keytrack'));const akc=kc('amp_keycenter');if(m.ak&&akc!=60)m.akc=akc;put('ar',N('amp_random')+N('gain_random'));put('vtc',nz([0,0,CC('amp_veltrack')]));
 const vc=[];for(const k in x){const q=k.match(/^amp_velcurve_(\d+)$/);if(q)vc.push([+q[1],N(k)])}if(vc.length){vc.sort((a,b)=>a[0]-b[0]);if(vc.at(-1)[0]<127)vc.push([127,1]);m.vc=vc}
 const pan=N('pan')/100;if(pan)y.pn=Math.max(-1,Math.min(1,pan));put('pk',N('pan_keytrack'));const pkc=kc('pan_keycenter');if(m.pk&&pkc!=60)m.pkc=pkc;put('pvt',N('pan_veltrack'));put('pnr',N('pan_random'));
 const wd=N('width',100)/100;if(wd!=1)m.wd=wd;put('ps',N('position')/100);
 put('pv',N('pitch_veltrack'));put('pr',N('pitch_random'));put('rd',N('rt_decay'));
 const xf=(a,b)=>{const u=a+'_lo'+b,w=a+'_hi'+b,f=b=='key'?K:k=>x[k]?N(k):null,p=f(u),q=f(w);return p==null&&q==null?null:[p??(a=='xfin'?0:127),q??(a=='xfin'?p??0:127)]};
 for(const [b,k,c] of [['key','xk','xf_keycurve'],['vel','xv','xf_velcurve']]){const i=xf('xfin',b),o=xf('xfout',b),lin=S(c)=='gain'?1:0;if(i||o)m[k]=[i,o,lin]}
 const lin=S('xf_cccurve')=='gain'?1:0,xc=[];for(const [out,w] of [[0,'in'],[1,'out']]){const o={};for(const k in x){const q=k.match(new RegExp(`^xf${w}_(lo|hi)cc(\\d+)$`));if(q){(o[q[2]]??=[+q[2],out?127:0,out?127:0,out,lin])[q[1]=='lo'?1:2]=N(k)}}for(const q of Object.values(o))xc.push(q)}put('xc',xc);
 /* envelope of the volume: attack, hold, decay, sustain and release that never change go to the slot, everything else to the table */
 const E={de:V('ampeg_delay',0,'ampeg_vel2delay'),st:V('ampeg_start'),at:[0,N('ampeg_vel2attack'),CC('ampeg_attack')],ho:V('ampeg_hold',0,'ampeg_vel2hold'),dc:V('ampeg_decay',0,'ampeg_vel2decay'),su:[N('ampeg_sustain',100)+N('ampeg_vel2sustain'),0,CC('ampeg_sustain')],re:[0,N('ampeg_vel2release')*6.9/8,CC('ampeg_release')]};
 if([E.de,E.st,E.at,E.re].some(v=>!zero(v))||[E.ho,E.dc,E.su].some(v=>v[1]||v[2]))m.env=E;
 else if(E.su[0]<100){y.ds=E.su[0]>0?Math.min(100,-20*Math.log10(E.su[0]/100)):100;y.dd=E.dc[0]*100/69.49;y.dh=E.ho[0]}
 /* filters and EQ */
 const fi=[],pe=[];
 for(const [e,p,i] of [['','fil',1],['2','fil2',2]]){const has=x['cutoff'+e],c=N('cutoff'+e),t=S(p+'_type')||'lpf_2p',f={t,c},q=(k,v)=>{if(v)f[k]=v};q('r',N('resonance'+e));q('v',N(p+'_veltrack'));q('k',N(p+'_keytrack'));q('x',N(p+'_random'));const kc0=kc(p+'_keycenter'),fg=N(p+'_gain');if(kc0!=60)f.kc=kc0;
  if(!has||c<=0)continue;if(!FTYPE.test(t)){skip.add(p+'_type='+t);continue}if(/sh$|peq/.test(t))f.g=fg;if(i==2)f.i=2;fi.push(f)}
 for(let i=1;i<10;i++){const q='eq'+i+'_',b={i,f:N(q+'freq',[0,50,500,5000][i]||1000),g:N(q+'gain'),w:N(q+'bw',1)},vg=N(q+'vel2gain'),vf=N(q+'vel2freq'),t=S(q+'type');if(vg)b.vg=vg;if(vf)b.vf=vf;
  if(t&&!/^(peak|lshelf|hshelf)$/.test(t)){skip.add(q+'type='+t);continue}if(t&&t!='peak')b.t=t;b.on=b.g||vg;pe.push(b)}
 /* what moves while the note sounds: controllers, LFOs, envelopes. to = {target: value} */
 const c=[],le_=[],eg=[];for(const k in SFZ_TO){const l=CC(k);if(l)c.push([SFZ_TO[k],l])}
 for(const [p,t,u] of [['pitchlfo','p'],['fillfo','c1'],['amplfo','v']]){const d=V(p+'_depth'),f=V(p+'_freq'),a=V(p+'_fade'),w=V(p+'_delay');if(!zero(d)&&!zero(f))le_.push({f,a:nz(a),d:nz(w),w:1,to:{[t]:d}})}
 const nums=re=>[...new Set([...Object.keys(x),...Object.keys(cc)].map(k=>k.match(re)?.[1]).filter(Boolean))];
 const targets=(p,extra={})=>{const to={};for(const k in {...SFZ_TO,...extra}){const v=nz(V(p+k));if(v)to[{...SFZ_TO,...extra}[k]]=v}return to};
 for(const n of nums(/^lfo(\d+)_/)){const p=`lfo${n}_`,l={f:V(p+'freq'),a:nz(V(p+'fade')),d:nz(V(p+'delay')),w:N(p+'wave',0),ph:N(p+'phase')},ct=N(p+'count'),sc=N(p+'scale',1),o=N(p+'offset');if(ct)l.n=ct;if(sc!=1)l.sc=sc;if(o)l.o=o;l.to=targets(p);if(Object.keys(l.to).length&&!zero(l.f))le_.push(l)}
 for(const [p,t] of [['pitcheg','p'],['fileg','c1']]){const e={de:V(p+'_delay',0,p+'_vel2delay'),st:V(p+'_start'),at:V(p+'_attack',0,p+'_vel2attack'),ho:V(p+'_hold',0,p+'_vel2hold'),dc:V(p+'_decay',0,p+'_vel2decay'),su:[N(p+'_sustain',100)+N(p+'_vel2sustain'),0,CC(p+'_sustain')],re:V(p+'_release',0,p+'_vel2release')},d=V(p+'_depth',0,p+'_vel2depth');if(!zero(d))eg.push({...e,to:{[t]:d}})}
 for(const n of nums(/^eg(\d+)_/)){const p=`eg${n}_`,pts=[];for(let i=0;i<64;i++){if(!x[p+'time'+i]&&!x[p+'level'+i]&&!cc[p+'time'+i]&&!cc[p+'level'+i])continue;pts.push([i,V(p+'time'+i),V(p+'level'+i),N(p+'shape'+i)])}
  if(!pts.length)continue;const su=x[p+'sustain']?N(p+'sustain'):null,main=N(p+'ampeg'),e={p:pts.map(q=>q.slice(1)),to:targets(p)};if(su!=null){const i=pts.findIndex(q=>q[0]==su);if(i>=0)e.s=i}if(main){e.main=1;e.to.a=[main,0,null]}if(Object.keys(e.to).length)eg.push(e)}
 const moved=new Set([...c.map(q=>q[0]),...[...le_,...eg].flatMap(q=>Object.keys(q.to))]);
 put('c',c);put('l',le_);put('e',eg);if(c.length||le_.length||eg.length||m.xc)m.dyn=1;
 const bands=pe.filter(b=>b.on||['g','f','w'].some(k=>k=='g'&&moved.has(`e${b.i}g`)));bands.forEach(b=>delete b.on);if(fi.length)y.fi=fi;if(bands.length)y.pe=bands;
 if([...moved].some(k=>/^[cre]\d/.test(k)))m.f=1;
 for(const k in raw)if(!seen.has(k)&&!SFZ_QUIET.test(k))skip.add(k);
 if(Object.keys(m).length){const j=JSON.stringify(m);if(!table.at.has(j)){table.at.set(j,table.md.length);table.md.push(JSON.parse(j))}y.mi=table.at.get(j)}
 return {y,m}}
function parseSfz(txt){
 const lv={},regs=[],skip=new Set(),def={},ctl={no:0,sw:[],cc:{},cv:{}},table={md:[],at:new Map()};let path='',gen=0;const order=['global','master','group'];
 txt=txt.replace(/\/\*[\s\S]*?\*\//g,'').replace(/(^|\s)\/\/.*$/gm,'$1');
 const inc=[...txt.matchAll(/#include\s+"([^"]+)"/g)].map(m=>m[1]);txt=txt.replace(/#include\s+"[^"]+"/g,'');
 txt=txt.split('\n').map(l=>{l=l.replace(/#define\s+(\$\w+)\s+(\S+)/g,(_,k,v)=>{def[k]=v;return ''});return l.includes('$')?Object.keys(def).sort((a,b)=>b.length-a.length).reduce((x,k)=>x.split(k).join(def[k]),l):l}).join('\n');
 for(const m of txt.matchAll(/<(\w+)>([^<]*)/g)){const h=m[1].toLowerCase(),o={};
  for(const line of m[2].split(/\r?\n/))for(const q of line.matchAll(/([\w#]+)=(.*?)(?=\s+[\w#]+=|\s*$)/g))o[q[1]]=q[2].trim();
  if(h=='control'){path=o.default_path??path;if(o.note_offset!=null||o.octave_offset!=null)ctl.no=(+o.note_offset||0)+12*(+o.octave_offset||0);
   for(const k in o){const q=k.match(/^set_(hd)?cc(\d+)$/);if(q)ctl.cc[q[2]]=+o[k]*(q[1]?127:1)||0;else if(!SFZ_QUIET.test(k))skip.add(k)}continue}
  if(h=='curve'){const p=Object.keys(o).map(k=>k.match(/^v(\d+)$/)).filter(Boolean).map(q=>[+q[1],+o[q[0]]||0]).sort((a,b)=>a[0]-b[0]);if(!p.length||p[0][0]>0)p.unshift([0,0]);if(p.at(-1)[0]<127)p.push([127,1]);if(+o.curve_index>=7)ctl.cv[+o.curve_index]=p;continue}
  if(!['region',...order].includes(h)){if(Object.keys(o).length)skip.add(`<${h}>`);continue}
  if(h!='region'){order.slice(order.indexOf(h)).forEach(x=>delete lv[x]);lv[h]=o;continue}
  const x={...lv.global,...lv.master,...lv.group,...o};if(!x.sample&&x.end!='-1')continue;
  if(x.sample?.[0]=='*'&&!SFZ_WAVE[x.sample.slice(1).toLowerCase()]){skip.add('sample='+x.sample);continue}
  const r=sfzRegion(x,ctl,skip,table);if(!r)continue;const w=x.sample?.[0]=='*'?x.sample.toLowerCase():null;if(w)gen++;
  const f=w||(path+(x.sample||'*silence')),y={...slot(w?'Wave: '+w.slice(1):f.replace(/^.*[\\/]/,''),1,127),...r.y,path:w||(x.sample?npath(f):'*silence')};
  if(w&&!y.lm)y.lm='loop_continuous';regs.push(y)}
 /* tables for the whole instrument: definitions, controller start values, curves, key switches, and which regions need extra attention */
 const md=table.md,info={md,cc:ctl.cc,cv:ctl.cv};if(ctl.sw.length)info.sw=[...new Map(ctl.sw.map(a=>[a.join(),a])).values()];
 if(md.some(m=>/^release/.test(m.tr||'')))info.rel=1;
 return {regs,skip:[...skip],inc,info,after:regs.filter(y=>/^release/.test(md[y.mi]?.tr||'')).length,
  ccs:[...new Set(md.flatMap(m=>[...(m.if||[]).map(q=>q[0]),...(m.oc||[]).map(q=>q[0]),...(m.xc||[]).map(q=>q[0]),...[...JSON.stringify([m.c,m.l,m.e,m.env,m.dl,m.of,m.vtc]).matchAll(/\[(\d+),-?[\d.]+,\d+,[\d.]+,[\d.]+\]/g)].map(q=>+q[1])]))].filter(n=>n<128).sort((a,b)=>a-b)}}
/* the built-in waves of SFZ files (sample=*sine): one loop at C4 = 261.6 Hz, built from as many overtones as fit */
const SFZ_WAVE={sine:n=>n==1?1:0,saw:n=>-.6*(-1)**n/n,square:n=>n%2?.8/n:0,triangle:n=>n%2?.8*(-1)**((n-1)/2)/n/n:0,tri:n=>n%2?.8*(-1)**((n-1)/2)/n/n:0,noise:()=>0,silence:()=>0};
function sfzWave(name){const P=168,n=name=='noise'?88200:P*64,sr=name=='noise'?44100:Math.round(261.6256*P),b=new ArrayBuffer(44+n*2+68),w=new DataView(b),str=(o,s)=>{for(let i=0;i<4;i++)w.setUint8(o+i,s.charCodeAt(i))},f=SFZ_WAVE[name],h=Array.from({length:60},(_,i)=>f(i+1));
 str(0,'RIFF');w.setUint32(4,36+n*2+68,true);str(8,'WAVE');str(12,'fmt ');w.setUint32(16,16,true);w.setUint16(20,1,true);w.setUint16(22,1,true);w.setUint32(24,sr,true);w.setUint32(28,sr*2,true);w.setUint16(32,2,true);w.setUint16(34,16,true);str(36,'data');w.setUint32(40,n*2,true);
 let q=1;for(let i=0;i<n;i++){let y=0;if(name=='noise'){q=q*16807%2147483647;y=(q/1073741823.5-1)*.5}else for(let k=0;k<60;k++)if(h[k])y+=h[k]*Math.sin(2*Math.PI*(k+1)*i/P);w.setInt16(44+i*2,Math.round(Math.max(-1,Math.min(1,y))*32000),true)}
 const o=44+n*2;str(o,'smpl');w.setUint32(o+4,60,true);w.setUint32(o+20,60,true);w.setUint32(o+36,1,true);w.setUint32(o+52,0,true);w.setUint32(o+56,n-1,true);return b}
