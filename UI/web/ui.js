const $=s=>document.querySelector(s), $$=s=>[...document.querySelectorAll(s)];
const esc=s=>String(s).replace(/[&<>"']/g,c=>'&#'+c.charCodeAt(0)+';');
const GAL={
 drum:[['kick','KICK'],['snare','SNARE'],['snareb','SNARE BOTTOM'],['rim','RIM SHOT'],['clap','CLAP'],['hhc','HH CLOSED'],['hho','HH OPEN'],['tom1','TOM 1'],['tom2','TOM 2'],['floor','FLOOR TOM'],['crash','CRASH L'],['crash2','CRASH R'],['ride','RIDE'],['cowbell','COWBELL'],['tamb','TAMBOURINE'],['shaker','SHAKER'],['bongos','BONGOS'],['djembe','DJEMBE'],['congas','CONGAS'],['cabasa','CABASA'],['triangle','TRIANGLE'],['wave','SOUND']],
 inst:[['piano','PIANO'],['epiano','E-PIANO'],['harpsi','HARPSICHORD'],['organ','ORGAN'],['accordion','ACCORDION'],['lead','SYNTH'],['pad','PAD'],['bass','BASS'],['guitar','AC. GUITAR'],['eguitar','E-GUITAR'],['harp','HARP'],['strings','STRINGS'],['cello','CELLO'],['upright','DOUBLE BASS'],['brass','TRUMPET'],['trombone','TROMBONE'],['brasses','BRASS'],['sax','SAX'],['flute','FLUTE'],['winds','WOODWINDS'],['marimba','MARIMBA'],['bells','BELLS'],['perc','PERCUSSION'],['voice','VOICE'],['wave','SOUND']]
};
/* notes on screen: middle C (MIDI 60) is C3, as in Logic and MainStage (Ilko, version 13); the keyboard runs from A-1 to C7.
   mid() reads the note names inside this file, which count middle C as C4, as SFZ files do */
const NN=['C','C#','D','D#','E','F','F#','G','G#','A','A#','B'];
const nn=m=>NN[(m%12+12)%12]+(Math.floor(m/12)-2);
const mid=s=>{const [,n,o]=s.match(/^([A-G]#?)(\d)$/);return NN.indexOf(n)+12*(+o+1)};
/* sample slots */
const slot=(f,a,b,x)=>({f,id:null,a,b,lv:0,tn:0,...x});
const fill=a=>[...a,...Array(8).fill(null)].slice(0,8);
/* four-band equalizer: low shelf, two bells, high shelf */
const BANDS=[['LOW','SHELF','#5bcbaa',90],['LOW MID','BELL','#6fa5d3',350],['HIGH MID','BELL','#eda22c',2500],['HIGH','SHELF','#9e88df',9000]];
const flat=()=>BANDS.map((b,i)=>({f:b[3],g:0,q:i%3?1:.7}));
/* effect knobs: new ones go at the end, so kits saved earlier keep their settings; the last list is the order on screen (two rows of three).
   SCALE is not on screen: 1 = the delay's HIGH CUT starts at 300 Hz, since version 17 */
const LC=['LOW CUT',0],LVL=['LEVEL',.75],DLY=n=>[n,[['TIME',.5],['FEEDBACK',.35],['HIGH CUT',1],LVL,['SPREAD',0],LC,['SCALE',1]],[0,1,4,5,2,3]];
/* stereo delay: with SYNC on each side has its own note value, the left in TIME and the right in this extra entry at the end */
const STD=()=>{const d=DLY('Stereo Delay');d[1][0]=['TIME',.8];d[1].splice(6,0,['RIGHT',.7]);return d};
/* a reverb's HIGH CUT stops where nothing audible is left to cut (open). THIN is not on screen: how much the lows are thinned inside the reverb.
   It used to follow the old TONE knob; now it is fixed at what each reverb started with, so they sound as they did */
const revTop=t=>.5+.5*Math.log(21600/soundEngine.damp[t])/Math.log(5),thin=t=>t>.5?6**(2*t-1):1,RV=(k,n,a,b,c)=>[n,[['SIZE',a],['DECAY',b],['HIGH CUT',Math.min(1,c/revTop(k))],LVL,LC,['THIN',thin(c)],['PRE-DELAY',0]],[6,1,0,4,2,3]];
/* modulation: three modes on one knob. The strips keep their own sound; what this adds is the moving part, and MIX is how much of it */
const MODES=['Chorus','Phaser','Flanger'],modeOf=v=>Math.round(v*2),modHz=v=>.05*160**v,toneHz=v=>500*36**v,preMs=v=>200*v*v;
const FXT={room:RV('room','Room Reverb',.3,.25,.6),hall:RV('hall','Hall Reverb',.7,.55,.5),plate:RV('plate','Plate Reverb',.5,.45,.75),delay:DLY('Delay'),sdelay:STD(),mod:['Modulation',[['MODE',0],['RATE',.52],['DEPTH',.5],['FEEDBACK',.2],['TONE',1],['MIX',1]],[0,1,2,3,4,5]]},isDelay=t=>t=='delay'||t=='sdelay';
/* effects saved by earlier versions: up to 5 the delay's TONE also went brighter, and its middle, the plain sound, is now the maximum;
   up to 6 the reverbs had TONE, which becomes the same HIGH CUT with the lows left as that kit had them */
const oldFx=x=>{for(const k in FXT){const d=FXT[k][1],a=x.p[k];if(!a){x.p[k]=d.map(q=>q[1]);continue}if(a.length>=d.length)continue;const dl=isDelay(k);if(a.length<(k=='sdelay'?7:6)){
 if(k=='delay')a[2]=Math.min(1,a[2]*2);for(let i=a.length;i<5;i++)a[i]=d[i][1];
 if(!dl){a[5]=thin(a[2]);a[2]=Math.min(1,a[2]/revTop(k))}else a[5]??=d[5][1];if(k=='sdelay')if(x.t!=k&&a.join()=='0.5,0.35,1,0.75,0.5,0')x.p[k]=d.map(q=>q[1]);/* never used: today's start */else a[6]=a[0]}
 /* version 17: the delays' HIGH CUT reaches further down, so the same frequency sits higher on the knob; reverbs get PRE-DELAY, off */
 const b=x.p[k];if(b.length<d.length){if(dl)b[2]=b[2]>=1?1:Math.log(700*22**b[2]/300)/Math.log(DSP.DELAY_CUT);b.push(d.at(-1)[1])}}return x};
const cutHz=(t,v)=>{if(v>=.995)return 'open';if(isDelay(t))return fHz(300*DSP.DELAY_CUT**v);const u=v*revTop(t);return fHz(Math.min(soundEngine.damp[t]*5**(2*u-1),u<.5?1200*15**(2*u):18000))};
const DIV=['1/32','1/16T','1/16','1/8T','1/16D','1/8','1/4T','1/8D','1/4','1/4D','1/2'];
const newFx1=t=>({t,sync:true,p:Object.fromEntries(Object.entries(FXT).map(([k,v])=>[k,v[1].map(x=>x[1])]))}),newFx=()=>['room','delay','mod'].map(newFx1);
let fx=newFx(),eqOpen=false,dynOpen=false,mixOpen=false,now,past,next;
const lcHz=v=>v<.01?0:20*50**v, newHc=()=>({on:false,v:[.595,.25]}), hcHz=v=>500*40**v, hcSl=v=>Math.round((3+12*v)*10)/10;
const newDyn=()=>({on:false,v:[.7,.667,.515,1]});
const fxVal=(x,i)=>{const v=x.p[x.t][i],l=FXT[x.t][1][i][0];return l=='PRE-DELAY'?(v<.005?'off':(preMs(v)<10?preMs(v).toFixed(1):Math.round(preMs(v)))+' ms'):l=='MODE'?MODES[modeOf(v)]:l=='RATE'?(modHz(v)<1?modHz(v).toFixed(2):modHz(v).toFixed(1))+' Hz':l=='DEPTH'||l=='MIX'?Math.round(v*100)+'%':l=='TONE'?(v>=.995?'open':fHz(toneHz(v))):l=='LOW CUT'?(v<.01?'off':fHz(lcHz(v))):l=='HIGH CUT'?cutHz(x.t,v):l=='SPREAD'?Math.round(v*100)+'%':l=='LEVEL'?dbOf(v)+' dB':l=='SIZE'||l=='FEEDBACK'?Math.round(v*(l=='FEEDBACK'?95:100))+'%':l=='DECAY'?(.2*Math.pow(40,v)).toFixed(1)+' s':l=='TIME'?(x.sync?DIV[Math.round(v*10)]:Math.round(20*Math.pow(60,v))+' ms'):v==.5?'0':(v>.5?'+':'')+Math.round((v-.5)*200)};
/* the drawn curve uses the same filters that you hear */
const DSP=soundEngine(), srate=()=>host.ctx?.sampleRate||48000;
const band=(b,i,f)=>{const k=i+'|'+b.f+'|'+b.g+'|'+b.q+'|'+srate();let c=BC.get(k);if(!c){if(BC.size>400)BC.clear();BC.set(k,c=DSP.eqCoeffs(i,b.f,b.g,b.q,srate()))}return DSP.svfDb(c,Math.min(f,srate()*.499),srate())},BC=new Map();
const resp=(c,f)=>c.eq.reduce((s,b,i)=>s+(b.g?band(b,i,f):0),0);
const curve=(c,w,h,n,r)=>Array.from({length:n+1},(_,i)=>{const f=20*1000**(i/n);return (i?'L':'M')+(i/n*w).toFixed(1)+' '+Math.max(0,Math.min(h,h/2-resp(c,f)/r*h/2)).toFixed(1)}).join('');
let uidN=0;const uid=()=>Date.now().toString(36)+(uidN++).toString(36)+Math.random().toString(36).slice(2,6);
const C=(n,i,fv,tune,f2,f1,pan,o)=>({uid:uid(),n,i,fv,out:'1-2',tune,f2,f1,f3:0,pan,mute:false,solo:false,dyn:newDyn(),hc:newHc(),atk:.5,rr:false,rrn:4,ring:0,rk:1,rrl:0,mode:'single',from:21,to:108,choke:'None',att:0,rel:.16,cut:1,poly:true,mch:0,tr:.5,rs:0,off:new Set(),src:'',eqOn:true,eq:flat(),...o});
const D=(keys,choke,slots)=>({keys:new Set(keys.map(mid)),choke,slots:fill(slots)});
const I=(from,to,att,rel,poly,slots)=>({mode:'range',keys:new Set(),from:mid(from),to:mid(to),att,rel,poly,slots:slots.length?slots:[null]});
const NEW=n=>C('INSTRUMENT '+n,'wave',.75,.5,0,0,.5,I('A0','C8',0,.16,true,[]));
/* the kit and the instrument the app opens with: sounds made by the app itself, in place of samples.
   Drums sit on the General MIDI notes (kick = note 36, shown as C1) */
const bs=(k,label,a,b,x)=>slot(label,a,b,{id:'b:'+k,...x}), epName=(r,t)=>`Built-in E-piano ${nn(r)} ${t=='s'?'soft':'hard'}`;
const electro=()=>[
  C('KICK','kick',.75,.5,0,.05,.5,D(['B1','C2'],'None',[bs('kick.s','Built-in kick soft',1,80),bs('kick.h','Built-in kick hard',81,127)])),
  C('SNARE','snare',.72,.5,0,.22,.5,D(['D2','E2'],'None',[bs('snare.s','Built-in snare soft',1,70),bs('snare.h','Built-in snare hard A',71,127),bs('snare.i','Built-in snare hard B',71,127)])),
  C('HH CLOSED','hhc',.62,.5,0,.04,.62,D(['F#2'],'1',[bs('hhc','Built-in hi-hat closed',1,127)])),
  C('HH OPEN','hho',.6,.5,0,.06,.62,D(['A#2'],'1',[bs('hho','Built-in hi-hat open',1,127)])),
  C('TOM 1','tom1',.7,.5,0,.16,.36,D(['C3'],'None',[bs('tom1','Built-in tom 1',1,127)])),
  C('TOM 2','tom2',.7,.5,0,.16,.58,D(['A2'],'None',[bs('tom2','Built-in tom 2',1,127)])),
  C('FLOOR TOM','floor',.7,.5,0,.16,.72,D(['G2'],'None',[bs('floor','Built-in floor tom',1,127)])),
  C('CRASH','crash',.62,.5,0,.12,.32,D(['C#3'],'None',[bs('crash','Built-in crash',1,127)]))
 ].map(c=>(c.rr=true,c));
/* what the drum layout starts with: a standard kit with pictures, names and trigger keys, ready for samples (Ilko, version 17) */
const STD_KIT='#std',standard=()=>[['KICK','kick',['B1','C2']],['SNARE','snare',['D2','E2']],['RIM SHOT','rim',['C#2']],['HH CLOSED','hhc',['F#2'],'1'],['HH OPEN','hho',['A#2'],'1'],['TOM 1','tom1',['C3']],['TOM 2','tom2',['A2']],['FLOOR TOM','floor',['G2']],['CRASH L','crash',['C#3']],['CRASH R','crash2',['A3']],['RIDE','ride',['D#3']]]
 .map(([n,i,keys,choke])=>C(n,i,.75,.5,0,0,.5,{...D(keys,choke||'None',[]),rr:true}));
const fresh=()=>({drum:standard(), bpm:120, kn:{drum:STD_KIT,inst:''},
 inst:[C('E-PIANO','epiano',.72,.5,0,.15,.5,{...I('A0','C8',0,.22,true,[30,36,42,48,54,60,66,72,78,84,90,96].flatMap((r,i,l)=>[['s',1,75],['h',76,127]].map(([t,a,b])=>bs('ep.'+t+'.'+r,epName(r,t),a,b,{lo:i?r-2:21,hi:i<l.length-1?r+3:108,rt:r})))),src:'Built-in sound'})]
});
let st=fresh(), lay='drum', cur=0, open=false, armed=false, rangeEnd=0, vcol='green', galFor=null, offMode=false, playMode=true;
const MAXCH=()=>lay=='drum'?24:16;
const DK='ASDFGHJKZXCVBNM,',IK='AWSEDFTGYHUJKOLP';
const list=()=>st[lay], ch=()=>list()[cur];

/* knob and fader drawing */
const K={tr:{c:'var(--tune)',l:'TRANSPOSE',bip:1,d:.5},atk:{c:'var(--tune)',l:'ATTACK',s:36,bip:1,d:.5},tune:{c:'var(--tune)',l:'TUNE',s:36,bip:1,d:.5},f2:{c:'var(--fx2)',l:'FX 2',s:36,d:0},f1:{c:'var(--fx1)',l:'FX 1',s:36,d:0},f3:{c:'var(--fx3)',l:'FX 3',s:36,d:0},pan:{c:'var(--pan)',l:'PAN',s:36,bip:1,d:.5},cut:{c:'#6fa5d3',l:'CUTOFF',d:1},att:{c:'#9aa7b8',l:'ATTACK',d:0},rel:{c:'#9aa7b8',l:'RELEASE',d:.16}};
const ks=k=>lay=='inst'?36:K[k].s, tm=s=>s<1?Math.round(s*1000)+' ms':s.toFixed(1)+' s';
const kv={tr:v=>{const s=Math.round((v-.5)*24);return (s>0?'+':'')+(s||0)+'<small>semi</small>'},atk:v=>{const p=Math.round((v-.5)*200);return (p>0?'+':'')+p+'%'},att:v=>tm(5*v*v),rel:v=>tm(8*v*v),cut:v=>{const f=20*1000**v;return f<1000?Math.round(f)+' Hz':(f/1000).toFixed(f<1e4?1:0)+' kHz'},tune:v=>{const s=Math.round((v-.5)*240)/10;return (s>0?'+':'')+(s||0).toFixed(1)+'<small>semi</small>'},f1:v=>Math.round(v*100)+'%',f2:v=>Math.round(v*100)+'%',f3:v=>Math.round(v*100)+'%',pan:v=>{const p=Math.round((v-.5)*200);return p?(p<0?'L'+-p:'R'+p):'C'}};
const dbOf=v=>v<=.005?'-∞':(v>=.75?(v-.75)*24:v>=.25?(v-.75)*48:-24-(.25-v)*144).toFixed(1).replace(/^-0\.0$/,'0.0');
/* bip: the arc starts in the middle. steps: a switch with that many positions, shown as dots */
function knob(v,color,label,val,size,bip,steps){
 const a0=-135,a1=135,ang=(a0+v*(a1-a0))/(steps?2:1);
 const p=(a,r)=>{const t=(a-90)*Math.PI/180;return [20+r*Math.cos(t),20+r*Math.sin(t)].map(n=>n.toFixed(2))};
 const arc=(f,t)=>`M${p(f,15)}A15 15 0 ${t-f>180?1:0} 1 ${p(t,15)}`;
 const from=bip?0:a0,lo=Math.min(from,ang),hi=Math.max(from,ang),[x,y]=p(ang,10),[sx,sy]=p(ang,3.5);
 return `<svg viewBox="0 0 40 40" style="width:${size}px;height:${size}px"><path d="${arc(a0,a1)}" stroke="#2a2f38" stroke-width="3" fill="none" stroke-linecap="round"${steps?' opacity="0"':''}/>${steps?Array.from({length:steps},(_,i)=>{const [a,b]=p(a0/2+i*(a1-a0)/2/(steps-1),16.5);return `<circle cx="${a}" cy="${b}" r="2.4" fill="${i==Math.round(v*(steps-1))?color:'#4b525e'}"/>`}).join(''):hi-lo>1?`<path d="${arc(lo,hi)}" stroke="${color}" stroke-width="3" fill="none" stroke-linecap="round"/>`:''}<circle cx="20" cy="20" r="11" fill="url(#kg)" stroke="#000" stroke-opacity=".45"/><line x1="${sx}" y1="${sy}" x2="${x}" y2="${y}" stroke="#d9dee6" stroke-width="2" stroke-linecap="round"/></svg><div class="k">${label}</div><div class="v">${val}</div>`;
}
const ck=(c,i,k)=>`<div class="knob" data-ch="${i}" data-k="${k}">${knob(c[k],K[k].c,K[k].l,kv[k](c[k]),ks(k),K[k].bip)}</div>`;
/* meters read the same scale as the faders beside them */
const dbv=d=>d>=0?.75+d/24:d>=-24?.75+d/48:.25+(d+24)/144, lit=p=>p>1e-4?Math.max(0,Math.min(1,Math.round(dbv(20*Math.log10(p))*40)/40)):0;
const fbody=(fv,i)=>`<div class="fader" data-f="${i}" tabindex="0" role="slider" aria-label="Volume" aria-valuetext="${dbOf(fv)} dB" style="--p:${fv}"><div class="ticks"></div><div class="track"></div><div class="fill"></div><div class="cap"></div></div>`;
const meter=i=>`<div class="meter" data-lv="${i}" aria-hidden="true"><i class="off"></i><i class="on"></i></div>`;
const fader=(fv,i)=>`<div class="fadersec"><div class="scale"><span>+6</span><span>0</span><span>-12</span><span>-24</span><span>-∞</span></div>${fbody(fv,i)}${meter(i)}</div><div class="db">${dbOf(fv)} dB</div>`;
let master=.75;
/* the master: a big knob inside a ring of lights that shows the level going out */
const mknob=()=>{const a=-135+master*270,q=r=>{const t=(a-90)*Math.PI/180;return [(50+r*Math.cos(t)).toFixed(2),(50+r*Math.sin(t)).toFixed(2)]},[x,y]=q(31),[u,w]=q(15);return `<svg viewBox="0 0 100 100" aria-hidden="true"><circle cx="50" cy="50" r="35.5" fill="#0d0e11"/><circle cx="50" cy="50" r="33.5" fill="url(#kg)" stroke="#000" stroke-opacity=".6"/><circle cx="50" cy="50" r="25" fill="none" stroke="#fff" stroke-opacity=".05"/><line x1="${u}" y1="${w}" x2="${x}" y2="${y}" stroke="#eda22c" stroke-width="4.5" stroke-linecap="round"/></svg>`};
const mshow=()=>{const k=$('#master .mk');if(!k)return;k.querySelector('.mkb').innerHTML=mknob();k.setAttribute('aria-valuetext',dbOf(master)+' dB');k.setAttribute('aria-valuenow',Math.round(master*100));$('#master .db').textContent=dbOf(master)+' dB'};
/* which keys play on a layer */
const spots=c=>{const s=new Set();for(const x of c.slots)if(x)for(let m=x.lo;m<=x.hi;m++)s.add(m);return s};
const trOf=c=>Math.round((c.tr-.5)*24);
const layerCl=c=>{const s=spots(c),t=trOf(c);return m=>c.off.has(m)?' dis':m>=c.from&&m<=c.to&&s.has(m+t)?' on':''};
const lane=c=>`left:${EDGE[c.from][0]}%;width:${EDGE[c.to][1]-EDGE[c.from][0]}%`;
let sure=null,sureT;
const rmBtn=(c,i)=>list().length>1?`<button class="del rm${sure===c?' sure':''}" data-rm="${i}" aria-label="Delete ${esc(c.n)}" title="Delete ${esc(c.n)}">${sure===c?'DELETE?':'✕'}</button>`:'';
const ident=(c,i)=>`<div class="ident" data-hit="${i}" title="Click to play${lay=='drum'&&DK[i]?' (key '+DK[i]+')':''}"><span class="led"></span>${icons[c.i]}<div class="nm${c.n.length>10?' long':''}" title="${esc(c.n)}">${esc(c.n)}</div><button class="pen" data-pic="${i}" aria-label="Change the picture and name of ${esc(c.n)}" title="Change the picture and name"><svg viewBox="0 0 12 12" aria-hidden="true"><path d="M1.5 10.5L2.2 7.9 8.3 1.8 10.2 3.7 4.1 9.8Z" fill="none" stroke="currentColor" stroke-width="1.3" stroke-linejoin="round"/></svg></button></div>`;
function hstrip(c,i,off){
 const L=sLearn==i,m=(k,html,cls='')=>L?mc(i+'.'+k,html,cls,true):html;
 return `<div class="hs${i==cur?' sel':''}${off?' off':''}${L?' learning':''}" data-i="${i}">${rmBtn(c,i)}
  <div class="id"><button class="learn${L?' armed':''}" data-slearn="${i}" aria-pressed="${L}" title="${L?'Finish linking':'Link the controls of this instrument to a MIDI controller'}">${L?'● DONE':'MIDI LEARN'}</button>${ident(c,i)}
   <div class="row2">${m('edit',`<button class="sm on" data-voice="${i}">EDIT</button>`,'bt')}</div><div class="row2">${['mute','solo'].map(k=>m(k,mbtn(c,i,k),'bt')).join('')}</div></div>
  <div class="main"><div class="ctl"><div class="ks">${['tr','tune','cut','att','rel','f1','f2','f3','pan'].map(k=>m(k,ck(c,i,k))).join('')}</div><div class="eqc">${eq(c,i)}${m('eqOn',`<button class="sm eqsw${c.eqOn?' lit':''}" data-eqsw="${i}" aria-label="Equalizer of ${esc(c.n)}" aria-pressed="${c.eqOn}" title="Switch the equalizer ${c.eqOn?'off':'on'}">ON</button>`,'bt')}</div>
   <div class="hf"><div class="top"><span class="lbl">VOLUME</span><span class="db">${dbOf(c.fv)} dB</span></div>${m('fv',fbody(c.fv,i),'fd')}${meter(i)}</div>
   ${chSel(c,i)}${outBox(c,i)}</div>
   <div><div class="lane"><b data-lane="${i}" style="${lane(c)}"><i data-h="from" title="First key"></i><i data-h="to" title="Last key"></i></b></div><div class="kb">${kbHTML(layerCl(c))}</div><div class="octs">${OCT}</div></div></div></div>`;
}
const mbtn=(c,i,k)=>`<button class="sm${c[k]?' '+k:''}" data-ms="${k}" data-c="${i}" aria-label="${k=='mute'?'Mute':'Solo'}" aria-pressed="${c[k]}">${k[0].toUpperCase()}</button>`,ms=(c,i)=>['mute','solo'].map(k=>mbtn(c,i,k)).join('');
/* MIDI channel an instrument listens to, 0 = all */
const chSel=(c,i)=>`<label class="mch"><span class="lbl">MIDI CH</span><span class="combo"><select data-mch="${i}" aria-label="MIDI channel of ${esc(c.n)}" title="MIDI channel this instrument listens to">${span(0,16).map(k=>`<option value="${k}"${k==c.mch?' selected':''}>${k||'All'}</option>`).join('')}</select></span></label>`;
const outMenu=(c,i)=>{const l=host.outs();return `<select data-out="${i}" aria-label="Output of ${esc(c.n)}">${[...new Set([...l,c.out])].map(o=>`<option${o==c.out?' selected':''}${l.includes(o)?'':' disabled'}>${o}</option>`).join('')}</select>`};
const outSel=(c,i)=>`<label class="out"><span class="lbl" style="font-size:9px">OUT</span>${outMenu(c,i)}</label>`,outBox=(c,i)=>`<label class="mch"><span class="lbl">OUTPUT</span><span class="combo">${outMenu(c,i)}</span></label>`;
const eq=(c,i)=>`<button class="eqthumb${c.eqOn?'':' no'}" data-eq="${i}" aria-label="Open the equalizer"><span>EQ</span><svg viewBox="0 0 84 30" preserveAspectRatio="none"><path d="${curve(c,84,30,42,Math.max(16,peak(c)))}" stroke="#4089c6" stroke-width="1.5" fill="none" vector-effect="non-scaling-stroke"/></svg></button>`;
/* the line at the bottom: how to play, or what to do next while a strip is learning */
const hint=()=>{const h=$('#hint'),L=sLearn!=null;if(!h)return;h.classList.toggle('lrn',L);h.textContent=L?(host.state().mc!='ok'?'MIDI LEARN: no MIDI controller is connected yet':mSel?'Now move the knob, fader or button on your controller':'Click a control in this strip, then move the one on your controller'):lay=='inst'?'Click a picture or keys (lower = louder), or type A to L. Z and X: octave':'Click a picture to play, or type A S D F …'};
function strips(){
 if(sLearn!=null&&(lay!='inst'||!st.inst[sLearn]))sLearn=mSel=null;hint();
 const inst=lay=='inst',soloed=list().some(c=>c.solo),box=$('#strips'),sc=box.scrollLeft,sy=box.scrollTop;
 box.classList.toggle('hz',inst);$('#addbar').hidden=!inst||list().length>=MAXCH();
 $('#strips').innerHTML=inst?list().map((c,i)=>hstrip(c,i,c.mute||(soloed&&!c.solo))).join(''):list().map((c,i)=>{const off=c.mute||(soloed&&!c.solo);return `<div class="strip${i==cur?' sel':''}${off?' off':''}" data-i="${i}">
  <button class="grip" data-grip="${i}" aria-label="Move ${esc(c.n)}: drag, or use the left and right arrow keys" title="Drag to move this channel"><i></i></button>
  ${rmBtn(c,i)}${ident(c,i)}
  <div class="row2"><button class="sm on" data-voice="${i}">VOICE</button></div>
  <div class="row2 eqdyn">${eq(c,i)}<button class="sm on${c.dyn.on?' dynon':''}" data-dyn="${i}" aria-label="Open dynamics" title="Dynamics${c.dyn.on?' (on)':''}">DYN</button></div>
  <div class="sendrow">${ck(c,i,'tune')}${ck(c,i,'atk')}</div><div class="sendrow">${ck(c,i,'f1')}${ck(c,i,'f2')}</div><div class="sendrow">${ck(c,i,'f3')}${ck(c,i,'pan')}</div>
  ${fader(c.fv,i)}
  <div class="row2">${ms(c,i)}</div>
  ${outSel(c,i)}</div>`}).join('')+
 (list().length<MAXCH()?`<button class="add" id="add" style="background:none"><div class="plus">+</div><div>ADD<br>CHANNEL</div></button>`:'');
 box.scrollLeft=sc;box.scrollTop=sy;$('#cntlbl').textContent=inst?'INSTRUMENTS':'CHANNELS';
 $('#count').textContent=list().length+' / '+MAXCH();
 $$('[data-lay]').forEach(b=>{b.classList.toggle('on',b.dataset.lay==lay);b.setAttribute('aria-pressed',b.dataset.lay==lay)});
 $('#kitlbl').textContent=lay=='drum'?'KIT':'PRESET';kitMenu();player();mixer();$('#mixbtn').hidden=!inst;
}
/* voice settings */
const HUES={orange:{h:29,s0:32,s1:78,l0:30,l1:46},blue:{h:208,s0:30,s1:62,l0:30,l1:52},green:{h:140,s0:18,s1:48,l0:28,l1:46}};
const inSel=m=>{const c=ch();return c.mode=='range'?m>=c.from&&m<=c.to:c.keys.has(m)};
/* a sample that reaches the end of the keyboard keeps doing so when ROOT KEY moves it */
const LOW=-99,HIGH=999;
const num=(p,v,cls='',i='')=>`<span class="num drag ${cls}" data-p="${p}" data-s="${i}">${v}</span>`;
const fmt={lv:v=>v.toFixed(1)+' dB',tn:v=>(v>0?'+':'')+v.toFixed(1)+' semi',a:String,b:String,lo:v=>nn(v==LOW?21:v),hi:v=>nn(v==HIGH?108:v),rt:nn,from:nn,to:nn};
function voice(){
 $('#pop').hidden=$('#dim').hidden=!open; if(!open)return;
 const c=ch(), dr=lay=='drum';
 $('#pop').classList.toggle('inst',!dr);
 $('#pic').innerHTML=icons[c.i]; $('#ptitle').textContent=c.n+(dr?' · VOICE SETTINGS':' · EDIT');
 $('#folder').hidden=$('#sfzopen').hidden=$('#sf2open').hidden=$('#addslot').hidden=$('#octb').hidden=dr;$('#octs').hidden=!dr;$('#picklbl').textContent=dr?'CHANGE CHANNEL':'CHANGE INSTRUMENT';$('#kb').classList.toggle('paint',!dr&&offMode);
 $('#picker').innerHTML=list().map((x,i)=>`<option value="${i}"${i==cur?' selected':''}>${i+1} · ${esc(x.n)}</option>`).join('');
 const learn=`<button class="learn${armed?' armed':''}" id="learn">● ${armed?'LISTENING…':'MIDI LEARN'}</button>`;
 const range=`<span class="g"><span class="lbl">FROM</span>${num('from',nn(c.from))}<span class="lbl">TO</span>${num('to',nn(c.to))}</span>`;
 $('#top').innerHTML=dr?
  `<span class="g"><span class="lbl">TRIGGER KEYS</span>${learn}</span><div class="mode"><button data-off="play" title="Play the keys: lower down on a key is louder" class="${playMode?'on':''}">PLAY</button><button data-mode="single" title="Click the keys that trigger this drum" class="${!playMode&&c.mode=='single'?'on':''}">SINGLE KEYS</button><button data-mode="range" title="Click the first and the last key that trigger this drum" class="${!playMode&&c.mode=='range'?'on':''}">KEY RANGE</button></div>${range}<button class="btn" id="clear">CLEAR</button><span class="g"><span class="lbl">CHOKE</span><span class="combo" style="min-width:64px"><select id="choke" aria-label="Choke group">${['None','1','2','3','4'].map(x=>`<option${x==c.choke?' selected':''}>${x}</option>`).join('')}</select></span></span>`:
  `${learn}${range}<div class="mode">${[['play','PLAY','Play the keys: lower down on a key is louder'],['','SET RANGE','Click the first and the last key this instrument plays'],['1','SWITCH OFF KEYS','Click keys that should stay silent']].map(([v,t,h])=>`<button data-off="${v}" title="${h}" class="${(playMode?'play':offMode?'1':'')==v?'on':''}">${t}</button>`).join('')}</div>${c.off.size?'<button class="btn" id="allon">ALL ON</button>':''}<div class="knob sideknob" data-rk title="Moves the root notes and key ranges of all samples. Samples sound too high: turn it up. Too low: turn it down.">${rkKnob(c)}</div><span class="g"><div class="mode"><button data-poly="1" class="${c.poly?'on':''}">POLY</button><button data-poly="" class="${c.poly?'':'on'}">MONO</button></div></span>`;
 keys(); slots();
}
/* ROOT KEY: moves the root notes and key ranges of all samples together, for files whose names count the octaves differently.
   The instrument's range follows where it ended with its samples; one that was set narrower or wider stays */
const rkKnob=c=>knob(.5+c.rs/48,'var(--tune)','ROOT KEY',(c.rs>0?'+':'')+c.rs+'<small>semi</small>',32,1);
const ends=c=>{const l=c.slots.filter(Boolean),k=v=>Math.max(21,Math.min(108,v));return l.length?[k(Math.min(...l.map(s=>s.lo))),k(Math.max(...l.map(s=>s.hi)))]:[21,108]};
function shiftRoots(c,b,R){
 R=Math.max(-24,Math.min(24,R));const d=R-b.rs,e=ends(b),at=(v,edge,far)=>v==far||(!b.rs&&v==edge)?(R?far:edge):v+d;
 c.rs=R;c.slots=b.slots.map(s=>s&&(d?{...s,rt:s.rt+d,lo:at(s.lo,21,LOW),hi:at(s.hi,108,HIGH)}:{...s}));
 const n=ends(c);c.from=b.from==e[0]?n[0]:b.from;c.to=b.to==e[1]?n[1]:b.to;if(c.from>c.to){c.from=b.from;c.to=b.to}}
/* load folder: read root notes from file names, then spread them by rule */
const mp={src:'own',files:[],name:'',down:1,up:1,ov:'near',gap:'silent',end:'rule',mc:3};let mapOpen=false;
const VT=[['ppp'],['pp'],['p','soft'],['mp'],['med','medium','mid'],['mf'],['f','hard'],['ff'],['fff']];
function readName(f){
 const n=f.replace(/^.*\//,'').replace(/\.[^.]+$/,'');let rt=null;
 const hits=[...n.matchAll(/(?<![A-Za-z])([A-Ga-g])([#sb]?)(-[12](?!\d)|-?\d)(?!\d)/g)];
 if(hits.length){const [,l,ac,o]=hits.pop(),oc=/^-[12]$/.test(o)?+o:+o.replace('-','');
  rt=NN.indexOf(l.toUpperCase())+(ac=='b'?-1:ac?1:0)+12*(oc+1+4-mp.mc)}
 else{const q=[...n.matchAll(/(?<!\d)(\d{2,3})(?!\d)/g)].map(x=>+x[1]).filter(x=>x>=21&&x<=108);if(q.length)rt=q.pop()}
 const w=n.toLowerCase().split(/[^a-z0-9]+/);let v=0;
 for(const t of w){const m=t.match(/^(?:v|vel|layer)(\d+)$/);if(m)v=+m[1];else{const i=VT.findIndex(a=>a.includes(t));if(i>=0)v=i+1}}
 const in_=rt>=21&&rt<=108;return {f:f.replace(/^.*\//,''),p:f,rt:in_?rt:null,away:rt!=null&&!in_,v};
}
function source(){
 if(mp.src=='cur')return ch().slots.filter(Boolean).map(s=>({...s,...(s.rt<21||s.rt>108)&&{rt:null,away:true}}));
 const a=mp.files.map(x=>({...readName(x.webkitRelativePath||x.name),file:x}));
 const by={};a.forEach(x=>{if(x.rt!=null)(by[x.rt]??=new Set).add(x.v)});
 a.forEach(x=>{if(x.rt==null)return;const l=[...by[x.rt]].sort((p,q)=>p-q),i=l.indexOf(x.v),k=l.length;x.a=Math.floor(i*127/k)+1;x.b=Math.floor((i+1)*127/k)});
 /* several files with the same note and velocity take turns */
 const tw={};a.forEach(x=>{if(x.rt!=null)(tw[x.rt+'|'+x.v]??=[]).push(x)});Object.values(tw).forEach(l=>{if(l.length>1)l.sort((p,q)=>p.p.localeCompare(q.p,'en',{numeric:true})).forEach((x,i)=>{x.sn=l.length;x.sp=i+1})});
 return a.sort((x,y)=>x.rt-y.rt||x.v-y.v);
}
function plan(){
 const src=source(),good=src.filter(x=>x.rt!=null),rs=[...new Set(good.map(x=>x.rt))].sort((a,b)=>a-b),own={},over=new Set(),gaps=[],zone={};
 /* nearest root; when two are equally near, the higher one, so it is pitched down */
 const near=(m,l)=>l.reduce((b,r)=>b==null||Math.abs(r-m)<=Math.abs(b-m)?r:b,null);
 const put=(m,r)=>{const z=zone[r]??=[m,m];z[0]=Math.min(z[0],m);z[1]=Math.max(z[1],m);own[m]??=r};
 const lo=Math.max(21,rs[0]-mp.down),hi=Math.min(108,rs.at(-1)+mp.up);
 for(let m=lo;m<=hi;m++){const c=rs.filter(r=>m>=r-mp.down&&m<=r+mp.up);if(c.length>1)over.add(m);
  if(!c.length){gaps.push(m);if(mp.gap=='fill')put(m,near(m,rs))}
  else{own[m]=near(m,c);(mp.ov=='both'?c:[own[m]]).forEach(r=>put(m,r))}}
 if(rs.length&&mp.end=='extend'){for(let m=21;m<lo;m++)put(m,rs[0]);for(let m=hi+1;m<=108;m++)put(m,rs.at(-1))}
 const d={};rs.slice(1).forEach((r,i)=>{const x=r-rs[i];d[x]=(d[x]||0)+1});
 const step=+(Object.entries(d).sort((a,b)=>b[1]-a[1])[0]||[0])[0];
 return {good,bad:src.filter(x=>x.rt==null),rs,own,over,gaps,zone,step,even:Object.keys(d).length<2};
}
const pl=(n,w)=>n+' '+w+(n==1?'':'s');
function mapper(){
 $('#map').hidden=!mapOpen;if(galFor===null)$('#dim2').hidden=!mapOpen;if(!mapOpen)return;
 const p=plan(),tot=mp.down+mp.up+1,B=(k,v,t)=>`<button data-mp="${k}" data-v="${v}" class="${mp[k]==v?'on':''}" aria-pressed="${mp[k]==v}">${t}</button>`;
 const step=(k,l)=>`<span class="lbl">${l}</span><div class="step"><button data-st="${k}" data-d="-1" aria-label="${l} less">−</button><b>${mp[k]}</b><button data-st="${k}" data-d="1" aria-label="${l} more">+</button></div>`;
 const nm=mp.src=='own'?mp.name||'Choose a folder of samples':'Samples already loaded';
 const ov=p.over.size,g=p.gaps.length,L=[];
 if(!p.good.length)L.push(mp.src=='own'&&!mp.files.length?'File names need a note in them, such as Piano C3 soft.wav or Bass_F#2.aif.':mp.src=='own'?'No root notes found in these file names. Names need a note such as C3 or F#2, or a MIDI number such as 60.':'This channel has no samples yet.');
 else{
  if(!ov&&!g)L.push('Perfect fit: no overlaps and no silent keys.');
  if(ov)L.push(mp.ov=='near'?`${pl(ov,'key')} would overlap (yellow). The nearest root note gets ${ov==1?'it':'each one'}.`:`${pl(ov,'key')} overlap (yellow) and will play two or more samples together.`);
  if(g)L.push(mp.gap=='fill'?`${pl(g,'key')} fell between samples and ${g==1?'was':'were'} filled from the nearest root note.`:`${pl(g,'key')} between samples will be silent.`);
  const tn=p.good.filter(x=>x.sn>1).length;if(tn)L.push(`${pl(tn,'sample')} share a note and velocity with others, so they take turns (round robin).`);
  const far=p.bad.filter(x=>x.away).length;if(far)L.push(`${pl(far,'file')} skipped, ${far==1?'its note lies':'their notes lie'} beyond the 88 keys.${mp.src=='own'?` Try MIDDLE C IS C${7-mp.mc}.`:''}`);p.bad=p.bad.filter(x=>!x.away);
  if(p.bad.length)L.push(`${pl(p.bad.length,'file')} skipped, no root note in the name: ${p.bad.slice(0,3).map(x=>esc(x.f)).join(', ')}${p.bad.length>3?'…':''}`)}
 const zi={};p.rs.forEach((r,i)=>zi[r]=i%2?'z2':'z1');
 $('#map').innerHTML=`<div class="ph"><span class="t" id="mtitle">${esc(ch().n)} · LOAD FOLDER</span><button class="x" aria-label="Close">✕</button></div>
 <div class="r"><span class="lbl">FOLDER</span><button class="ld big" id="pickdir">CHOOSE FOLDER</button><button class="btn" id="pickmulti">OR PICK FILES</button><span class="sp"></span>${ch().slots.some(Boolean)?`<span class="lbl">SPREAD</span><div class="mode">${B('src','own','NEW SAMPLES')}${B('src','cur','ALREADY LOADED')}</div>`:''}</div>
 <div class="r"><span class="lbl">FOUND</span><b class="name">${esc(nm)}</b><span class="sum">${pl(p.good.length,'sample')}, ${pl(p.rs.length,'root note')}${p.step?`, ${p.even?'':'mostly '}${pl(p.step,'half step')} apart`:''}</span><span class="sp"></span><span class="lbl">MIDDLE C IS</span><div class="mode">${B('mc',3,'C3')}${B('mc',4,'C4')}</div></div>
 <div class="r"><span class="lbl">RULE</span>${step('down','DOWN')}${step('up','UP')}<span class="sum">half steps, for every sample (${pl(tot,"key")} each)</span><div class="cells" aria-hidden="true">${'<i></i>'.repeat(mp.down)}<i class="rt"></i>${'<i></i>'.repeat(mp.up)}</div><span class="sp"></span><button class="btn" id="fit"${p.step?'':' disabled'}>FIT TO FOLDER</button></div>
 <div class="r"><span class="lbl">OVERLAPS</span><div class="mode">${B('ov','near','NEAREST ROOT')}${B('ov','both','PLAY BOTH')}</div><span class="sp"></span><span class="lbl">GAPS</span><div class="mode">${B('gap','silent','LEAVE SILENT')}${B('gap','fill','FILL')}</div><span class="sp"></span><span class="lbl">KEYBOARD ENDS</span><div class="mode">${B('end','rule','BY RULE')}${B('end','extend','EXTEND')}</div></div>
 <div class="keysbox"><div class="kb">${kbHTML(m=>(p.own[m]!=null?' '+zi[p.own[m]]:'')+(zi[m]?' root':'')+(p.over.has(m)?' ov':''))}</div><div class="octs">${OCT}</div></div>
 <div class="stat">${L.join('<br>')}</div>
 <div class="r" style="margin:0"><span class="sum">Blue and green show where one sample ends and the next begins. Orange dots are root notes.</span><span class="sp"></span><button class="btn big" id="mcancel">CANCEL</button><button class="ld big" id="mload"${p.good.length?'':' disabled'}>${mp.src=='cur'?'APPLY TO':'LOAD'} ${pl(p.good.length,'SAMPLE').toUpperCase()}</button></div>`;
}
async function applyMap(){
 const p=plan(),c=ch(),cu=c.uid;mapOpen=false;mapper();if(mp.src=='own'&&!await loadAll(p.good))return;
 if(ch()?.uid!=cu)return;const l=p.good.filter(x=>x.id).map(x=>slot(x.f,x.a,x.b,{...x.sn>1&&{sn:x.sn,sp:x.sp},id:x.id,lv:x.lv||0,tn:x.tn||0,lo:p.zone[x.rt][0],hi:p.zone[x.rt][1],rt:x.rt}));
 if(!l.length)return;c.slots=l;c.off.clear();if(mp.src!='cur'){c.src=mp.src=='own'?mp.name:'';c.rs=0;delete c.sfz}
 c.from=Math.min(...p.rs.map(r=>p.zone[r][0]));c.to=Math.max(...p.rs.map(r=>p.zone[r][1]));
 $('#list').scrollTop=0;all();commit();
}
/* load an SFZ file: the common opcodes, enough to show its regions */
/* the SFZ window; the files themselves are read in sfz.js */
let sfzOpen=false;const sf={name:'',txt:'',have:null,dir:''};
/* a strip has one attack and one release knob. They show the shortest of all samples; a sample that needs longer keeps the difference on top */
function envelopes(l){const own=l.filter(y=>!y.after),least=k=>Math.min(...(own.length?own:l).map(y=>y[k])),att=least('att'),rel=Math.max(.03,least('rel')),r3=v=>Math.round(v*1e3)/1e3;
 for(const y of l){if(y.att-att>.002)y.xa=r3(y.att-att);if(y.rel-rel>.01)y.xr=r3(y.rel-rel);delete y.att;delete y.rel;delete y.after}return {att,rel}}
const sfzKey=v=>{if(/^-?\d+$/.test(v))return +v;const m=String(v).match(/^([a-gA-G])([#sb]?)(-?\d)$/);return m?NN.indexOf(m[1].toUpperCase())+(m[2]=='b'?-1:m[2]?1:0)+12*(+m[3]+1):null};
const npath=p=>{const o=[];for(const x of p.replace(/\\/g,'/').toLowerCase().split('/'))x=='..'?o.pop():x&&x!='.'&&o.push(x);return o.join('/')};
/* find a file in the chosen folder: the longest matching end of its path wins */
const sfzFind=p=>{if(p[0]=='*')return {name:p,arrayBuffer:async()=>sfzWave(p.slice(1))};if(!sf.have)return null;const q=npath(p).split('/');for(let i=0;i<q.length;i++){const f=sf.have.get(q.slice(i).join('/'));if(f)return f}return null};
const sfzIndex=files=>{const m=new Map();for(const f of files){const q=npath(f.path||f.webkitRelativePath||f.name).split('/');for(let i=0;i<q.length;i++){const k=q.slice(i).join('/');if(!m.has(k))m.set(k,f)}}return m};
async function sfzJoin(txt,depth=0){let o='',i=0;for(const m of txt.matchAll(/^[ \t]*#include\s+"([^"]+)"/gm)){const f=depth<8&&sfzFind(m[1]);if(!f)continue;o+=txt.slice(i,m.index)+'\n'+await sfzJoin(await f.text(),depth+1)+'\n';i=m.index+m[0].length}return o+txt.slice(i)}
function sfzWin(){
 $('#sfz').hidden=!sfzOpen;if(!sfzOpen){return}$('#dim2').hidden=false;
 const p=parseSfz(sf.txt),rs=[...new Set(p.regs.map(x=>x.rt))].sort((a,b)=>a-b),own={},L=[],files=[...new Set(p.regs.map(x=>x.path))].filter(f=>f[0]!='*'),waves=p.regs.some(x=>x.path[0]=='*');
 p.regs.forEach(x=>{for(let m=x.lo;m<=x.hi;m++)own[m]??=x.rt});
 const found=sf.have?files.filter(f=>sfzFind(f)).length:0;
 if(sf.txt&&!p.regs.length)L.push(p.inc.length&&!sf.have?`This SFZ file is built from ${pl(p.inc.length,'other file')}. Choose the folder that holds everything and it will be put together.`:p.inc.length?`Not found in the folder: ${p.inc.slice(0,3).map(esc).join(', ')}`:'No playable samples found in this file.');
 if(p.regs.length){L.push(`${pl(p.regs.length,'region')} on ${pl(rs.length,'root note')}, using ${files.length?pl(files.length,'sample file'):'built-in waves'}.`);
  const extra=[p.skip.length?`In the file but not used here: ${p.skip.slice(0,6).map(esc).join(', ')}${p.skip.length>6?' and '+(p.skip.length-6)+' more':''}`:''].filter(Boolean);if(p.info.sw)L.push(`Key switches: ${p.info.sw.map(([a,b])=>a==b?nn(a):nn(a)+' to '+nn(b)).slice(0,4).join(', ')} choose the sound.`);if(p.after)L.push(`${pl(p.after,'region')} ${p.after==1?'plays':'play'} when a key is let go.`);if(p.ccs.length)L.push(`Reacts to MIDI controller ${p.ccs.slice(0,8).join(', ')}${p.ccs.length>8?' and others':''}.`);
  const own=[p.regs.some(x=>x.fi)&&(p.regs.some(x=>x.fi?.some(f=>f.v>0&&f.t[0]=='l'))?'filter (softer notes are darker)':'filter'),p.regs.some(x=>x.pe)&&'equalizer'].filter(Boolean);if(own.length)L.push(`The file's own ${own.join(' and ')} ${own.length>1?'are':'is'} used, on top of CUTOFF and EQ on the strip.`);if(extra.length)L.push(`<span>${extra.join('. ')}</span>`)}
 $('#sfz').innerHTML=`<div class="ph"><span class="t" id="stitle">${esc(ch().n)} · LOAD SFZ</span><button class="x" aria-label="Close">✕</button></div>
 <div class="r"><span class="lbl">SFZ FILE</span><button class="ld big" id="picksfz">CHOOSE SFZ FILE</button><b class="name">${esc(sf.name)||'<span class="sum">None chosen</span>'}</b></div>
 <div class="r"><span class="lbl">SAMPLES</span><button class="ld big" id="picksdir">CHOOSE FOLDER</button><b class="name">${esc(sf.dir)}</b><span class="sum">${!sf.have?'Point to the folder that holds its samples':!files.length?'':found==files.length?`all ${files.length} samples found`:`${found} of ${files.length} samples found, ${files.length-found} missing`}</span></div>
 <div class="keysbox"><div class="kb">${kbHTML(m=>(own[m]!=null?(rs.indexOf(own[m])%2?' z2':' z1'):'')+(rs.includes(m)?' root':''))}</div><div class="octs">${OCT}</div></div>
 <div class="stat">${L.join('<br>')||'<span>Choose an SFZ file to see where its samples sit on the keyboard.</span>'}</div>
 <div class="r" style="margin:0"><span class="sum">The key and velocity ranges come from the SFZ file, so no rule is needed.</span><span class="sp"></span><button class="btn big" id="scancel">CANCEL</button><button class="ld big" id="sload"${p.regs.length&&(found||waves)?'':' disabled'}>LOAD INSTRUMENT</button></div>`;
}
async function applySfz(){
 const P=parseSfz(sf.txt),p=P.regs,c=ch(),cu=c.uid,by=new Map();sfzOpen=false;all();
 p.forEach(x=>{if(/^release/.test(P.info.md[x.mi]?.tr||''))x.after=1;if(!by.has(x.path)){const f=sfzFind(x.path);by.set(x.path,f&&{f:x.f,file:f})}x.job=by.get(x.path)});
 if(!await loadAll([...by.values()].filter(Boolean))||ch()?.uid!=cu)return;
 const l=p.filter(x=>x.job?.id).map(({job,path,...x})=>({...x,id:job.id}));if(!l.length)return;
 const {att,rel}=envelopes(l);
 c.slots=l;c.rs=0;c.sfz={...P.info,on:l.flatMap((y,i)=>P.info.md[y.mi]?.oc?[i]:[])};if(!c.sfz.on.length)delete c.sfz.on;c.src='SFZ · '+sf.name;c.off.clear();
 c.from=Math.min(...l.map(x=>x.lo));c.to=Math.max(...l.map(x=>x.hi));
 c.att=Math.min(1,Math.sqrt(Math.max(0,att)/5));c.rel=Math.min(1,Math.sqrt(rel/8));
 $('#list').scrollTop=0;all();commit();
}
/* knobs that are not on a strip: equalizer (eq.band.param) and effects (fx.slot.index) */
const fHz=f=>f<1000?Math.round(f)+' Hz':(f/1000).toFixed(f<1e4?2:1)+' kHz';
const DYN=[['THRESHOLD',.7,v=>Math.round(v*60-60)+' dB'],['ATTACK',.667,v=>{const m=.1*1000**v;return m<10?m.toFixed(1)+' ms':Math.round(m)+' ms'}],['RELEASE',.515,v=>Math.round(20*50**v)+' ms'],['MIX',1,v=>Math.round(v*100)+'%']];
function xk(id){const [t,n,p]=id.split('.');
 if(t=='fx'){const x=fx[n],a=x.p[x.t],d=FXT[x.t][1][p];return {v:a[p],set:v=>a[p]=v,def:d[1],c:`var(--fx${+n+1})`,l:d[0],val:()=>fxVal(x,p),bip:0,...d[0]=='MODE'&&{steps:3,set:v=>a[p]=modeOf(v)/2,next:()=>a[p]=(modeOf(a[p])+1)%3/2}}}
 if(t=='hc'){const h=ch().hc;return {v:h.v[n],set:v=>{h.v[n]=v;h.on=true},def:newHc().v[n],c:'#6fa5d3',l:n=='0'?'FREQUENCY':'SLOPE',val:()=>n=='0'?fHz(hcHz(h.v[0])):hcSl(h.v[1]).toFixed(1)+' dB/oct'}}
 if(t=='dyn'){const a=ch().dyn.v,d=DYN[n];return {v:a[n],set:v=>a[n]=v,def:d[1],c:'var(--tune)',l:d[0],val:()=>d[2](a[n])}}
 const b=ch().eq[n],c=BANDS[n][2];
 return p=='f'?{v:Math.log(b.f/20)/Math.log(1000),set:v=>b.f=20*1000**v,def:Math.log(BANDS[n][3]/20)/Math.log(1000),c,l:'FREQ',val:()=>fHz(b.f)}
  :p=='g'?{v:(b.g+15)/30,set:v=>b.g=Math.round((v*30-15)*10)/10,def:.5,c,l:'GAIN',bip:1,val:()=>(b.g>0?'+':'')+b.g.toFixed(1)+' dB'}
  :{v:Math.log(b.q/.3)/Math.log(30),set:v=>b.q=.3*30**v,def:Math.log((n%3?1:.7)/.3)/Math.log(30),c,l:'WIDTH Q',val:()=>b.q.toFixed(2)}}
const xi=id=>{const k=xk(id);return knob(k.v,k.c,k.l,k.val(),36,k.bip,k.steps)},xd=id=>`<div class="knob" data-x="${id}">${xi(id)}</div>`;
const HIST=['undo','redo'].map(k=>`<button class="btn" data-hist="${k}" title="${k=='undo'?'Undo (Cmd+Z)':'Redo (Shift+Cmd+Z)'}"><svg viewBox="0 0 16 16" aria-hidden="true"${k=='redo'?' style="transform:scaleX(-1)"':''}><path d="M3.2 5.2A5.6 5.6 0 1 1 2.5 9.2M2.7 1.8V5.6H6.5" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/></svg>${k.toUpperCase()}</button>`).join('');$('#phist').innerHTML=HIST;
const notes=(x,n)=>`<div class="lr">${[['L',0,'Left'],['R',6,'Right']].map(([t,i,w])=>`<label>${t}<select data-note="${n}.${i}" aria-label="${w} echo, note value">${DIV.map((d,j)=>`<option value="${j/10}"${j==Math.round(x.p.sdelay[i]*10)?' selected':''}>${d}</option>`).join('')}</select></label>`).join('')}<span class="k">TIME</span></div>`;
function drawFx(){fx.forEach((x,n)=>{$('#fxb'+n).innerHTML=`<div class="t"><b style="color:var(--fx${n+1})">FX ${n+1}</b><span class="combo"><select data-fxt="${n}" aria-label="Effect ${n+1}">${Object.entries(FXT).map(([k,v])=>`<option value="${k}"${k==x.t?' selected':''}>${v[0]}</option>`).join('')}</select></span>${isDelay(x.t)?`<button class="btn${x.sync?' on':''}" data-sync="${n}" aria-pressed="${x.sync}" title="Follow the tempo">SYNC</button>`:''}</div><div class="kn">${FXT[x.t][2].map(i=>i==null?'<i></i>':x.t=='sdelay'&&x.sync&&!i?notes(x,n):xd(`fx.${n}.${i}`)).join('')}</div>`})}
/* equalizer window */
const GX=790,GY=270,ex=f=>Math.log(f/20)/Math.log(1000)*GX;let R=18;const ey=g=>GY/2-g/R*(GY/2-8);
/* the scale is +/-18 dB and widens when stacked bands go further */
const peak=c=>Math.max(...Array.from({length:241},(_,i)=>Math.abs(resp(c,20*1000**(i/240)))),...c.eq.map(b=>Math.abs(b.g)));
const range=c=>Math.max(18,Math.ceil((peak(c)+1)/6)*6);
const grid=()=>{const step=R>30?12:6;let h='';for(let g=-Math.floor(R/step)*step;g<=R;g+=step)h+=`<path d="M0 ${ey(g)}H${GX}" stroke="${g?'#2a2f38':'#5a6070'}"/><text x="5" y="${ey(g)+(g==R?11:-4)}">${g>0?'+':''}${g}</text>`;return h};
function eqWin(){
 $('#eq').hidden=!eqOpen;if(!eqOpen)return;$('#dim2').hidden=false;const c=ch();$('#eq').classList.toggle('byp',!c.eqOn);
 const vl=[20,30,40,50,60,80,100,200,300,400,500,600,800,1e3,2e3,3e3,4e3,5e3,6e3,8e3,1e4,2e4].map(f=>`<path d="M${ex(f)} 0V${GY}" stroke="${/^[125]/.test(f)?'#323743':'#22262d'}"/>`+([50,100,200,500,1e3,2e3,5e3,1e4].includes(f)?`<text x="${ex(f)+4}" y="${GY-6}">${f<1e3?f:f/1e3+'k'}</text>`:'')).join('');
 $('#eq').innerHTML=`<div class="ph"><span>${icons[c.i]}</span><span class="t" id="etitle">${esc(c.n)} · EQ</span><div class="mode" style="margin-left:14px"><button data-eqon="1" class="${c.eqOn?'on':''}">ON</button><button data-eqon="" class="${c.eqOn?'':'on'}">OFF</button></div><button class="btn" id="eqflat">FLAT</button><span class="hist">${HIST}</span><button class="x" aria-label="Close">✕</button></div>
 <svg class="g" viewBox="0 0 ${GX} ${GY}" preserveAspectRatio="none">${vl}<g id="hl"></g><path class="cv" id="cvf" fill="rgba(111,165,211,.14)"/><path class="cv" id="cvl" fill="none" stroke="#a9cdea" stroke-width="2.4"/>${BANDS.map((b,i)=>`<g class="pt" data-pt="${i}"><circle r="20" fill="transparent"/><circle r="10" fill="${b[2]}" stroke="#101215" stroke-width="2"/><text y="4.3">${i+1}</text></g>`).join('')}</svg>
 <div class="eqbs">${BANDS.map((b,i)=>`<div class="eqb" style="--bc:${b[2]}"><div class="n">${i+1} ${b[0]}<span>${b[1]}</span></div><div class="ks">${['f','g','q'].map(p=>xd(`eq.${i}.${p}`)).join('')}</div></div>`).join('')}</div>
 <div class="pfoot">Drag a point sideways for frequency, up and down for gain. Double-click a point or knob to reset it.</div>`;
 eqDraw();
}
function dynWin(){
 $('#dyn').hidden=!dynOpen;if(!dynOpen)return;$('#dim2').hidden=false;const c=ch(),on=c.dyn.on;$('#dyn').classList.toggle('byp',!on);
 $('#dyn').innerHTML=`<div class="ph"><span>${icons[c.i]}</span><span class="t" id="dtitle">${esc(c.n)} · DYNAMICS</span><button class="x" aria-label="Close">✕</button></div>
 <div class="dknobs">${[0,1,2,3].map(i=>xd(`dyn.${i}`)).join('')}</div>
 <div class="dfoot"><div class="mode"><button data-dynon="1" class="${on?'on':''}">ON</button><button data-dynon="" class="${on?'':'on'}">OFF</button></div><span class="hist">${HIST}</span></div>`;
 if(now)histBtns();
}
function eqDraw(){const c=ch();R=range(c);$('#hl').innerHTML=grid();const d=Array.from({length:241},(_,i)=>(i?'L':'M')+(i/240*GX).toFixed(1)+' '+ey(resp(c,20*1000**(i/240))).toFixed(1)).join('');$('#cvl').setAttribute('d',d);$('#cvf').setAttribute('d',d+`L${GX} ${GY/2}L0 ${GY/2}Z`);
 $$('#eq .pt').forEach((p,i)=>p.setAttribute('transform',`translate(${ex(c.eq[i].f)} ${ey(c.eq[i].g)})`));$$('#eq [data-x]').forEach(k=>k.innerHTML=xi(k.dataset.x))}
let whites=[];for(let m=21;m<=108;m++)if(!NN[m%12].includes('#'))whites.push(m);
const W=whites.length,EDGE={};
for(let m=21,w=-1;m<=108;m++){const b=NN[m%12].includes('#');if(!b)w++;EDGE[m]=b?[(w+.68)/W*100,(w+1.32)/W*100]:[w/W*100,(w+1)/W*100]}
const keyAt=f=>{let b=21;for(let m=21;m<=108;m++)if(Math.abs((EDGE[m][0]+EDGE[m][1])/2-f)<Math.abs((EDGE[b][0]+EDGE[b][1])/2-f))b=m;return b};
/* recolour keys in place, so a touch drag is not interrupted */
const recolour=(kb,cl)=>{for(const e of kb.children)e.className=(NN[e.dataset.m%12].includes('#')?'b':'w')+cl(+e.dataset.m)};
const OCT=whites.map((m,i)=>m%12==0?`<span style="left:${(i+.5)/W*100}%">${nn(m)}</span>`:'').join('');
$('#octs').innerHTML=OCT;
function keys(){
 const c=ch(),inst=lay=='inst';let cl=m=>inSel(m)?' on':'';
 if(inst){const l=layerCl(c),t=trOf(c),roots=new Set(c.slots.filter(Boolean).map(s=>s.rt-t));cl=m=>l(m)+(roots.has(m)?' root':'');
  $('#octb').innerHTML=[21,...whites.filter(m=>m%12==0&&m<108)].map(m=>{const e=m==21?23:m+11,n=span(m,e).filter(x=>c.off.has(x)).length,t=e-m+1;
   return `<button data-oct="${m}" class="${n==t?'no':n?'part':''}" aria-pressed="${n==t}" title="${n==t?'Switch this octave on':'Switch this octave off'}" style="left:calc(${EDGE[m][0]}% + 1px);width:calc(${EDGE[e][1]-EDGE[m][0]}% - 2px)">${m==21?nn(21):nn(m)+(n==t?' · OFF':n?' · PART OFF':' · ON')}</button>`}).join('')}
 const kb=$('#kb');if(!kb.children.length)kb.innerHTML=kbHTML(()=>'');recolour(kb,cl);
}
const span=(a,b)=>Array.from({length:b-a+1},(_,i)=>a+i);
const offText=c=>{const o=[...c.off].sort((a,b)=>a-b),r=[];o.forEach(m=>{const l=r.at(-1);l&&l[1]==m-1?l[1]=m:r.push([m,m])});return r.map(([a,b])=>a==b?nn(a):nn(a)+' to '+nn(b)).join(', ')};
const foot=()=>{const c=ch(),n=c.slots.filter(Boolean).length;$('#foot').textContent=lay=='drum'?'Samples share a hit wherever their velocity ranges overlap. Separate ranges = soft / hard layers.':(c.src?`${c.src}. `:'')+(c.off.size?`Switched off: ${offText(c)}. The samples stay loaded. `:'Orange dots mark the root notes. ')+(n>8?n+' samples, scroll for more. ':'')+(n>ROWS?` The list shows the first ${ROWS}.`:'')};
const ROWS=200;
/* the samples that sounded last in the EDIT window: marked in the list, which scrolls to the first of them. Notes of a chord count together */
let heard={uid:'',l:new Set(),t:0};
function showHeard(c,l,n,v){const now=performance.now();heard=heard.uid==c.uid&&now-heard.t<60?heard:{uid:c.uid,l:new Set(),t:now};l.forEach(i=>heard.l.add(i));
 $$('#slots tr').forEach((r,i)=>r.classList.toggle('hit',heard.l.has(i)));const i=Math.min(...heard.l),r=$(`#slots [data-row="${i}"]`),b=$('#list');
 if(r){const z=b.getBoundingClientRect(),y=r.getBoundingClientRect(),k=z.height/b.offsetHeight;if(y.top<z.top||y.bottom>z.bottom)b.scrollTo({top:b.scrollTop+(y.top+y.height/2-z.top-z.height/2)/k,behavior:'smooth'})}
 const f=l.map(i=>c.slots[i]?.f).filter(Boolean);$('#foot').textContent=`${nn(n)}, velocity ${v}: ${f.slice(0,3).join(', ')}${f.length>3?` and ${f.length-3} more`:''}`}
/* the same for a drum: the sample or the two blended samples of this hit */
function drumHeard(c,li,k){const L=layersOf(c)[li],s=L&&L.s.filter(x=>x.id);if(!s?.length)return;const n=s.length,a=n==2&&c.rr?DSP.MIX[c.rrn][k]:null,hit=a==null?[s[n==1||(c.rr&&n<3)?0:k]]:a==100?[s[0]]:a==0?[s[1]]:s,now=performance.now();
 heard=heard.uid==c.uid&&now-heard.t<60?heard:{uid:c.uid,l:new Set(),t:now};hit.forEach(x=>heard.l.add(c.slots.indexOf(x)));$$('#slots tr').forEach((r,i)=>r.classList.toggle('hit',heard.l.has(i)))}
/* round robin: 1 sample in a layer = small automatic changes, 2 = blends of both, 3 or more = they simply take turns */
const sg=(x,d)=>(x>0?'+':'')+x.toFixed(d),HIT=DSP.HITS.map(([p,l,t])=>[sg(p,0),sg(l,1),sg(t,0)]);
const MIX={2:[100,0],3:[100,0,50],4:[100,0,70,30]};
/* the velocities are split wherever the set of samples covering them changes; each stretch {a, b, s} is a layer of its own */
const layersOf=c=>{const l=c.slots.slice(0,8).filter(Boolean),e=[...new Set(l.flatMap(s=>[s.a,s.b+1]))].sort((x,y)=>x-y);
 return e.slice(0,-1).map((a,i)=>({a,b:e[i+1]-1,s:l.filter(s=>s.a<=a&&s.b>=e[i+1]-1)})).filter(L=>L.s.length)};
/* what the table says about a sample: [short text, all stretches] */
const turnsOf=(c,s,ls)=>{const one=L=>{const n=L.s.length,i=L.s.indexOf(s)+1;return c.rr&&n<3?(n>1?i+' of 2 · blended':'× '+c.rrn+' variations'):n>1?i+' of '+n:'single'},
 mine=ls.filter(L=>L.s.includes(s)),t=mine.map(one);return [t.every(x=>x==t[0])?t[0]:c.rr&&mine.every(L=>L.s.length<3)?'partly blended':'partly shared',mine.map((L,i)=>`Velocity ${L.a}–${L.b}: ${t[i]}`).join('\n')]};
function rrbox(){
 const c=ch(),box=$('#rrbox'),ls=layersOf(c);$('#hitrow').hidden=box.hidden=lay!='drum'||!ls.length;if(box.hidden)return;hcBox();
 c.rrl=Math.min(c.rrl,ls.length-1);const L=ls[c.rrl].s,n=L.length,sim=ls.some(l=>l.s.length<3),on=c.rr&&sim;
 const chip=(i,top,mix,txt)=>`<div class="hit" data-hk="${i}"><b>HIT ${i+1}</b><span>${top}</span>${mix==null?'':`<em><i style="width:${mix}%"></i></em>`}<small>${txt}</small>${on?`<small data-rs="${i}">${ringPart(c,i)}</small>`:''}</div>`;
 const nm=i=>`<b title="${esc(L[i].f)}">${esc(L[i].f)}</b>`;let chips;
 if(n>2)chips=L.slice(0,8).map((s,i)=>chip(i,'Sample '+(i+1),null,'as recorded')).join('');
 else if(!c.rr)chips=n==1?chip(0,'The sample',null,'same every hit'):L.map((s,i)=>chip(i,'Sample '+'AB'[i],null,'as recorded')).join('');
 else chips=Array.from({length:c.rrn},(_,i)=>{const [p,l,t]=HIT[i],tx=i?`${p} ct · ${l} dB · tone ${t}%`:'unchanged';
   if(n==1)return chip(i,i?'Variation':'Original',null,tx);const a=MIX[c.rrn][i];return chip(i,a==100?'A only':a==0?'B only':`A ${a} / B ${100-a}`,a,i>1?tx:'unchanged')}).join('');
 const why=n>2?`${n} real samples in this layer take turns. Nothing is simulated.`:!c.rr?(n==1?`${nm(0)} repeats unchanged.`:`${nm(0)} and ${nm(1)} take turns as they are.`):n==1?`${nm(0)} only: each variation changes pitch, level and tone slightly.`:`A = ${nm(0)}, B = ${nm(1)}. Blended, with their peaks lined up.`;
 box.innerHTML=`<div class="rrtop"><span class="lbl">REPEATED HITS</span>${sim?`<div class="mode"><button data-rr="" class="${c.rr?'':'on'}">ORIGINAL</button><button data-rr="1" class="${c.rr?'on':''}">ROUND ROBIN</button></div>`:'<span class="rrauto">ROUND ROBIN · AUTOMATIC</span>'}
  ${on?`<span class="lbl">VARIATIONS</span><div class="mode">${[2,3,4].map(v=>`<button data-rrn="${v}" class="${c.rrn==v?'on':''}">${v}</button>`).join('')}</div><div class="knob ringk sideknob" data-ring title="${c.i=='snare'?'Adds a little snare wire buzz':'Adds a little ringing tone'}">${ringKnob(c)}</div>`:''}
  </div>
  <div class="hits">${chips}</div><div class="why"><span>${why}</span>${ls.length>1?`<span class="combo rrlayer"><select data-rrl aria-label="Velocity layer shown">${ls.map((l,i)=>`<option value="${i}"${i==c.rrl?' selected':''}>Velocity ${l.a}–${l.b}</option>`).join('')}</select></span>`:''}</div>`;
}
/* how strong the ring is with the knob fully clockwise. Up to version 8 this was 1; Ilko set it to what was 30 %.
   rk marks strips saved with today's scale, older ones are converted in back() */
const RING=.3;
const ringPart=(c,i)=>c.ring&&DSP.HITS[i]?`ring ${Math.round(c.ring*DSP.HITS[i][3])}%`:'no ring';
const ringKnob=c=>knob(c.ring,'#eda22c','RING',c.ring?Math.round(c.ring*100)+'%':'off',32);
/* velocity-controlled high cut: soft hits are cut from FREQUENCY upwards, harder ones less, a full hit not at all */
const hcKnob=n=>`<div class="knob sideknob" data-x="hc.${n}">${hcIn(n)}</div>`,hcIn=n=>{const k=xk('hc.'+n);return knob(k.v,k.c,k.l,k.val(),32)};
function hcBox(){const h=ch().hc;$('#hcbox').classList.toggle('byp',!h.on);$('#hcbox').innerHTML=`<div class="rrtop"><span class="lbl">VELOCITY HIGH CUT</span><div class="mode"><button data-hcon="1" class="${h.on?'on':''}">ON</button><button data-hcon="" class="${h.on?'':'on'}">OFF</button></div></div><div class="hcks">${hcKnob(0)}${hcKnob(1)}</div><div class="why">Softer hits get darker.</div>`}
function kbHTML(cl){let w=-1,h='';
 for(let m=21;m<=108;m++){const bl=NN[m%12].includes('#');if(!bl)w++;
  h+=bl?`<i class="b${cl(m)}" data-m="${m}" title="${nn(m)}" style="left:calc(${(w+1)/W*100}% - ${100/W*.32}%);width:${100/W*.64}%"></i>`:`<i class="w${cl(m)}" data-m="${m}" title="${nn(m)}"></i>`}
 return h;
}
function slots(){
 const c=ch(),dr=lay=='drum',full=c.slots.filter(Boolean),k=s=>s.a+'-'+s.b;
 const rs=[...new Set(full.map(k))].sort((x,y)=>parseInt(x)-parseInt(y)),H=HUES[vcol],ls=dr?layersOf(c):[];
 const col=(s,a=1)=>{const t=rs.length<2?1:rs.indexOf(k(s))/(rs.length-1);return `hsla(${H.h},${Math.round(H.s0+(H.s1-H.s0)*t)}%,${Math.round(H.l0+(H.l1-H.l0)*t)}%,${a})`};
 $('#thead').innerHTML=(dr?['#','SAMPLE','VELOCITY','','TAKES TURNS','LEVEL','TUNE','LISTEN']:['#','SAMPLE','KEYS','ROOT','VELOCITY','','LEVEL','TUNE','LISTEN','']).map(x=>`<th>${x}</th>`).join('');
 $('#slots').innerHTML=c.slots.slice(0,dr?8:ROWS).map((s,i)=>{
  const del=dr?'':`<td><button class="del" data-del="${i}" aria-label="Remove slot ${i+1}" title="Remove slot">✕</button></td>`;
  const td=x=>`<td>${x}</td>`,pair=(a,b)=>td(`<div class="vel">${a}–${b}</div>`),no='<span class="num">–</span>',ld=`<button class="ld" data-load="${i}">LOAD</button>`;
  if(!s)return `<tr class="empty">${td(i+1)}${td(`<div class="fname"><span style="font-style:italic">Empty slot</span>${ld}${dr?'<span class="delgap"></span>':''}</div>`)}${dr?'':pair(no,no)+td('–')}${pair(no,no)}${td('<span class="vbar" style="opacity:.5"></span>')}${dr?td('–'):''}${td('–')}${td('–')}${td('<button class="play" style="opacity:.3" disabled aria-label="Listen">▶</button>')}${del}</tr>`;
  const [tt,th]=dr?turnsOf(c,s,ls):[],n=(p,cls)=>num(p,fmt[p](s[p]),cls,i);
  return `<tr data-row="${i}"${heard.uid==c.uid&&heard.l.has(i)?' class="hit"':''}>${td(i+1)}${td(`<div class="fname"><span title="${esc(s.f)}"${s.id?'':' class="miss"'}>${s.id?'':'Missing: '}${esc(s.f)}</span>${ld}${dr?`<button class="del" data-del="${i}" aria-label="Delete the sample in slot ${i+1}" title="Delete this sample">✕</button>`:''}</div>`)}${dr?'':pair(n('lo'),n('hi'))+td(n('rt'))}${pair(n('a'),n('b'))}${td(`<span class="vbar"><i style="left:${(s.a-1)/127*100}%;width:${(s.b-s.a+1)/127*100}%;background:${col(s)}"></i></span>`)}${dr?td(`<span class="rr" style="background:${col(s,.16)};color:${col(s)}" title="${th}">${tt}</span>`):''}${td(n('lv','wide'))}${td(n('tn','wide'))}${td(`<button class="play" data-play="${i}" aria-label="Listen" title="Hold to listen">▶</button>`)}${del}</tr>`}).join('');
 rrbox();foot();
}
function gallery(){
 $('#gal').hidden=$('#dim2').hidden=galFor===null; if(galFor===null)return;
 $('#gtitle').textContent=galFor<0?'ADD CHANNEL':'CHANGE PICTURE AND NAME';
 $('#gname').hidden=galFor<0;if(galFor>=0)$('#gname input').value=list()[galFor].n;$('#ggrid').innerHTML=GAL[lay].map(([i,n])=>`<button data-g="${i}" data-n="${n}" class="${galFor>=0&&list()[galFor].i==i?'on':''}">${icons[i]}${n}</button>`).join('');
}
/* mixer of the instrument layout: the strips' main controls standing up, for playing live. Every control can be linked to a MIDI controller.
   A link belongs to a place (instrument 1, 2, 3 ...), not to a sound, so the same fader works in every preset. Links are kept in the browser */
let links={},mLearn=false,sLearn=null,mSel=null,mClr=0;/* mLearn: the mixer is learning; sLearn: the strip that is learning; mSel: the control waiting for a move */
const mcName=l=>l.t=='n'?nn(l.n):'CC '+l.n;
const mc=(id,html,cls='',on=mLearn)=>{const l=links[id];return `<div class="mc ${cls}${mSel==id?' pick':''}" data-mid="${id}">${html}${on?`<span class="mb${l?'':' none'}">${l?mcName(l)+`<button data-unlink="${id}" aria-label="Remove this link" title="Remove this link${l.c?' (channel '+(l.c+1)+')':''}">✕</button>`:mSel==id?'MOVE IT':'LINK'}</span>`:''}</div>`};
function mixer(){
 const m=$('#mix');m.hidden=!mixOpen;$('#dim').hidden=!open&&!mixOpen;if(!mixOpen)return;const l=st.inst,so=l.some(c=>c.solo),n=Object.keys(links).length,no=host.state().mc!='ok',sx=m.querySelector('.mxs')?.scrollLeft||0;m.classList.toggle('learning',mLearn);
 m.innerHTML=`<div class="ph"><span class="t" id="mxtitle">MIXER</span><button class="learn${mLearn?' armed':''}" data-mlearn>● ${mLearn?'DONE':'MIDI LEARN'}</button>${mLearn&&n?`<button class="btn${mClr?' red':''}" data-mclear>${mClr?'REMOVE ALL?':'REMOVE ALL LINKS'}</button>`:''}<span class="mhint">${!mLearn?(n?pl(n,'control')+' linked to MIDI':''):no?'No MIDI controller is connected yet.':mSel?'Now move the knob, fader or button on your controller.':'Click a control here, then move the one on your controller.'}</span><span class="hist">${HIST}</span><button class="x" aria-label="Close">✕</button></div>
 <div class="mxs">${l.map((c,i)=>`<div class="mx${c.mute||so&&!c.solo?' off':''}"><div class="ident" data-hit="${i}" title="Click to play"><span class="led"></span><span class="no">${i+1}</span>${icons[c.i]}<div class="nm" title="${esc(c.n)}">${esc(c.n)}</div></div>
  ${['f1','f2','f3','pan'].map(k=>mc(i+'.'+k,ck(c,i,k))).join('')}${mc(i+'.fv',fader(c.fv,i),'mf')}
  <div class="row2">${['mute','solo'].map((k,j)=>mc(i+'.'+k,ms(c,i).split('</button>')[j]+'</button>','ms')).join('')}</div></div>`).join('')}
  <div class="mx mm"><div class="lbl">MASTER</div>${mc('m.fv',fader(master,'m'),'mf')}</div></div>`;
 m.querySelector('.mxs').scrollLeft=sx;if(now)histBtns();
}
const saveLinks=()=>store.put('misc',{key:'midi',data:links}).catch(()=>toast('This browser window could not store the MIDI links, so they will be gone after a reload.'));
/* a message from the controller: learn it, or move what it is linked to. True if it was used up */
const ONOFF=/\.(mute|solo|eqOn|edit)$/,btnT={};let mCommit;
function control(d){
 const s=d[0]&0xf0,c=d[0]&15,t=s==0xb0&&d[1]!=64&&d[1]<120?'c':s==0x90||s==0x80?'n':'';if(!t)return false;const v=s==0x80?0:d[2],n=d[1];
 const lrn=mLearn||sLearn!=null;
 if(lrn&&mSel){const b=ONOFF.test(mSel);if(t=='n'&&(!b||!v))return false;
  for(const k in links)if(links[k].t==t&&links[k].n==n&&links[k].c==c)delete links[k];
  links[mSel]={t,n,c};btnT[mSel]=v?performance.now():-1e9;mSel=null;saveLinks();mLearn?mixer():strips();return true}
 let used=false;for(const id in links){const l=links[id],[i,k]=id.split('.'),o=i=='m'?null:lay=='inst'?st.inst[i]:null;if(l.t!=t||l.n!=n||l.c!=c||i!='m'&&!o)continue;used=true;
  if(ONOFF.test(id)){/* most buttons send "on" when pressed and "off" when let go; others stay down and send "off" with their next press.
   An "off" soon after an "on" tells which kind it is (l.up), and that is remembered with the link */
   const T=performance.now(),on=v>0,at=btnT[id]??-1e9;if(on)btnT[id]=T;if(t=='c'&&!on&&!l.up&&T-at<(lrn?1500:350)){l.up=1;saveLinks();continue}
   if(lrn||!on&&(l.up||t=='n'))continue;if(k=='edit'){editBtn(+i);continue}o[k]=!o[k];strips();if(k=='eqOn'&&eqOpen)eqWin()}
  else{if(lrn)continue;const x=/pan|tune|tr/.test(k)&&v==64?.5:v/127;if(k=='tr'){const s=Math.round(x*24)/24;if(s==o.tr)continue;o.tr=s}else if(o)o[k]=x;else master=x;moved(i,k,x)}
  dirty();clearTimeout(mCommit);mCommit=setTimeout(commit,500)}
 return used}
/* show a new value without drawing everything again */
function moved(i,k,x){
 if(i!='m'&&lay!='inst')return;
 if(i=='m')mshow();if(k=='fv')$$(`.fader[data-f="${i}"]`).forEach(e=>{e.style.setProperty('--p',x);(e.closest('.hf')||e.closest('.fadersec').parentNode).querySelector('.db').textContent=dbOf(x)+' dB'});
 else{const c=st.inst[i];$$(`.knob[data-ch="${i}"][data-k="${k}"]`).forEach(e=>e.innerHTML=knob(c[k],K[k].c,K[k].l,kv[k](c[k]),ks(k),K[k].bip));if(k=='tr'){recolour($(`.hs[data-i="${i}"] .kb`),layerCl(c));if(open&&cur==i)voice()}}}
/* the EDIT button on a controller: one press opens the window, the next closes it */
function editBtn(i){if(!$('#sureq').hidden||!$('#ask').hidden)return;const shut=open&&cur==i;mixOpen=eqOpen=dynOpen=mapOpen=sfzOpen=sf2Open=armed=false;galFor=null;if(shut){open=false;all()}else openEdit(i)}
const openEdit=i=>{cur=i;open=true;armed=offMode=false;sLearn=mSel=null;playMode=true;heard.uid='';$('#list').scrollTop=0;all()};
/* while learning, a click picks a control instead of moving it */
for(const w of ['#mix','#strips'])for(const t of ['pointerdown','click','dblclick'])$(w).addEventListener(t,e=>{const m=e.target.closest('.learning .mc');if(!m)return;e.stopPropagation();if(t!='click')return e.preventDefault();
 const u=e.target.closest('[data-unlink]');if(u){delete links[u.dataset.unlink];saveLinks()}else mSel=mSel==m.dataset.mid?null:m.dataset.mid;mLearn?mixer():strips()},true);
const all=()=>{strips();voice();gallery();mapper();sfzWin();sf2Win();eqWin();dynWin();dirty()};

/* value dragging: up = more, shift = fine, double-click = reset */
const LIM={lv:[-24,6,.1,0],tn:[-24,24,.1,0],a:[1,127,.5,1],b:[1,127,.5,127],lo:[21,108,.25,21],hi:[21,108,.25,108],rt:[21,108,.25,60],from:[21,108,.25,21],to:[21,108,.25,108]};
const whole=p=>!['lv','tn'].includes(p);
function setP(o,p,v){const [lo,hi]=LIM[p];v=Math.max(lo,Math.min(hi,v));v=whole(p)?Math.round(v):Math.round(v*10)/10;
 const q={a:'b',lo:'hi',from:'to'}[p],r={b:'a',hi:'lo',to:'from'}[p];if(q)v=Math.min(v,o[q]);if(r)v=Math.max(v,o[r]);o[p]=v||0;return fmt[p](o[p])}
const track=(e,mv,done,el)=>{e.preventDefault();try{el?.setPointerCapture(e.pointerId)}catch{}const y=e.clientY,x=e.clientX,f=ev=>{const k=ev.shiftKey?.2:1;mv((y-ev.clientY)*k,(ev.clientX-x)*k,ev)},u=()=>{removeEventListener('pointermove',f);removeEventListener('pointerup',u);removeEventListener('pointercancel',u);done&&done()};addEventListener('pointermove',f);addEventListener('pointerup',u);addEventListener('pointercancel',u)};
const target=t=>t.dataset.s===''?ch():ch().slots[t.dataset.s];
$('.plugin').addEventListener('pointerdown',e=>{
 if(e.button)return;
 const kn=e.target.closest('.knob[data-ch]'),cap=e.target.closest('.fader'),mk=e.target.closest('.mk'),d=e.target.closest('.drag'),xn=e.target.closest('[data-x]'),pt=e.target.closest('[data-pt]');
 if(e.target.closest('[data-ring]')){const el=e.target.closest('[data-ring]'),c=ch(),v0=c.ring;track(e,dy=>{c.ring=Math.max(0,Math.min(1,v0+dy/150));el.innerHTML=ringKnob(c);document.querySelectorAll('#rrbox [data-rs]').forEach(x=>x.textContent=ringPart(c,+x.dataset.rs))},null,el);return}
 if(e.target.closest('[data-rk]')){const el=e.target.closest('[data-rk]'),c=ch(),b={rs:c.rs,slots:c.slots,from:c.from,to:c.to};track(e,dy=>{const R=b.rs+Math.round(dy/5);if(Math.max(-24,Math.min(24,R))==c.rs)return;shiftRoots(c,b,R);el.innerHTML=rkKnob(c);keys();slots();$$('#top [data-p]').forEach(x=>x.textContent=nn(c[x.dataset.p]))},()=>{if(c.rs!=b.rs){strips();voice()}},el);return}
 const hd=e.target.closest('[data-h]'),pk=lay=='inst'&&offMode&&e.target.closest('#kb [data-m]');
 if(xn){const id=xn.dataset.x,k=xk(id),v0=k.v;let mvd=false;track(e,dy=>{mvd||=Math.abs(dy)>3;if(k.next&&!mvd)return;k.set(Math.max(0,Math.min(1,v0+dy/(k.next?70:150))));if(id[0]=='e')eqDraw();else if(id[0]=='h'){xn.innerHTML=hcIn(id[3]);$('#hcbox').classList.remove('byp');$$('[data-hcon]').forEach(b=>b.classList.toggle('on',!!b.dataset.hcon))}else xn.innerHTML=xi(id)},()=>{if(k.next&&!mvd){k.next();xn.innerHTML=xi(id)}if(id[0]=='e')strips()},xn)}
 else if(pt){const b=ch().eq[pt.dataset.pt],r=$('#eq svg.g').getBoundingClientRect(),x0=ex(b.f),g0=b.g,k0=r.height/GY*(GY/2-8)/R;track(e,(dy,dx)=>{b.f=20*1000**(Math.max(0,Math.min(GX,x0+dx/r.width*GX))/GX);b.g=Math.max(-15,Math.min(15,Math.round((g0+dy/k0)*10)/10));eqDraw()},strips,pt)}
 else if(hd){const b=hd.parentNode,c=list()[b.dataset.lane],h=hd.dataset.h,r=b.parentNode.getBoundingClientRect(),kb=b.parentNode.nextElementSibling;track(e,(dy,dx,ev)=>{const m=keyAt((ev.clientX-r.left)/r.width*100);c[h]=h=='from'?Math.min(m,c.to):Math.max(m,c.from);b.style.cssText=lane(c);recolour(kb,layerCl(c))})}
 else if(pk){const c=ch(),on=c.off.has(+pk.dataset.m);let last=null;const hit=t=>{const k=t?.closest?.('#kb [data-m]');if(!k)return;const m=+k.dataset.m;for(const x of last==null?[m]:span(Math.min(last,m),Math.max(last,m)))on?c.off.delete(x):c.off.add(x);last=m;keys();foot()};hit(pk);track(e,(dy,dx,ev)=>hit(document.elementFromPoint(ev.clientX,ev.clientY)),voice)}
 else if(kn){const c=list()[kn.dataset.ch],k=kn.dataset.k,v0=c[k];kn.classList.add('turn');track(e,dy=>{c[k]=Math.max(0,Math.min(1,v0+dy/150));if(k=='tr'){c.tr=Math.round(c.tr*24)/24;recolour(kn.closest('.hs').querySelector('.kb'),layerCl(c))}kn.innerHTML=knob(c[k],K[k].c,K[k].l,kv[k](c[k]),ks(k),K[k].bip);if(mixOpen)moved(kn.dataset.ch,k,c[k])},()=>kn.classList.remove('turn'),kn)}
 else if(mk){const v0=master;track(e,dy=>{master=Math.max(0,Math.min(1,v0+dy/200));mshow()},null,mk)}
 else if(cap){const i=cap.dataset.f,hz=!!cap.closest('.hf'),r=cap.getBoundingClientRect(),in_=hz?22:24,len=(hz?r.width:r.height)-in_,box=cap.closest('.hf')||cap.closest('.fadersec').parentNode,db=box.querySelector('.db'),o=i=='m'?null:list()[i];
  const put=v=>{v=Math.max(0,Math.min(1,v));if(o)o.fv=v;else{master=v;mshow()}cap.style.setProperty('--p',v);db.textContent=dbOf(v)+' dB';if(mixOpen)moved(i,'fv',v)};
  const cur0=o?o.fv:master,at=hz?(e.clientX-r.left-in_/2)/len:(r.bottom-in_/2-e.clientY)/len,v0=Math.abs(at-cur0)*len<17?cur0:at;put(v0);track(e,(dy,dx)=>put(v0+(hz?dx:dy)/len),null,cap)}
 else if(d){const o=target(d),p=d.dataset.p,v0=Math.max(LIM[p][0],Math.min(LIM[p][1],o[p]));let moved=false;track(e,dy=>{moved=true;d.textContent=setP(o,p,v0+dy*LIM[p][2]);if(p=='from'||p=='to'){if(lay=='drum'&&ch().mode!='range'){ch().mode='range';$$('[data-mode]').forEach(b=>b.classList.toggle('on',!playMode&&b.dataset.mode=='range'))}keys()}},()=>{if(moved&&whole(p)){slots();keys()}})}
});
$('.plugin').addEventListener('dblclick',e=>{
 const kn=e.target.closest('.knob[data-ch]'),cap=e.target.closest('.fader'),d=e.target.closest('.drag');
 const xn=e.target.closest('[data-x]'),pt=e.target.closest('[data-pt]');
 if(e.target.closest('[data-ring]')){ch().ring=0;rrbox()}
 else if(e.target.closest('[data-rk]')){const c=ch();shiftRoots(c,{rs:c.rs,slots:c.slots,from:c.from,to:c.to},0);strips();voice()}
 else if(xn){const k=xk(xn.dataset.x);if(k.next)return;k.set(k.def);({e:eqDraw,f:drawFx,d:dynWin,h:hcBox})[xn.dataset.x[0]]();strips()}
 else if(pt){const i=pt.dataset.pt,b=ch().eq[i];b.g=0;b.f=BANDS[i][3];eqDraw();strips()}
 else if(kn){list()[kn.dataset.ch][kn.dataset.k]=K[kn.dataset.k].d;strips()}
 else if(e.target.closest('.mk')){master=.75;mshow()}
 else if(cap){if(cap.dataset.f=='m'){master=.75;drawMaster()}else{list()[cap.dataset.f].fv=.75;strips()}}
 else if(d){setP(target(d),d.dataset.p,LIM[d.dataset.p][3]);voice()}
});
/* moving a drum channel: it follows the pointer while the others make room; the list changes when it is let go */
function moveTo(i,j){const l=list(),c=ch(),[x]=l.splice(i,1);l.splice(j,0,x);cur=l.indexOf(c);strips()}
$('#strips').addEventListener('pointerdown',e=>{const g=e.target.closest('[data-grip]');if(!g||e.button)return;
 const box=$('#strips'),i=+g.dataset.grip,els=$$('#strips .strip'),me=els[i],w=me.offsetWidth+6,z=me.getBoundingClientRect().width/me.offsetWidth,s0=box.scrollLeft;let j=i,px=e.clientX,on=true;
 me.classList.add('moving');box.classList.add('sorting');
 const draw=()=>{const d=Math.max(-i*w,Math.min((els.length-1-i)*w,(px-e.clientX)/z+box.scrollLeft-s0));j=i+Math.round(d/w);me.style.transform=`translateX(${d}px)`;
  els.forEach((x,k)=>{if(k!=i)x.style.transform=k>i&&k<=j?`translateX(${-w}px)`:k<i&&k>=j?`translateX(${w}px)`:''})};
 /* near an edge the row scrolls along */
 const roll=()=>{if(!on)return;const r=box.getBoundingClientRect(),v=px<r.left+60?-9:px>r.right-60?9:0;if(v&&px!=e.clientX){box.scrollLeft+=v;draw()}requestAnimationFrame(roll)};roll();
 track(e,(dy,dx,ev)=>{px=ev.clientX;draw()},()=>{on=false;box.classList.remove('sorting');moveTo(i,j)},g)});
$('#strips').addEventListener('keydown',e=>{const g=e.target.closest('[data-grip]'),d={ArrowLeft:-1,ArrowRight:1}[e.key];if(!g||!d)return;e.preventDefault();const i=+g.dataset.grip,j=Math.max(0,Math.min(list().length-1,i+d));moveTo(i,j);$(`[data-grip="${j}"]`).focus()});
/* every window moves by its title bar. Part of its title always stays on screen, so the window can be grabbed again; a double-click puts it back */
const WINS='.pop,.gal,.map,.mix',NOGRAB='button,select,input,label,.combo,#pic',home=w=>{w.style.translate='';w._at=null};
document.addEventListener('pointerdown',e=>{const h=e.target.closest('.ph'),w=h?.closest(WINS);if(!w||e.button||e.target.closest(NOGRAB))return;
 const [x0,y0]=w._at||[0,0],z=w.getBoundingClientRect().width/w.offsetWidth,r=h.getBoundingClientRect(),t=h.querySelector('.t').getBoundingClientRect(),keep=Math.min(60*z,t.width),lo=[keep-t.right,4-r.top],hi=[innerWidth-keep-t.left,innerHeight-r.bottom-4],fit=(v,k)=>Math.max(Math.min(lo[k],0),Math.min(Math.max(hi[k],0),v))/z;
 document.documentElement.classList.add('moved');/* a window half off the edge must not make the page scroll */
 track(e,(dy,dx,ev)=>{w._at=[x0+fit(ev.clientX-e.clientX,0),y0+fit(ev.clientY-e.clientY,1)];w.style.translate=w._at.map(v=>v+'px').join(' ')},null,h)});
document.addEventListener('dblclick',e=>{const w=e.target.closest('.ph')?.closest(WINS);if(w&&!e.target.closest(NOGRAB))home(w)});
addEventListener('resize',()=>{$$(WINS).forEach(home);document.documentElement.classList.remove('moved')});
const close=()=>{if(!$('#sureq').hidden){$('#sureq').hidden=$('#dim2').hidden=true;return}if(!$('#ask').hidden){$('#ask').hidden=$('#dim2').hidden=true;return}if(mixOpen&&galFor===null){mixOpen=mLearn=false;mSel=null}else if(dynOpen)dynOpen=false;else if(eqOpen)eqOpen=false;else if(sfzOpen)sfzOpen=false;else if(sf2Open)sf2Open=false;else if(mapOpen)mapOpen=false;else if(galFor!==null)galFor=null;else if(!open&&sLearn!=null)sLearn=mSel=null;else{open=false;armed=false}all()};
$('.plugin').addEventListener('keydown',e=>{const mk=e.target.closest?.('.mk'),f=mk||e.target.closest?.('.fader'),d={ArrowUp:1,ArrowRight:1,ArrowDown:-1,ArrowLeft:-1}[e.key];if(!f||!d)return;e.preventDefault();const i=f.dataset.f,step=d*(e.shiftKey?.1:.01),c01=v=>Math.max(0,Math.min(1,v+step));if(mk){master=c01(master);mshow();return}if(i=='m'){master=c01(master);drawMaster()}else{list()[i].fv=c01(list()[i].fv);strips()}$(`${f.closest('#mix')?'#mix ':''}.fader[data-f="${i}"]`)?.focus()});
document.addEventListener('keydown',e=>{if(e.key=='Escape'&&(open||sLearn!=null||mixOpen||eqOpen||dynOpen||mapOpen||sfzOpen||sf2Open||galFor!==null||!$('#ask').hidden||!$('#sureq').hidden))close()});
$('.plugin').addEventListener('click',e=>{
 const g=s=>e.target.closest(s);let t;
 if(t=g('[data-lay]')){if(lay!=t.dataset.lay){lay=t.dataset.lay;cur=0;armed=offMode=open=mixOpen=mLearn=false;sLearn=mSel=galFor=null;$('#strips').scrollLeft=0;all()}}
 else if(g('#mixbtn')){mixOpen=!mixOpen;mLearn=false;if(sLearn!=null){sLearn=null;strips()}mSel=null;mixer()}
 else if(t=g('[data-slearn]')){const i=+t.dataset.slearn;sLearn=sLearn===i?null:i;mSel=null;cur=i;if(sLearn!=null)host.wake();strips();$(`[data-slearn="${i}"]`).focus({preventScroll:true})}
 else if(g('[data-mlearn]')){mLearn=!mLearn;mSel=null;mixer()}
 else if(g('[data-mclear]')){clearTimeout(mClr);if(mClr){mClr=0;links={};mSel=null;saveLinks()}else mClr=setTimeout(()=>{mClr=0;mixer()},3000);mixer()}
 else if(g('#reset')){$('#sureq').hidden=$('#dim2').hidden=false;$('#sureno').focus()}
 else if(g('#sureno'))close();
 else if(g('#sureyes')){$('#sureq').hidden=$('#dim2').hidden=true;mixOpen=mLearn=false;sLearn=mSel=null;mapOpen=sfzOpen=sf2Open=open=eqOpen=dynOpen=false;commit();st=fresh();fx=newFx();drawFx();cur=0;master=.75;drawMaster();all();commit();toast('Everything was reset.','UNDO',()=>step(past,next))}
 else if(t=g('[data-rr]')){ch().rr=!!t.dataset.rr;voice()}
 else if(t=g('[data-rrn]')){ch().rrn=+t.dataset.rrn;voice()}
 else if(t=g('[data-eq]')){cur=+t.dataset.eq;eqOpen=true;all()}
 else if(t=g('[data-dyn]')){cur=+t.dataset.dyn;dynOpen=true;all()}
 else if(t=g('[data-hcon]')){ch().hc.on=!!t.dataset.hcon;hcBox()}
 else if(t=g('[data-dynon]')){ch().dyn.on=!!t.dataset.dynon;all()}
 else if(t=g('[data-eq]')){cur=+t.dataset.eq;eqOpen=true;all()}
 else if(t=g('[data-eqsw]')){const c=list()[t.dataset.eqsw];c.eqOn=!c.eqOn;cur=+t.dataset.eqsw;strips()}
 else if(t=g('[data-eqon]')){ch().eqOn=!!t.dataset.eqon;all()}
 else if(g('#eqflat')){ch().eq=flat();all()}
 else if(t=g('[data-sync]')){const x=fx[t.dataset.sync];x.sync=!x.sync;drawFx()}
 else if(t=g('[data-voice]')){openEdit(+t.dataset.voice)}
 else if(t=g('[data-ms]')){const c=list()[t.dataset.c];c[t.dataset.ms]=!c[t.dataset.ms];strips()}
 else if(t=g('[data-pic]')){cur=+t.dataset.pic;galFor=cur;all()}
 else if(g('#pic')){galFor=cur;gallery()}
 else if(g('#addbar')){let n=list().length+1;while(list().some(c=>c.n=='INSTRUMENT '+n))n++;list().push(NEW(n));cur=list().length-1;all();$('#strips').scrollTop=99999}
 else if(t=g('[data-rm]')){const c=list()[t.dataset.rm];clearTimeout(sureT);if(sure!==c){sure=c;sureT=setTimeout(()=>{sure=null;strips()},3000);strips();return}sure=sLearn=mSel=null;list().splice(t.dataset.rm,1);cur=Math.max(0,Math.min(cur-(t.dataset.rm<cur?1:0),list().length-1));all()}
 else if(g('#add')){galFor=-1;gallery()}
 else if(t=g('[data-g]')){
  if(galFor<0){const same=list().filter(c=>c.i==t.dataset.g).length;
   list().push(C(t.dataset.n+(same?' '+(same+1):''),t.dataset.g,.75,.5,0,0,.5,lay=='drum'?D([],'None',[]):I('A0','C8',0,.16,true,[])));cur=list().length-1}
  else Object.assign(list()[galFor],{i:t.dataset.g,n:t.dataset.n});
  const added=galFor<0;galFor=null;all();if(added){$('#strips').scrollLeft=9999;$('#strips').scrollTop=9999}}
 else if(g('.x')||g('#dim')||g('#dim2'))close();
 else if(g('#folder')){mapOpen=true;mp.src='own';mapper()}
 else if(g('#sfzopen')){sfzOpen=true;sfzWin()}
 else if(g('#scancel')){sfzOpen=false;all()}
 else if(g('#sf2open')){sf2Open=true;sf2Win()}
 else if(g('#f2cancel')){sf2Open=false;all()}
 else if(g('#f2load'))applySf2();
 else if(g('#picksf2')){const f=$('#sf2file');f.value='';f.click()}
 else if(t=g('[data-f2]'))sf2Pick(+t.dataset.f2);
 else if(g('#sload'))applySfz();
 else if(t=g('#picksfz')||g('#picksdir')){const f=$(t.id=='picksfz'?'#sfzfile':'#sfzdir');f.value='';f.click()}
 else if(g('#addslot')){if(ch().slots.length<ROWS)ch().slots.push(null);voice();$('#list').scrollTop=99999}
 else if(t=g('[data-del]')){const c=ch();lay=='drum'?c.slots[t.dataset.del]=null:c.slots.splice(t.dataset.del,1);if(!c.slots.length)c.slots.push(null);if(!c.slots.some(Boolean)){c.src='';c.rs=0;delete c.sfz}if(c.sfz?.on)c.sfz={...c.sfz,on:c.slots.flatMap((y,i)=>c.sfz.md[y?.mi]?.oc?[i]:[])};heard.uid='';voice()}
 else if(t=g('[data-oct]')){const m=+t.dataset.oct,c=ch(),r=span(m,m==21?23:m+11),all0=r.every(x=>c.off.has(x));r.forEach(x=>all0?c.off.delete(x):c.off.add(x));voice()}
 else if(g('#allon')){ch().off.clear();voice()}
 else if(t=g('[data-off]')){playMode=t.dataset.off=='play';offMode=t.dataset.off=='1';rangeEnd=0;voice()}
 else if(g('#mcancel')){mapOpen=false;mapper()}
 else if(g('#mload'))applyMap();
 else if(t=g('[data-mp]')){const k=t.dataset.mp;mp[k]=k=='mc'?+t.dataset.v:t.dataset.v;mapper()}
 else if(t=g('[data-st]')){const k=t.dataset.st,d=t.dataset.d;mp[k]=Math.max(0,Math.min(12,mp[k]+ +d));mapper();$(`[data-st="${k}"][data-d="${d}"]`).focus()}
 else if(g('#fit')){const s=plan().step;mp.up=Math.min(12,Math.floor((s-1)/2));mp.down=Math.min(12,s-1-mp.up);mapper()}
 else if(t=g('#pickdir')||g('#pickmulti')){const f=$(t.id=='pickdir'?'#dir':'#multi');f.value='';f.click()}
 else if(g('#learn')){armed=!armed;rangeEnd=0;voice()}
 else if(g('#clear')){const c=ch();c.keys.clear();c.mode='single';c.from=21;c.to=108;voice()}
 else if(t=g('[data-mode]')){ch().mode=t.dataset.mode;playMode=false;rangeEnd=0;voice()}
 else if(t=g('[data-poly]')){ch().poly=!!t.dataset.poly;voice()}
 else if(t=g('#kb [data-m]')){if(lay=='inst'&&offMode||playMode&&!armed)return;const m=+t.dataset.m,c=ch();
  if(c.mode=='single')c.keys.has(m)?c.keys.delete(m):c.keys.add(m);
  else if(!rangeEnd){c.from=c.to=m;rangeEnd=1}else{const a=c.from;c.from=Math.min(a,m);c.to=Math.max(a,m);rangeEnd=0;armed=false}
  voice();preview(m)}
 else if(t=g('[data-load]')){$('#file').dataset.s=t.dataset.load;$('#file').value='';$('#file').click()}
 else if(t=g('[data-play]')){if(!e.detail){listen(+t.dataset.play);heardT=setTimeout(unlisten,1000)}}
 else if(headClick(g));
 else if((t=g('.strip')||g('.hs'))&&!g('.knob')&&!g('.fader')&&cur!=t.dataset.i){cur=+t.dataset.i;strips()}
});
/* files from the pickers or dropped on the window */
const AUD=/\.(wav|aiff?|aifc|flac|mp3|ogg|m4a)$/i, audio=l=>[...l].filter(f=>AUD.test(f.name)&&!f.name.startsWith('.'));
function toMapper(f,name){mp.files=f;mp.name=name||(f[0]?.webkitRelativePath||'').split('/')[0]||'Your files';mp.src='own';mapOpen=true;mapper()}
async function addFiles(c,files,at){
 files=audio(files);if(!files.length){toast('No audio files there. WAV, AIFF, FLAC, MP3 and OGG work.');return}
 if(c.mode=='range'&&lay=='inst'&&files.length>1){toMapper(files);return}
 const cu=c.uid,dr=lay=='drum',jobs=files.sort((a,b)=>a.name.localeCompare(b.name,'en',{numeric:true})).map(file=>({f:file.name,file})),room=dr?c.slots.filter((s,i)=>!s||i===at).length:1;
 const use=jobs.slice(0,Math.max(room,at!=null?1:0));if(!use.length){toast('All 8 slots are full. Delete one first.');return}
 if(!await loadAll(use))return;c=[...st.drum,...st.inst].find(x=>x.uid==cu);if(!c)return;
 const good=use.filter(j=>j.id),empty=!c.slots.some(Boolean),was=at!=null?c.slots[at]:null,put=[];
 good.forEach((j,k)=>{let i=k==0&&at!=null?at:c.slots.findIndex(s=>!s);if(i<0){if(dr)return;i=c.slots.length}
  if(k==0&&was)c.slots[i]={...was,f:j.f,id:j.id};
  else{const n=readName(j.f);put.push(c.slots[i]=slot(j.f,1,127,dr?{v:n.v}:{lo:c.from,hi:c.to,rt:n.rt?n.rt+c.rs:60}))
   ;c.slots[i].id=j.id}});
 /* soft and hard in the names become velocity layers */
 if(dr&&empty){const vs=[...new Set(put.map(s=>s.v))].sort((a,b)=>a-b);if(vs.length>1)put.forEach(s=>{const i=vs.indexOf(s.v);s.a=Math.floor(i*127/vs.length)+1;s.b=Math.floor((i+1)*127/vs.length)})}
 put.forEach(s=>delete s.v);
 if(jobs.length>use.length)toast(`${use.length} loaded. A drum holds 8 samples, so ${jobs.length-use.length} were left out.`);
 all();commit();
}
$('#file').addEventListener('change',e=>{const f=[...e.target.files];if(f.length)addFiles(ch(),f,+e.target.dataset.s)});
async function setSfz(f,files){Object.assign(sf,{name:f.name,raw:await f.text(),have:files?sfzIndex(files):null});if(!sf.have)sf.dir='';sf.txt=await sfzJoin(sf.raw);sfzWin()}
$('#sf2file').addEventListener('change',e=>{const f=e.target.files[0];if(f)setSf2(f)});
$('#sf2').addEventListener('input',e=>{if(e.target.id=='f2find'){s2.find=e.target.value;sf2List()}});
$('#sf2').addEventListener('dblclick',e=>{if(e.target.closest('[data-f2]'))applySf2()});
$('#sfzfile').addEventListener('change',e=>{const f=e.target.files[0];if(f)setSfz(f)});
$('#sfzdir').addEventListener('change',async e=>{const f=[...e.target.files];if(!f.length)return;sf.have=sfzIndex(f);sf.dir=(f[0].webkitRelativePath||'').split('/')[0];if(sf.raw)sf.txt=await sfzJoin(sf.raw);sfzWin()});
for(const id of ['#dir','#multi'])$(id).addEventListener('change',e=>{if(e.target.files.length)toMapper(audio(e.target.files))});
/* drag and drop: files or a whole folder, onto a strip or an open window */
const walk=async(en,p='')=>{if(en.isFile)return new Promise(r=>en.file(f=>{try{Object.defineProperty(f,'path',{value:p+f.name})}catch{}r([f])},()=>r([])));const rd=en.createReader(),o=[];for(;;){const l=await new Promise(r=>rd.readEntries(r,()=>r([])));if(!l.length)break;for(const x of l)o.push(...await walk(x,p+en.name+'/'))}return o};
const dropAt=e=>{if(open||mapOpen||sfzOpen||sf2Open)return cur;const s=e.target.closest?.('#strips [data-i]');return s?+s.dataset.i:null};
document.addEventListener('dragover',e=>{e.preventDefault();const i=dropAt(e);$$('.drop').forEach(x=>x.classList.remove('drop'));if(i!=null&&!open)$(`#strips [data-i="${i}"]`)?.classList.add('drop')});
document.addEventListener('dragleave',e=>{if(!e.relatedTarget)$$('.drop').forEach(x=>x.classList.remove('drop'))});
document.addEventListener('drop',async e=>{e.preventDefault();$$('.drop').forEach(x=>x.classList.remove('drop'));
 let i=dropAt(e);if(i==null){if(lay=='inst'&&list().length==1)i=0;else{toast(lay=='drum'?'Drop samples onto a drum.':'Drop samples onto an instrument.');return}}
 const en=[...e.dataTransfer.items].map(x=>x.webkitGetAsEntry?.()).filter(Boolean),raw=[...e.dataTransfer.files],f=en.length?(await Promise.all(en.map(x=>walk(x)))).flat():raw;
 cur=i;const z=f.find(x=>/\.sfz$/i.test(x.name));
 if(z&&lay=='inst'){sfzOpen=true;sf.dir=en[0]?.isDirectory?en[0].name:'';await setSfz(z,f.length>1?f:null);all();return}
 const z2=f.find(x=>/\.sf[23]$/i.test(x.name));if(z2&&lay=='inst'){all();setSf2(z2);return}if(z2){toast('SoundFont files open in the instrument layout.');return}
 if(lay=='inst'&&en[0]?.isDirectory){all();toMapper(audio(f),en[0].name);return}
 all();addFiles(ch(),f)});
$('.plugin').addEventListener('change',e=>{if(e.target.id=='picker'){cur=+e.target.value;$('#list').scrollTop=0;armed=false;rangeEnd=0;all()}if(e.target.dataset.note){const [n,i]=e.target.dataset.note.split('.');fx[n].p.sdelay[i]=+e.target.value;drawFx()}if(e.target.dataset.fxt){fx[e.target.dataset.fxt].t=e.target.value;drawFx()}if(e.target.dataset.rrl!=null){ch().rrl=+e.target.value;rrbox()}if(e.target.id=='choke')ch().choke=e.target.value;if(e.target.dataset.mch!=null)list()[e.target.dataset.mch].mch=+e.target.value;if(e.target.dataset.out!=null)list()[e.target.dataset.out].out=e.target.value;dirty()});
function drawMaster(){$('#master').innerHTML=`<div class="lbl">MASTER · OUT 1-2</div><div class="mk" tabindex="0" role="slider" aria-label="Master volume" aria-valuemin="0" aria-valuemax="100" title="Drag up or down, double-click for 0 dB"><div class="mring" data-lv="m" aria-hidden="true"><i class="off"></i><i class="on"></i></div><div class="mkb"></div></div><div class="db"></div>`;mshow();mixer()}
/* undo and redo: one step per finished click or drag */
const ser=()=>JSON.stringify({st,fx,master},(k,v)=>k=='rrl'?undefined:v instanceof Set?[...v].sort((a,b)=>a-b):v);
const shot=()=>({s:structuredClone({st,fx,master}),key:ser(),lay,cur});
past=[];next=[];
const histBtns=()=>$$('[data-hist]').forEach(b=>b.disabled=!(b.dataset.hist=='undo'?past:next).length);
function commit(){
 if(ser()!==now.key){past.push({...now,lay,cur});if(past.length>100)past.shift();next=[];now=shot();dirty();autosave()}
 else now.lay=lay,now.cur=cur;
 histBtns();kitMenu();
}
function step(from,to){
 commit();const h=from.pop();if(!h)return;
 to.push({...now,lay:h.lay,cur:h.cur});({st,fx,master}=structuredClone(h.s));
 if(lay!=h.lay){lay=h.lay;open=eqOpen=dynOpen=mixOpen=mLearn=false;$('#dim2').hidden=true}
 cur=Math.max(0,Math.min(h.cur,list().length-1));sure=sLearn=mSel=null;
 drawFx();drawMaster();all();now=shot();histBtns();ensure();autosave();
}
for(const t of ['pointerup','click','change','dblclick','keyup'])document.addEventListener(t,()=>setTimeout(commit,0));
/* Tab shows the focus frame, the mouse hides it. A menu used with the mouse lets go afterwards, so the letter keys play again */
const tabbing=on=>document.documentElement.classList.toggle('tabbing',on);document.addEventListener('keydown',e=>{if(e.key=='Tab')tabbing(true)},true);document.addEventListener('pointerdown',()=>tabbing(false),true);
document.addEventListener('change',e=>{if(e.target.tagName=='SELECT'&&!document.documentElement.classList.contains('tabbing'))e.target.blur()});
document.addEventListener('click',e=>{const b=e.target.closest('[data-hist]');if(b)b.dataset.hist=='undo'?step(past,next):step(next,past)});
document.addEventListener('keydown',e=>{if((e.metaKey||e.ctrlKey)&&e.key.toLowerCase()=='z'&&!(e.target.tagName=='INPUT')){e.preventDefault();e.shiftKey?step(next,past):step(past,next)}});
/* kits and presets */
let kits=[],kitSure=0;const packed=(k,v)=>v instanceof Set?{$set:[...v]}:v,unpack=(k,v)=>v&&v.$set?new Set(v.$set):v,keep=o=>JSON.stringify(o,packed),back=t=>JSON.parse(t,(k,v)=>{v=unpack(k,v);if(v&&v.uid&&v.eq){v.dyn??=newDyn();v.hc??=newHc();v.mch??=0;v.tr??=.5;v.f3??=0;v.rs??=0;if(!v.rk){v.rk=1;v.ring=Math.min(1,(v.ring||0)/RING)}}if(v&&v.t&&v.p&&v.p.room)oldFx(v);if(v&&Array.isArray(v.fx)&&v.fx[0]?.p)while(v.fx.length<3)v.fx.push(newFx1('mod'));const ep=v&&typeof v.id=='string'&&v.id.match(/^b:ep\.(.)\.(\d+)$/);if(ep)v.f=epName(+ep[2],ep[1]);return v});
const strips0={drum:'Electronic Kit (built-in)',inst:'E-piano (built-in)'};
/* once the strips differ from the chosen kit, the menu says so, and the kit itself (built-in ones too) can be picked again */
const plain=l=>JSON.stringify(l,(k,v)=>['uid','rrl','mute','solo'].includes(k)?undefined:v instanceof Set?[...v].sort((a,b)=>a-b):v&&v.uid?Object.fromEntries(Object.entries(v).sort((a,b)=>a[0]<b[0]?-1:1)):v),bases=new Map();
function changed(){const n=st.kn[lay],k=lay+'|'+n;if(!bases.has(k)){const x=n&&kits.find(q=>q.key==k);bases.set(k,plain(x?back(x.data).strips:lay=='drum'&&!n?electro():fresh()[lay]))}return plain(list())!=bases.get(k)}
let menuHtml='';
const own=n=>n&&n!=STD_KIT;
function kitMenu(){const s=$('#kit'),n=st.kn[lay],ch=changed(),h=(ch?`<option value="*">${own(n)?esc(n)+' (changed)':lay=='drum'?'Unsaved kit':'Unsaved preset'}</option>`:'')+(lay=='drum'?`<option value="${STD_KIT}">Standard Kit (empty)</option>`:'')+`<option value="">${strips0[lay]}</option>`+kits.filter(k=>k.lay==lay).map(k=>k.name).sort((a,b)=>a.localeCompare(b)).map(k=>`<option value="=${esc(k)}">${esc(k)}</option>`).join('');
 if(h!=menuHtml)s.innerHTML=menuHtml=h;const val=ch?'*':own(n)?'='+n:n;if(s.value!=val)s.value=val;$('#kdel').disabled=!own(n);$('#kdel').textContent=kitSure?'DELETE?':'DELETE';$('#kdel').classList.toggle('red',!!kitSure)}
async function saveKit(name){
 const k={key:lay+'|'+name,lay,name,data:keep({strips:list(),fx,master})};
 try{await Promise.all(saving);await store.put('kits',k)}catch(e){toast('Could not save: this browser window has no storage left or does not allow it.');return}
 bases.delete(k.key);kits=kits.filter(x=>x.key!=k.key).concat(k);st.kn[lay]=name;kitMenu();commit();toast(`Saved "${name}".`)}
function loadKit(name){
 const k=kits.find(x=>x.lay==lay&&x.name==name);
 if(k){const d=back(k.data);st[lay]=d.strips;fx=d.fx;master=d.master}else{const f=fresh();st[lay]=lay=='drum'&&name!=STD_KIT?electro():f[lay];fx=newFx();master=.75}
 st.kn[lay]=k||name==STD_KIT?name:'';cur=0;host.send({t:'panic'});drawFx();drawMaster();all();commit();gc();ensure()}
$('#kit').addEventListener('change',e=>{const v=e.target.value;if(v!='*')loadKit(v[0]=='='?v.slice(1):v);e.target.blur()});
const ask=()=>{$('#atitle').textContent=lay=='drum'?'SAVE KIT AS':'SAVE PRESET AS';$('#ask').hidden=$('#dim2').hidden=false;$('#ask .btn').textContent='SAVE';$('#askname').value=own(st.kn[lay])?st.kn[lay]:'';$('#askname').focus();$('#askname').select()};
$('#ask').addEventListener('submit',e=>{e.preventDefault();const n=$('#askname').value.trim(),b=$('#ask .btn');if(!n)return;if(n!=st.kn[lay]&&kits.some(k=>k.lay==lay&&k.name==n)&&b.textContent=='SAVE'){b.textContent='REPLACE?';return}$('#ask').hidden=$('#dim2').hidden=true;saveKit(n)});
$('#askname').addEventListener('input',()=>$('#ask .btn').textContent='SAVE');
$('#gname input').addEventListener('input',e=>{if(galFor>=0){list()[galFor].n=e.target.value.toUpperCase()||'NO NAME';strips();if(open)voice()}});
$('#gname input').addEventListener('keydown',e=>{if(e.key=='Enter')close()});
function headClick(g){
 if(g('#ksave')){own(st.kn[lay])?saveKit(st.kn[lay]):ask();return 1}
 if(g('#ksaveas')){ask();return 1}
 if(g('#kdel')){const n=st.kn[lay];if(!own(n))return 1;clearTimeout(kitSure);if(!kitSure){kitSure=setTimeout(()=>{kitSure=0;kitMenu()},3000);kitMenu();return 1}
  kitSure=0;const k=kits.find(x=>x.lay==lay&&x.name==n);store.del('kits',k.key).catch(()=>{});bases.delete(k.key);kits=kits.filter(x=>x!=k);st.kn[lay]='';kitMenu();commit();
  toast(`Deleted "${n}". It is still on screen until you load another.`,'UNDO',()=>{store.put('kits',k).catch(()=>{});kits.push(k);st.kn[k.lay]=n;kitMenu();commit()});return 1}
 return 0}

/* playing: pictures and keys on the strips, computer keys, MIDI */
let octave=60,velo=100;
function player(){
 const p=$('#player'),inst=lay=='inst';if(!p.children.length)p.innerHTML=`<button class="st" id="ssnd"></button><button class="st" id="smidi"></button><span class="st" id="smem"></span><span class="spacer"></span><span id="hint"></span><span class="spacer"></span><span class="lbl">TEMPO</span><span class="num drag" id="bpm" title="Drag up or down"></span><button class="btn" id="tap">TAP</button><span class="lbl">VELOCITY</span><span class="num drag" id="velo" title="How hard pictures and computer keys play. Drag up or down. On the keys on screen, lower down is louder."></span>`;
 hint();$('#bpm').textContent=st.bpm;$('#velo').textContent=velo;status();
}
const held=new Map(),light=(n,on,ch)=>$$(`#strips .kb [data-m="${n}"]${open?`,#kb [data-m="${n}"]`:''}`).forEach(e=>{const h=e.closest('.hs'),c=h?list()[h.dataset.i]:list()[cur];e.classList.toggle('dn',on&&(!c||((!ch||!c.mch||c.mch==ch)&&(lay=='drum'&&c.mode=='single'?c.keys.has(n):n>=c.from&&n<=c.to&&!c.off.has(n)))))});
const noteOn=(n,v,only,ch)=>{host.send({t:'on',lay,n,v,only,ch});light(n,true,ch)},noteOff=(n,only,ch)=>{host.send({t:'off',lay,n,only,ch});light(n,false,ch)};
const preview=m=>{const c=ch();if(lay=='drum')host.send({t:'hit',id:c.uid,v:velo});else{noteOn(m,velo,c.uid);setTimeout(()=>noteOff(m,c.uid),500)}};
function learn(n){const c=ch();
 if(c.mode=='single'){c.keys.add(n);armed=false}else if(!rangeEnd){c.from=c.to=n;rangeEnd=1}else{const a=c.from;c.from=Math.min(a,n);c.to=Math.max(a,n);rangeEnd=0;armed=false}
 voice();commit()}
function midi(d){if(control(d))return;const s=d[0]&0xf0,c=(d[0]&15)+1;if(s==0x90&&d[2]){host.wake();if(armed&&open)learn(d[1]);noteOn(d[1],d[2],undefined,c)}else if(s==0x80||s==0x90)noteOff(d[1],undefined,c);
 else if(s==0xb0&&d[1]<120){host.send({t:'cc',n:d[1],v:d[2],ch:c});if(d[1]==64)host.send({t:'sus',on:d[2]>=64,ch:c})}else if(s==0xd0)host.send({t:'aft',v:d[1],ch:c});else if(s==0xa0)host.send({t:'aft',n:d[1],v:d[2],ch:c});else if(s==0xb0&&(d[1]==120||d[1]==123))host.send({t:'panic',ch:c});
 else if(s==0xe0)host.send({t:'bend',ch:c,x:((d[2]<<7|d[1])-8192)/8192*2})}
const release=k=>{const h=held.get(k);if(h){held.delete(k);noteOff(...h)}},releaseAll=()=>[...held.keys()].forEach(release);
$('.scroll').addEventListener('pointerdown',e=>{if(e.button)return;
 const pad=e.target.closest('[data-hit]'),k=e.target.closest('.hs .kb [data-m]');
 if(pad&&!e.target.closest('.pen')){host.wake();const c=list()[pad.dataset.hit];
  if(lay=='drum')host.send({t:'hit',id:c.uid,v:velo});
  else{/* an instrument plays middle C, or the nearest key it has */
   const kc=layerCl(c),on=span(c.from,c.to).filter(m=>kc(m)==' on'),ok=on.length?on:span(c.from,c.to).filter(m=>!c.off.has(m)),m=ok.sort((a,b)=>Math.abs(a-60)-Math.abs(b-60))[0];if(m!=null){const id='p'+e.pointerId,up=()=>{release(id);removeEventListener('pointerup',up);removeEventListener('pointercancel',up)};held.set(id,[m,c.uid]);noteOn(m,velo,c.uid);addEventListener('pointerup',up);addEventListener('pointercancel',up)}}
  return}
 if(e.target.id=='bpm'){const v0=st.bpm;track(e,dy=>{st.bpm=Math.round(Math.max(40,Math.min(240,v0+dy*.4)));e.target.textContent=st.bpm},commit);return}
 if(e.target.id=='velo'){const v0=velo;track(e,dy=>{velo=Math.round(Math.max(1,Math.min(127,v0+dy*.5)));e.target.textContent=velo});return}
 if(k)glide(e,k,list()[k.closest('.hs').dataset.i])});
/* playing keys with the mouse, sliding from one to the next. Near the top of a key is soft, near the bottom loud */
const velAt=(y,k)=>{const r=k.getBoundingClientRect();return Math.max(12,Math.min(127,Math.round(12+115*((y-r.top)/r.height-.06)/.82)))};
function glide(e,k,c){host.wake();const box=k.closest('.kb'),id='p'+e.pointerId;
 const go=(t,y)=>{const x=t?.closest?.('[data-m]');if(!x||x.closest('.kb')!=box)return;const n=+x.dataset.m,o=held.get(id);if(o&&o[0]==n)return;release(id);held.set(id,[n,c.uid]);noteOn(n,velAt(y,x),c.uid)};
 go(k,e.clientY);track(e,(a,b,ev)=>go(document.elementFromPoint(ev.clientX,ev.clientY),ev.clientY),()=>release(id))}
$('#pop').addEventListener('pointerdown',e=>{const k=e.target.closest('#kb [data-m]');if(k&&!e.button&&playMode&&!armed)glide(e,k,ch())});
/* LISTEN sounds while the button is held; from the keyboard, for a second */
let heardT;const listen=i=>{const c=ch(),s=c.slots[i];clearTimeout(heardT);if(!s)return;host.wake();host.send({t:'slot',id:c.uid,i,v:Math.round((s.a+s.b)/2)})},unlisten=()=>host.send({t:'slotoff'});
$('#pop').addEventListener('pointerdown',e=>{const b=e.target.closest('[data-play]');if(!b||e.button)return;listen(+b.dataset.play);const u=()=>{for(const t of ['pointerup','pointercancel','blur'])removeEventListener(t,u);unlisten()};for(const t of ['pointerup','pointercancel','blur'])addEventListener(t,u)});
let taps=[];
$('#player').addEventListener('click',e=>{const g=s=>e.target.closest(s);
 if(g('#tap')){const t=performance.now();taps=taps.filter(x=>t-x<2500&&t-(taps.at(-1)||0)<1500).slice(-5).concat(t);if(taps.length>1){st.bpm=Math.round(Math.max(40,Math.min(240,60000*(taps.length-1)/(t-taps[0]))));$('#bpm').textContent=st.bpm;commit()}}
 else if(g('#ssnd'))host.wake();else if(g('#smidi'))host.midi(true)});
document.addEventListener('keydown',e=>{if(e.metaKey||e.ctrlKey||e.altKey||e.repeat||/INPUT|SELECT|TEXTAREA/.test(e.target.tagName))return;const k=e.key.toUpperCase();
 if(lay=='drum'){const i=DK.indexOf(k);if(i>=0&&list()[i]){host.wake();host.send({t:'hit',id:list()[i].uid,v:velo})}return}
 if(k=='Z'||k=='X'){releaseAll();octave=Math.max(24,Math.min(84,octave+(k=='X'?12:-12)));player();return}
 const i=IK.indexOf(k);if(i>=0){host.wake();held.set('k'+k,[octave+i]);noteOn(octave+i,velo)}});
document.addEventListener('keyup',e=>release('k'+e.key.toUpperCase()));
addEventListener('blur',releaseAll);

/* levels, lights and status from the engine */
host.onreport=r=>{const l=list();
 $$(lay=='inst'?'#strips .meter,#mix .meter:not([data-lv="m"])':'#strips .meter').forEach(m=>{const v=lit(r.m[l[m.dataset.lv]?.uid]||0);if(m._v!==v){m._v=v;m.style.setProperty('--m',v)}});
 const v=lit(r.k);$$('[data-lv="m"]').forEach(mm=>{if(mm._v!==v){mm._v=v;mm.style.setProperty('--m',v)}});
 for(const [id,li,k,zs,n,v] of r.h){const i=l.findIndex(c=>c.uid==id);if(i<0)continue;if(open&&i==cur){if(zs)showHeard(l[i],zs,n,v);else if(lay=='drum'&&li>=0)drumHeard(l[i],li,k)}const on=(e,c)=>{if(!e)return;e.classList.add(c);clearTimeout(e._t);e._t=setTimeout(()=>e.classList.remove(c),150)};
  on($(`#strips [data-i="${i}"] .led`),'flash');on($(`#strips [data-hit="${i}"]`),'flash');if(mixOpen){on($(`#mix [data-hit="${i}"]`),'flash');on($(`#mix [data-hit="${i}"] .led`),'flash')}if(open&&i==cur&&li==ch().rrl)on($(`#rrbox [data-hk="${k}"]`),'now')}};
function status(){const a=$('#ssnd'),b=$('#smidi'),m=$('#smem');if(!a)return;const h=host.state();
 a.textContent=h.snd;a.className='st '+h.sc;b.textContent=h.midi;b.className='st '+h.mc;b.title=h.mt||'';const mb=[...meta.values()].reduce((s,x)=>s+x.bytes,0)/1048576;m.textContent=`Samples in memory: ${mb<10?mb.toFixed(1):Math.round(mb)} MB`}
let toastT;function toast(t,act,fn){const e=$('#toast');clearTimeout(toastT);e.hidden=!t;if(!t)return;e.textContent=t;if(act){const b=document.createElement('button');b.className='btn';b.textContent=act;b.onclick=()=>{e.hidden=true;fn()};e.append(b)}toastT=setTimeout(()=>e.hidden=true,act?9000:5000)}

/* what is on screen -> what the engine plays; sent once per frame, only what changed */
let isDirty=true;const sent=new Map(),dirty=()=>isDirty=true,fdb=v=>v<=.005?0:10**((v>=.75?(v-.75)*24:v>=.25?(v-.75)*48:-24-(.25-v)*144)/20);
const DIVB=[.125,1/6,.25,1/3,.375,.5,2/3,.75,1,1.5,2];let fxSent='';
function push(){isDirty=false;const seen=new Set();
 for(const y of ['drum','inst']){const l=st[y],so=l.some(c=>c.solo);for(const c of l){seen.add(c.uid);
  const p={lay:y,ch:y=='inst'?c.mch:0,tr:y=='inst'?trOf(c):0,...c.sfz&&{rs:c.rs,bpm:st.bpm},on:!c.mute&&(!so||c.solo),g:fdb(c.fv),pan:(c.pan-.5)*2,f1:c.f1,f2:c.f2,f3:c.f3,out:(parseInt(c.out)-1)/2,tune:Math.round((c.tune-.5)*240)/10,atk:c.atk,att:5*c.att**2,rel:8*c.rel**2,cut:20*1000**c.cut,poly:c.poly,choke:c.choke=='None'?'':c.choke,rr:c.rr,rrn:c.rrn,ring:c.ring*RING,buzz:c.i=='snare',mode:c.mode,from:c.from,to:c.to,eqOn:c.eqOn,eq:c.eq,hc:y=='drum'?{on:c.hc.on,f:hcHz(c.hc.v[0]),slope:hcSl(c.hc.v[1])}:undefined,comp:y=='drum'?{on:c.dyn.on,thr:c.dyn.v[0]*60-60,att:1e-4*1000**c.dyn.v[1],rel:.02*50**c.dyn.v[2],mix:c.dyn.v[3]}:undefined};
  const id=s=>s&&s.id?{...s,f:undefined,of:s.of?s.of*(meta.get(s.id)?.rt||1):0}:null,all=c.slots.map(id);
  const z={all,keys:[...c.keys],off:[...c.off],layers:y=='drum'?layersOf(c).map(({a,b,s:L})=>({a,b,s:L.filter(s=>s.id).map(s=>({id:s.id,lv:s.lv,tn:s.tn})),pr:L.length==2?pairOf(L[0].id,L[1].id):undefined})):[]};
  const kp=JSON.stringify(p),kz=JSON.stringify(z),o=sent.get(c.uid);let x=c.sfz||null;if(o&&o[2]!=x&&x&&o[2]&&JSON.stringify(x)==JSON.stringify(o[2]))x=o[2];if(o&&o[0]==kp&&o[1]==kz&&o[2]==x)continue;sent.set(c.uid,[kp,kz,x]);host.send({t:'strip',id:c.uid,p:!o||o[0]!=kp?p:null,z:!o||o[1]!=kz||o[2]!=x?z:null,...(!o||o[2]!=x)&&{x}})}}
 for(const k of sent.keys())if(!seen.has(k)){sent.delete(k);host.send({t:'drop',id:k})}
 const nt=a=>DIVB[Math.round(a*10)]*60/st.bpm,f=fx.map(x=>{const [a,b,c,d,e,g,h]=x.p[x.t];return isDelay(x.t)?{type:x.t,time:Math.min(3.9,x.sync?nt(a):.02*60**a),right:x.t=='sdelay'&&x.sync?Math.min(3.9,nt(h)):undefined,fb:b*.95,tone:c,level:fdb(d),spread:e,low:lcHz(g)}:x.t=='mod'?{type:x.t,mode:modeOf(a),rate:modHz(b),depth:c,fb:d,tone:e,level:g}:{type:x.t,pre:preMs(h)/1000,size:a,decay:.2*40**b,tone:c*revTop(x.t),thin:g,level:fdb(d),low:lcHz(e)}}),k=JSON.stringify([f,master]);
 if(k!=fxSent){fxSent=k;host.send({t:'fx',fx:f});host.send({t:'master',g:fdb(master)})}}
const frame=()=>{if(isDirty)push();requestAnimationFrame(frame)};
for(const t of ['pointermove','pointerup','click','change','input','dblclick','keydown'])document.addEventListener(t,dirty);

/* keep the current state, so a reload carries on where you were */
let saveT;const autosave=()=>{clearTimeout(saveT);saveT=setTimeout(()=>store.put('misc',{key:'session',data:keep({st,fx,master,lay})}).catch(()=>{}),500)};
const usedIds=l=>l.flatMap(c=>c.slots).filter(s=>s?.id).map(s=>s.id);
function gc(){if(!store.ok)return;const u=new Set(usedIds([...st.drum,...st.inst]));for(const id of [...meta.keys()])if(!u.has(id)){meta.delete(id);host.send({t:'free',id})}status()}
async function ensure(){
 const need=[...new Set(usedIds([...st.drum,...st.inst]))].filter(id=>!meta.has(id)&&!busy.has(id));if(!need.length)return;let n=0,miss=0,real=need.filter(x=>x[1]!=':').length;need.forEach(x=>busy.add(x));
 await pool(need,async id=>{try{if(!await fetchSample(id))miss++}catch{miss++}busy.delete(id);n++;if(real>3)toast(`Loading ${n} of ${need.length} samples…`)});
 if(miss)toast(`${pl(miss,'sample')} could not be found in this browser's storage. Load ${miss==1?'it':'them'} again.`);else if(real>3)toast('');dirty();status()}
async function loadAll(jobs){
 let n=0;const bad=[];await pool(jobs,async j=>{try{j.id=await addSample(j.file)}catch(e){bad.push(j.f)}n++;if(jobs.length>3)toast(`Loading ${n} of ${jobs.length} samples…`)});
 if(bad.length)toast(`Could not read ${bad.slice(0,3).join(', ')}${bad.length>3?` and ${bad.length-3} more`:''}.`);else if(jobs.length>3)toast(`${jobs.length} samples loaded.`);
 dirty();status();return bad.length<jobs.length}
/* fills the window: scaled to its width or height, and where height is left over the main box, and with it the faders, gets longer */
const PH=700,fit=()=>{const w=$('.wrap'),row=38;const z=Math.max(.6,Math.min(1.8,innerWidth/1140,innerHeight/(PH+row+12)));w.style.zoom=z;$('.plugin').style.height=Math.max(PH,Math.min(1000,innerHeight/z-row-12))+'px';
 /* the scroll bar under the drum strips always keeps its place, and the master box ends where the strips end */
 const s=document.createElement('div');s.className='strips';s.style.cssText='position:absolute;visibility:hidden;width:200px;height:100px;overflow:scroll';s.innerHTML='<i style="flex:1"></i>';$('.sarea').append(s);w.style.setProperty('--bar',(s.getBoundingClientRect().bottom-s.firstChild.getBoundingClientRect().bottom)/z+'px');s.remove()};
addEventListener('resize',fit);
(async()=>{
 await store.open();
 try{kits=await store.all('kits');const s=await store.get('misc','session');links=(await store.get('misc','midi'))?.data||{};if(s){const d=back(s.data);({st,fx,master,lay}=d);st.bpm??=120;st.kn??={drum:'',inst:''}}
  const u=new Set([...kits.map(k=>back(k.data).strips),st.drum,st.inst].flatMap(usedIds));for(const k of await store.keys('samples'))if(!u.has(k))store.del('samples',k)}catch(e){console.warn(e)}
 cur=0;drawMaster();drawFx();all();now=shot();histBtns();fit();frame();
 await host.start();all();ensure();host.midi(false);
})();
