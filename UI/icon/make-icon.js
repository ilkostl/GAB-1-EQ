// the app's icon: GAB as in the title (outline, faint fill) over the keys F to B. node icon.js
const {chromium}=require('playwright'),fs=require('fs');
const body=fs.readFileSync('/tmp/fix/source/src/body.html','utf8'),G=body.match(/clipPath id="ttlk"><path d="([^"]+)"/)[1];
// content box of GAB: x 2.7..196.4, y 9.2..81.5
function svg({bg,sw,fill,small}){
 const S=824,o=100,R=186,kh=small?330:318,ky=o+S-kh,w=S/4,bw=small?118:112,bh=small?205:196;
 const gw=small?700:660,k=gw/193.7,gx=512-gw/2,gy=small?(o+(S-kh)/2-36.15*k):(o+(S-kh)/2-36.15*k+6);
 const white=[0,1,2,3].map(i=>`<path d="M${o+i*w+(i?4:0)} ${ky}H${o+(i+1)*w-(i<3?4:0)}V${o+S+2}H${o+i*w+(i?4:0)}Z" fill="url(#w)"/>`).join('');
 const black=[1,2,3].map((i,n)=>{const x=o+i*w-bw/2+[-10,0,10][n];return `<path d="M${x} ${ky}h${bw}v${bh-16}q0 16 -16 16h${-(bw-32)}q-16 0 -16 -16Z" fill="#07090d"/><path d="M${x+11} ${ky}h${bw-22}v${bh-34}q0 11 -11 11h${-(bw-44)}q-11 0 -11 -11Z" fill="url(#b)"/>`}).join('');
 return `<svg xmlns="http://www.w3.org/2000/svg" width="1024" height="1024" viewBox="0 0 1024 1024"><defs>
 <linearGradient id="bg" x1="0" y1="0" x2=".55" y2="1">${bg.map(([a,c])=>`<stop offset="${a}" stop-color="${c}"/>`).join('')}</linearGradient>
 <radialGradient id="gl" cx=".5" cy=".62" r=".62"><stop offset="0" stop-color="#ffb35c" stop-opacity=".0"/><stop offset="1" stop-color="#000" stop-opacity=".12"/></radialGradient>
 <linearGradient id="w" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#cfd6e0"/><stop offset=".25" stop-color="#f4f6f9"/><stop offset="1" stop-color="#dfe5ec"/></linearGradient>
 <linearGradient id="b" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#14171d"/><stop offset="1" stop-color="#3a414d"/></linearGradient>
 <linearGradient id="sh" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#000" stop-opacity=".5"/><stop offset="1" stop-color="#000" stop-opacity="0"/></linearGradient>
 <linearGradient id="rim" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#fff" stop-opacity=".38"/><stop offset=".3" stop-color="#fff" stop-opacity=".06"/><stop offset="1" stop-color="#fff" stop-opacity=".0"/></linearGradient>
 <clipPath id="box"><rect x="${o}" y="${o}" width="${S}" height="${S}" rx="${R}"/></clipPath><clipPath id="g"><path d="${G}" clip-rule="evenodd"/></clipPath>
 <filter id="ds" x="-20%" y="-20%" width="140%" height="140%"><feDropShadow dx="0" dy="12" stdDeviation="14" flood-color="#000" flood-opacity=".38"/></filter>
 <filter id="ls" x="-10%" y="-20%" width="120%" height="150%"><feDropShadow dx="0" dy="2.2" stdDeviation="2.4" flood-color="#04101f" flood-opacity=".55"/></filter></defs>
 <rect x="${o}" y="${o}" width="${S}" height="${S}" rx="${R}" fill="#10131a" filter="url(#ds)"/>
 <g clip-path="url(#box)"><rect x="${o}" y="${o}" width="${S}" height="${S}" fill="url(#bg)"/><rect x="${o}" y="${o}" width="${S}" height="${S}" fill="url(#gl)"/>
 <rect x="${o}" y="${ky}" width="${S}" height="${kh}" fill="#0b0d12"/>${white}<rect x="${o}" y="${ky}" width="${S}" height="26" fill="url(#sh)"/>${black}<rect x="${o}" y="${ky-9}" width="${S}" height="10" fill="#0b0d12"/></g>
 <g transform="translate(${gx} ${gy}) scale(${k}) translate(-2.7 -9.2)" filter="url(#ls)"><path d="${G}" fill="#fff" fill-opacity="${fill}" fill-rule="evenodd"/><path d="${G}" fill="none" stroke="#fff" stroke-width="${2*sw}" clip-path="url(#g)"/></g>
 <rect x="${o+2}" y="${o+2}" width="${S-4}" height="${S-4}" rx="${R-2}" fill="none" stroke="url(#rim)" stroke-width="4"/></svg>`}
const BG={blue:[[0,'#5fb0f0'],[.4,'#3479bd'],[1,'#16305a']],dusk:[[0,'#2a5f9e'],[.42,'#3f6fae'],[.72,'#c9784a'],[1,'#e8a24c']],night:[[0,'#3c4658'],[.5,'#1f2733'],[1,'#0f131a']],violet:[[0,'#4f8fdc'],[.5,'#4a4fb0'],[1,'#7b2f78']]};
(async()=>{const b=await chromium.launch(),p=await b.newPage({viewport:{width:1024,height:1024}});
const shot=async(f,o)=>{await p.setContent('<style>body{margin:0;background:transparent}</style>'+svg(o));await p.screenshot({path:f,omitBackground:true})};
for(const k in BG){await shot(`${k}.png`,{bg:BG[k],sw:3.2,fill:.16});await shot(`${k}-s.png`,{bg:BG[k],sw:5,fill:.3,small:1})}
await b.close()})();
