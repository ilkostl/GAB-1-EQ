/* ---- saving on an iPad (version 28) ----
   Its browsers have no "save as" window. What they have is the iPad's own share window: "Save to Files" there asks for the folder, also on a drive that is plugged in.
   Two rules of the iPad: the window opens only straight from a tap, so the file is made first and a second tap hands it over; and every file is read into memory as a whole, so a large one fails.
   Measured by Ilko on 2026-12-29 in MIDIWeb Browser: one file of 100 MB works, 125 MB does not; twelve files of 46 MB in one go work. So up to "one" bytes it stays one file, above that
   it becomes files of about "piece" bytes, and "all" is the most that goes through the window in one go. On a computer it is always one file */
const SHARE={one:9e7,piece:5e7,all:Infinity,least:1.2e7};
const TOFILE={type:'application/octet-stream'},canShare=()=>{try{return matchMedia('(pointer:coarse)').matches&&!!navigator.share&&!!navigator.canShare?.({files:[new File(['x'],'x'+PACK.preset,TOFILE)]})}catch{return false}};
let sv=null;/* {name, make, files, done, msg, end} */
async function shareOut(name,make){sv={name,make,files:null,done:new Set(),msg:'',missing:[]};const s=sv,r=new Promise(r=>s.end=r);toast('');shareWin();await sharePrep(s);return r}
async function sharePrep(s){s.files=null;s.done.clear();shareWin();try{const p=await s.make({one:SHARE.one,piece:SHARE.piece});if(sv!=s)return;s.missing=p.missing;s.size=p.size;s.files=p.files.map(f=>new File([f.blob],f.name,TOFILE))}catch(e){if(sv==s){sv=null;shareWin();s.end(null);writeErr(e)}return}shareWin()}
/* the files that go with the next tap */
const shareNext=s=>{const l=[];let n=0;for(const f of s.files)if(!s.done.has(f)){if(l.length&&n+f.size>SHARE.all)break;l.push(f);n+=f.size}return l};
function shareWin(){const w=$('#savew'),s=sv;w.hidden=!s;if(!s)return;const l=s.files,n=l?.length,x=l?shareNext(s):[],k=l?l.indexOf(x[0])+1:0;
 w.innerHTML=`<div class="ph"><span class="t" id="svtitle">SAVE "${esc(s.name)}"</span><button type="button" class="x" aria-label="Close">✕</button></div>
 <p>${!l?'Getting it ready…':`Tap SAVE. The iPad asks what to do with the file: choose <b>Save to Files</b>, then the folder you want.${n>1?` It is too large for the iPad to save in one piece, so it comes as ${n} files. Keep them together: to open it again, choose all of them.`:''}`}</p>
 ${n>1?`<div class="svl">${l.map(f=>`<div class="${s.done.has(f)?'ok':x.includes(f)?'nx':''}"><span>${esc(f.name)}</span><em>${s.done.has(f)?'✓ saved':fsize(f.size)}</em></div>`).join('')}</div>`:''}
 ${s.msg?`<p class="svm">${esc(s.msg)}</p>`:''}<div class="surebtns"><button class="btn" data-svx>${s.done.size?'STOP HERE':'CANCEL'}</button><button class="btn on" data-svgo${l?'':' disabled'}>${!l?'ONE MOMENT…':n==1?`SAVE (${fsize(s.size)})`:x.length==n?`SAVE ALL ${n} FILES`:x.length>1?`SAVE FILES ${k} TO ${k+x.length-1} OF ${n}`:`SAVE FILE ${k} OF ${n}`}</button></div>`}
/* nothing may come between the tap and share(), otherwise the iPad refuses */
function shareGo(){const s=sv;if(!s?.files)return;const l=shareNext(s);let p;try{p=navigator.share({files:l})}catch(e){p=Promise.reject(e)}
 p.then(()=>{if(sv!=s)return;l.forEach(f=>s.done.add(f));s.msg='';if(s.done.size<s.files.length){shareWin();return}
   sv=null;shareWin();s.end({name:s.files.length>1?s.name:s.files[0].name,size:s.size,missing:s.missing,where:s.files.length>1?` It is ${s.files.length} files, in the folder you chose.`:' It is in the folder you chose.'})},
  e=>{if(sv!=s||e.name=='InvalidStateError')return;const big=/read/i.test(e.message)||e.name=='DataError';if(!big&&e.name!='AbortError')console.warn(e);
   if(!big){s.msg=e.name=='AbortError'?'Not saved yet. Tap SAVE to open the window again.':e.name=='NotAllowedError'?'The iPad wants one more tap.':'The iPad could not take this file. Try again, or export without the samples.';shareWin();return}
   /* too much at once: first one file at a time, then smaller files */
   if(l.length>1){SHARE.all=0;s.msg='That was too much at once for the iPad. Now the files go one by one.';shareWin();return}
   const m=Math.min(SHARE.piece,l[0].size)/2;if(s.done.size||m<SHARE.least){s.msg='The iPad has not enough memory for this file right now. Close other apps and try again, or export without the samples.';shareWin();return}
   SHARE.one=SHARE.piece=m;s.msg='That was too large for the iPad. It is in smaller files now: tap SAVE again.';sharePrep(s)})}
function shareEnd(){const s=sv;if(!s)return;sv=null;shareWin();s.end(null);if(s.done.size)toast(`Stopped: ${s.done.size} of ${s.files.length} files are saved. The samples in the others are not.`)}
$('#savew').addEventListener('click',e=>{if(e.target.closest('[data-svgo]'))shareGo();else if(e.target.closest('[data-svx]'))shareEnd()});
