const p={};
start=()=>{
  p.timers=h('div',{class:'bar'});p.now=h('div',{class:'fit'});p.next=h('div',{class:'fit next'});p.what=h('div',{class:'what'});
  app.replaceChildren(h('div',{class:'stage'},p.timers,p.now,p.what,p.next));tick();
};
let names={};
onChange=what=>{
  if(!p.now||!state.role)return;
  if(what==='lists')get('controls').then(c=>{names=Object.fromEntries(c.timers.map(t=>[t.id,t.name]));tick()}).catch(()=>{});
  if(what==='clock')tick();
  if(what==='live'||what==='online'){
    const s=state.live?.slide;lines(p.now,!state.online?'Connecting…':s?s.text:'');lines(p.next,s?.nextText||'');
    p.what.replaceChildren(h('b',null,s?s.group||'Slide':'Nothing on air'),h('span',null,s?`${s.position+1} of ${s.total}`:''),h('span',null,s?(s.nextText?'Next below':'Last slide'):''),h('button',{onclick:()=>{location.href='/'}},'Back to remote'));
    fit();
  }
};
function tick(){
  if(!p.timers)return;const c=state.clock,items=[];
  if(c){for(const[id,v]of Object.entries(c.timers))if(v&&names[id]){const d=h('div',null,h('small',null,names[id]),v);d.style.color=c.timerColors[id]||'';items.push(d)}
    if(c.videoRemaining!=null)items.push(h('div',null,h('small',null,'Video'),left(c.videoRemaining)));if(c.audioRemaining!=null)items.push(h('div',null,h('small',null,'Audio'),left(c.audioRemaining)));if(c.timecode)items.push(h('div',null,h('small',null,'Timecode'),c.timecode))}
  p.timers.replaceChildren(...items,h('div',{class:'clock'},new Date().toLocaleTimeString([],{hour:'numeric',minute:'2-digit'})));
}
const left=s=>{s=Math.max(0,Math.ceil(s));return Math.floor(s/60)+':'+String(s%60).padStart(2,'0')};
/** One block per line, so each wraps evenly by itself. */
function lines(e,text){e.replaceChildren(...text.split('\n').map(t=>h('div',null,t||'\u00a0')))}
/** Largest size at which the words still fit their box. */
function fit(){for(const[e,max]of[[p.now,140],[p.next,64]]){let a=14,b=max;while(b-a>1){const m=(a+b)/2;e.style.fontSize=m+'px';if(e.scrollHeight<=e.clientHeight+1&&e.scrollWidth<=e.clientWidth+1)a=m;else b=m}e.style.fontSize=a+'px'}}
addEventListener('resize',()=>p.now&&fit());setInterval(()=>state.role&&tick(),5000);
begin();
