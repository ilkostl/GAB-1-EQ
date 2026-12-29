/* Records what the web app's engine is told and what it plays, so that Parity.cpp can give the C++ engine the same and compare.
   usage: OUT=folder node -r ./record.js test.js   (any test that loads engine.js) */
const fs=require('fs'),path=require('path'),out=process.env.OUT;fs.mkdirSync(out,{recursive:true});
const ev=fs.openSync(path.join(out,'events.jsonl'),'w'),au=fs.openSync(path.join(out,'audio.f32'),'w'),rn=fs.openSync(path.join(out,'rand.f64'),'w'),sm=fs.openSync(path.join(out,'samples.f32'),'w');
let id=0,sPos=0;const seen=new Map(),line=o=>fs.writeSync(ev,JSON.stringify(o)+'\n'),AL=new WeakMap(),bytes=a=>Buffer.from(a.buffer,a.byteOffset,a.byteLength);
const put=a=>{if(!a)return null;if(seen.has(a))return seen.get(a);const p=[sPos,a.length];fs.writeSync(sm,bytes(a));sPos+=a.length;seen.set(a,p);return p};
globalThis.__put=put;globalThis.__line=line;
globalThis.__record=E=>class extends E{
 constructor(sr,rand=Math.random){const me=id++,q=[];
  super(sr,()=>{const v=rand();q.push(v);return v});this.__id=me;this.__q=q;line({e:me,new:sr})}
 msg(m){this.__al();super.msg(m);let x=m;if(m.t=='smp')x={...m,be:0,l:put(m.l),r:put(m.r)};else if(m.z)x={...m,z:{...m.z,all:m.z.all.map(z=>z?.of0?{...z,of:z.of0}:z)}};this.__flush();line({e:this.__id,m:x})}
 process(o,n){this.__al();super.process(o,n);this.__flush();line({e:this.__id,p:n,c:o.length,h:this.v.length});for(const c of o)fs.writeSync(au,bytes(c.subarray(0,n)))}
 __al(){/* some tests set the automatic loop of a sample by hand */for(const [id,x] of this.smp){const a=x.al+'';if(AL.get(x)!=a){AL.set(x,a);if(x.al)line({e:this.__id,m:{t:'al',id,al:x.al}})}}}
 __flush(){/* the random numbers used since the last line belong to the next one */const q=this.__q;if(q.length){line({e:this.__id,r:q.length});fs.writeSync(rn,bytes(Float64Array.from(q)));q.length=0}}
};
/* a shimmer that is used again may play a last bit of its old picture (40 dB down or less) if the one it follows is just at work; the plugin's is empty */
const read=fs.readFileSync;fs.readFileSync=(f,...a)=>{const t=read(f,...a);return typeof t=='string'&&/engine\.js$/.test(f)?t.replace('this.w=0;this.job=0;this.at=0;this.wait=0}','this.w=0;this.job=0;this.at=0;this.wait=0;this.top=0;for(const b of this.x)b.fill(0)}').replace('return {zoneFx,Engine,','return {zoneFx,Engine:globalThis.__record(Engine),'):t};
