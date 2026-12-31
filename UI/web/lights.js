/* ---- back to the controller (version 27): its lights and rings follow the screen ----
   Every linked control is sent to the controller it was linked on, with the same channel and number: a knob or fader as its value, a button as 127 (on) or 0 (off).
   Only what changed is sent, never what the controller itself has just sent, and never to the keyboard, whose sound a control number could change */
const KNOWN=/x-?touch|nano ?kontrol|launch(control| ?control|key|pad)|bc[rf]2000|midi ?mix|\bapc\b|controller|twister|faderfox|korg nano|akai midi/i;
const isCtl=n=>io.ct[n]??KNOWN.test(n);
/* the chosen keyboard, as long as it is connected. If it is not, everything is heard, so nobody stands on stage without sound */
const keyb=()=>io.kb&&host.has(io.kb)?io.kb:'';
/* which device is listened to at all, and which one plays notes. While a link is being learned every device counts */
const hears=(n,learn)=>{const k=keyb();return !k||!n||n==k||isCtl(n)||!!learn},plays=n=>{const k=keyb();return !n||(k?n==k:io.ct[n]!==true)};
/* a control was linked on a device that is neither the keyboard nor a known controller: from now on it is one */
function linkedTo(n){const k=keyb();if(n&&k&&n!=k&&!isCtl(n)){io.ct[n]=true;saveIo()}}
const saveIo=()=>store.put('misc',{key:'io',data:{...io}}).catch(()=>{});
/* the output that belongs to an input: the same name, or nearly the same */
const plainName=n=>String(n).toLowerCase().replace(/\b(midi|in|out|input|output|port)\b/g,'').replace(/[^a-z0-9]+/g,' ').trim();
function outOf(n){if(!host.mAcc)return null;const l=[...host.mAcc.outputs.values()].filter(o=>o.state!='disconnected');return l.find(o=>o.name==n)||l.find(o=>plainName(o.name)==plainName(n))||null}
const shown=new Map(),sentAt=new Map(),lkey=(l,d)=>l.t+l.n+'|'+l.c+'|'+d;
/* links made before version 27 do not know their device: with a single controller it can only be that one, otherwise the first move tells */
const devOf=(l,one)=>{const d=l.d||one;return d&&isCtl(d)&&d!=io.kb&&host.has(d)?d:null},onlyCtl=()=>{const c=host.names().filter(n=>isCtl(n)&&n!=io.kb);return c.length==1?c[0]:null};
const v7=v=>v===.5?64:Math.max(0,Math.min(127,Math.round(v*127)));
/* the value of a linked control now, 0 to 127, or null if there is nothing to show */
function valueOf(id){const [I,k]=id.split('.'),b=x=>x?127:0;if(I=='m')return v7(master);if(I=='s')return 0;if(I=='sc')return v7(barAt());
 if(I[0]=='x'){const p=fxAt(I[1],k);return p<0?null:v7(xk(`fx.${I[1]}.${p}`).v)}
 const dr=I[0]=='d';if(dr!=(lay=='drum'))return null;const i=+(dr?I.slice(1):I),o=list()[i];if(!o)return null;
 if(k=='rotf')return links[id]?.w?null:b(o.rot.fast);if(k=='edit')return b(open&&cur==i);if(k=='pstop')return 0;if(k=='pad')return b(padKey.has(o.uid));if(/^pk\d/.test(k))return b(padKey.get(o.uid)===+k.slice(2));if(MN[k])return b(o[k].on);if(ONOFF.test(id))return b(o[k]);
 const w=winKnob(k);return w?v7(xk(w,o).v):k=='ring'||typeof o[k]=='number'?v7(o[k]):null}
function tell(l,d,v){const o=outOf(d);if(!o)return false;sentAt.set(lkey(l,d),[performance.now(),v]);try{o.send([(l.t=='c'?0xb0:0x90)|l.c,l.n,v])}catch(e){return false}return true}
/* after every change on the screen, whatever made it: a hand, a preset, a scene, UNDO */
function lights(){if(!host.mAcc)return;const one=onlyCtl(),now=new Map();
 for(const id in links){const l=links[id],d=devOf(l,one);if(!d)continue;const v=valueOf(id);if(v!=null)now.set(lkey(l,d),[l,d,v,ONOFF.test(id)])}
 for(const [k,[l,d,v,b]] of now)if(shown.get(k)?.[2]!==v&&tell(l,d,v))shown.set(k,[l,d,v,b]);
 /* a button that means nothing any more (other layout, link removed) goes dark */
 for(const [k,[l,d,v,b]] of shown)if(!now.has(k)){if(b&&v)tell(l,d,0);shown.delete(k)}}
/* the controller moved it itself, so it knows already */
function knows(id){const l=links[id],d=l&&devOf(l,onlyCtl());if(d)shown.set(lkey(l,d),[l,d,valueOf(id),false])}
/* a button switches its own light when it is pressed and let go, whatever the screen says: a moment later it gets the true state */
const later=new Map();function backSoon(id){clearTimeout(later.get(id));later.set(id,setTimeout(()=>{later.delete(id);const l=links[id],d=l&&devOf(l,onlyCtl()),v=l&&valueOf(id);if(d&&v!=null&&tell(l,d,v))shown.set(lkey(l,d),[l,d,v,true])},30))}
/* a device that sends straight back what it was sent must not set off a chain */
function ownEcho(t,n,c,v,d){const e=d&&sentAt.get(lkey({t,n,c},d));return !!e&&e[1]===v&&performance.now()-e[0]<25}
/* something was plugged in or out: a controller that has just come gets everything */
let ports='';function portsChanged(){const a=host.mAcc,p=a?[...a.inputs.values(),...a.outputs.values()].filter(x=>x.state!='disconnected').map(x=>x.id??x.name).join('|'):'';if(p!=ports){ports=p;resend()}}
function resend(){shown.clear();dirty()}
