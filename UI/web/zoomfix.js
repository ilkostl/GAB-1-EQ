/* ---- Safari and the plugin's window on a Mac: two habits that Chrome does not have. Both are measured, so a version without them is left alone ----
   1. Older ones measure inside a zoomed part as if it were not zoomed: every answer is put back to what is on the screen.
   2. Text of 9px and more is never drawn smaller than 9px when it is zoomed down, while everything around it shrinks: words spill over their boxes and each other.
      font-size-adjust takes the letters down by exactly what is missing. --fs is the size a rule asks for, --tz the zoom the element is under (tz() below), the rest is arithmetic */
const ZF=(()=>{const a=document.createElement('div');a.style.cssText='position:absolute;visibility:hidden;white-space:nowrap;zoom:.5';a.innerHTML='<span style="font-size:10px">MMMMMMMMMMMMMMMMMMMM</span><br><span style="font-size:40px">MMMMMMMMMMMMMMMMMMMM</span><i style="position:absolute;font-size:100px;height:1ex;width:1px"></i>';document.body.append(a);
 const [s,,b,x]=a.children,old=a.style.zoom&&(()=>{const d=document.createElement('div');d.style.cssText='zoom:2;position:absolute;width:10px;height:1px';document.body.append(d);const w=d.getBoundingClientRect().width;d.remove();return w<15})();
 const r={old,small:s.offsetWidth/b.offsetWidth>.3,ex:x.offsetHeight/100};a.remove();return r})();
if(ZF.old){const Z=e=>{let z=1;for(;e&&e.nodeType==1;e=e.parentElement)z*=parseFloat(getComputedStyle(e).zoom)||1;return z},o=Element.prototype.getBoundingClientRect;
 Element.prototype.getBoundingClientRect=function(){const r=o.call(this),z=Z(this);return z==1?r:new DOMRect(r.x*z,r.y*z,r.width*z,r.height*z)}}
/* and offsetLeft, offsetTop: they know only the innermost of several zooms (none at all where they cancel each other out) */
{const a=document.createElement('div');a.style.cssText='position:absolute;visibility:hidden;zoom:2';a.innerHTML='<div style="zoom:2;position:relative"><div style="position:absolute;left:20px;width:1px;height:1px"></div></div>';document.body.append(a);const bad=a.firstChild.firstChild.offsetLeft>30;a.remove();
 if(bad)for(const k of ['offsetLeft','offsetTop']){const g=Object.getOwnPropertyDescriptor(HTMLElement.prototype,k).get;Object.defineProperty(HTMLElement.prototype,k,{configurable:true,get(){const v=g.call(this);if(!v)return v;let own=0,all=1;for(let e=this;e&&e.nodeType==1;e=e.parentElement){const z=parseFloat(getComputedStyle(e).zoom)||1;if(z!=1){all*=z;own||=z}}return Math.abs(all-1)<1e-6||!own?v:v*own/all}})}}
const tz=(e,z)=>{if(ZF.small)e.style.setProperty('--tz',z)},
 /* a size set by a script */
 fsz=(e,px)=>{e.style.fontSize=px===''?'':px+'px';if(ZF.small)for(const [k,v] of [['--fs',px<9?999:px],['--ls',px]])px===''?e.style.removeProperty(k):e.style.setProperty(k,v)};
/* the height of a line is counted from the 9px as well. --lh is the height a rule asks for as a factor of --ls, the size of the text, --lp the height in px: they come down to the parts inside just as the real ones do */
if(ZF.small&&CSS.supports('font-size-adjust','.5')){const adj=`calc(min(1,var(--fs,999)*var(--tz,1)/9)*${ZF.ex})`,line='calc(var(--lh,1.3)*var(--ls,12)*1px + var(--lp,0px))',walk=l=>{for(const r of l){if(r.cssRules?.length)walk(r.cssRules);const c=r.style;if(!c)continue;
  const f=c.fontSize,h=c.lineHeight,p=c.getPropertyPriority('font-size'),q=c.getPropertyPriority('line-height'),set=(k,v,i)=>c.setProperty(k,String(v),i);if(!f&&!h)continue;
  if(f){const n=parseFloat(f),px=f.endsWith('px');set('--fs',px?n<9?999:n:'inherit',p);set('--ls',px?n:'inherit',p);/* font: inherit takes the value of the parent */set('font-size-adjust',adj,p)}
  if(h){const px=h.endsWith('px'),n=parseFloat(h);set('--lh',h=='inherit'?h:px?0:n||1.21,q);set('--lp',h=='inherit'?h:px?h:'0px',q)}
  set('line-height',line,h?q:p)}};
 for(const s of document.styleSheets)walk(s.cssRules);
 const e=document.createElement('style');e.textContent=`button,select,input,textarea{--fs:13.3;--ls:13.3;--lh:1.21;--lp:0px}*,::before,::after{font-size-adjust:${adj}}`;document.head.prepend(e)}
