let tab='slides',shown=null,follow=true,controls=null,browse=null,touched=0,openToken=0,loading=false,library=null;
const control=()=>state.role==='control';
const parts={},calm=matchMedia('(prefers-reduced-motion: reduce)');
const empty=(title,hint)=>h('div',{class:'empty'},h('b',null,title),hint?h('span',null,hint):null);
start=()=>{
  parts.dot=h('i',{class:'dot'});parts.title=h('b');parts.sub=h('small');
  parts.clears=h('div',{class:'clears',role:'group','aria-label':'Clear'});parts.view=h('div',{class:'view',onscroll:()=>{touched=Date.now()}});
  parts.steps=h('div',{class:'steps'},h('button',{onclick:()=>send('previous'),'aria-label':'Previous slide'},'Back'),h('button',{class:'main',onclick:()=>send('next'),'aria-label':'Next slide'},'Next'));
  parts.nav=h('nav',null,[['slides','Slides'],['library','Library'],['tools','Tools']].map(([k,t])=>h('button',{'data-tab':k,onclick:()=>{tab=k;if(k==='library')library=null;draw()}},t)),h('button',{onclick:()=>{location.href='/stage'}},'Stage'));
  app.replaceChildren(h('div',{class:'panel top'},h('header',null,parts.dot,h('div',{class:'t'},parts.title,parts.sub)),parts.clears),parts.view,h('div',{class:'panel foot'},parts.steps,parts.nav));
  loadControls();draw();
};
onChange=what=>{
  if(!state.role||!parts.view)return;
  if(what==='online'||what==='live'){head();clears()}
  if(what==='lists')loadControls().then(()=>{clears();if(tab==='tools')draw();if(tab==='slides'&&shown&&!loading)load(shown.id,true)});
  if(what==='live'){const id=state.live.slide?.presentation||state.live.current;if(follow&&id&&id!==shown?.id)load(id);else if(state.live.slide?.presentation===shown?.id)follow=true;mark();if(tab==='tools')tools()}
  if(what==='clock'&&tab==='tools')times();
};
async function loadControls(){try{controls=await get('controls')}catch{}}
function head(){
  const s=state.live?.slide;parts.dot.className='dot '+(!state.online?'':s&&state.live.audienceOn?'air':'on');
  parts.title.textContent=!state.online?'Connecting…':s?s.name:'Nothing on air';
  parts.sub.textContent=!state.online?'':s?`Slide ${s.position+1} of ${s.total}${s.group?' · '+s.group:''}${state.live.audienceOn?'':' · audience screens are off'}`:state.live?.audienceOn?'Choose a slide to begin':'Audience screens are off';
  parts.steps.hidden=!control()||tab!=='slides';
}
function clears(){
  parts.clears.hidden=!control();if(!control()||!state.live)return;
  const l=state.live.layers,names={slide:'Slide',media:'Media',audio:'Audio',timers:'Timers',props:'Props',announcements:'Announcements',videoInput:'Video input'},any=Object.values(l).some(x=>x);
  parts.clears.replaceChildren(h('button',{class:any?'active':'',onclick:()=>send('clearAll')},'Clear all'),...Object.keys(names).map(k=>h('button',{class:l[k]?'active':'','aria-label':'Clear '+names[k].toLowerCase(),onclick:()=>send('clear',{layer:k})},names[k])));
}
async function load(id,quiet){
  const token=++openToken;loading=true;
  try{const p=await get('presentations/'+id);if(token!==openToken)return;loading=false;if(quiet&&JSON.stringify(p)===JSON.stringify(shown))return;shown=p;if(tab==='slides')draw()}catch(e){if(token!==openToken)return;loading=false;if(!quiet)toast(e.message);if(!shown&&tab==='slides')parts.view.replaceChildren(empty('This presentation did not open','Choose another one in Library.'))}
}
function draw(){
  parts.nav.querySelectorAll('[data-tab]').forEach(b=>b.classList.toggle('on',b.dataset.tab===tab));head();clears();
  if(tab==='slides')slides();else if(tab==='library')libraryView();else tools(true);
}
function slides(){
  const p=shown;
  if(!p&&loading){parts.view.replaceChildren(empty('Loading…'));return}
  if(!p){parts.view.replaceChildren(empty('No presentation yet','Open one in Library or show a slide on the computer.'));const id=state.live?.slide?.presentation||state.live?.current;if(id)load(id);return}
  const grid=h('div',{class:'grid'});let group=null;
  for(const s of p.slides){
    if(s.group!==group){group=s.group;const dot=h('i');dot.style.background=s.color||'#555';grid.append(h('div',{class:'group'},dot,group||'Slides'))}
    const img=h('img',{src:`/api/v1/presentations/${p.id}/slides/${encodeURIComponent(s.slide)}/thumbnail?width=420&v=${s.version}`,loading:'lazy',alt:s.text||'Slide without text'});img.style.aspectRatio=p.width+'/'+p.height;
    grid.append(h('button',{class:'slide'+(s.enabled?'':' off'),color:s.color||'#555','data-at':s.position,'data-slide':s.slide,disabled:!control()||!s.enabled,onclick:()=>{follow=!p.announcement;send('trigger',{presentation:p.id,slide:s.slide,position:s.position})}},img,h('span',null,String(s.position+1),h('em',null,s.label))));
  }
  parts.jump=h('button',{class:'chip',onclick:()=>{follow=true;load(state.live.slide.presentation)}},'Go to what is on air');parts.place=h('div',{class:'place'},h('h1',null,p.name),parts.jump);
  parts.view.replaceChildren(parts.place,grid);touched=0;mark(true);
}
function mark(jump){
  if(tab!=='slides'||!shown)return;const main=state.live?.slide,over=state.live?.announcement,s=over&&over.presentation===shown.id&&main?.presentation!==shown.id?over:main,here=s&&s.presentation===shown.id;if(parts.place){parts.place.hidden=!!here;parts.jump.hidden=!s||!!here}
  parts.view.querySelectorAll('.slide').forEach(b=>{const at=+b.dataset.at,on=here&&at===s.position&&b.dataset.slide===s.slide;b.classList.toggle('live',!!on);b.setAttribute('aria-pressed',on?'true':'false');b.classList.toggle('next',!!here&&at===s.position+1);
    if(on&&Date.now()-touched>4000){const t=touched;b.scrollIntoView({block:'center',behavior:jump||calm.matches?'auto':'smooth'});setTimeout(()=>{touched=t},700)}});
}
async function libraryView(){
  const box=h('div');parts.view.replaceChildren(box);
  const open=id=>{follow=false;tab='slides';shown=null;load(id);draw()};
  try{
    if(library){
      const search=h('input',{type:'search',placeholder:'Search',value:'','aria-label':'Search'}),list=h('div');
      const fill=items=>list.replaceChildren(...(items.length?items:[empty('Nothing found')]));
      const back=h('button',{class:'chip',onclick:()=>{library=null;libraryView()}},'All libraries and playlists');
      box.append(h('div',{class:'place'},h('h1',null,library.name),back));
      if(library.items){box.append(list);fill(library.items.map(i=>i.kind==='header'?h('h2',null,i.name):h('button',{class:'row',disabled:!i.presentation,onclick:()=>open(i.presentation)},h('div',{class:'n'},i.name,i.presentation?'':h('small',null,i.kind==='presentation'?'Not in a library':i.kind==='media'?'Media':'Placeholder')))))}
      else{box.append(search,h('h2'),list);let all=(await get('libraries/'+library.id)).presentations;const show=()=>{const q=search.value.trim().toLowerCase();fill(all.filter(p=>p.name.toLowerCase().includes(q)).map(p=>h('button',{class:'row',onclick:()=>open(p.id)},h('div',{class:'n'},p.name))))};search.oninput=show;show()}
    }else{
      const[l,p]=await Promise.all([get('libraries'),get('playlists')]);
      box.append(h('h2',null,'Playlists'),...(p.playlists.length?p.playlists.map(x=>h('button',{class:'row',onclick:()=>{library=x;libraryView()}},h('div',{class:'n'},x.name),h('small',null,String(x.items.length)))):[empty('No playlists yet','Make one on the computer.')]),h('h2',null,'Libraries'),...l.libraries.map(x=>h('button',{class:'row',onclick:()=>{library=x;libraryView()}},h('div',{class:'n'},x.name),h('small',null,String(x.count)))));
    }
  }catch(e){box.append(empty(e.message))}
}
function tools(force){
  if(!force&&document.activeElement&&/INPUT|TEXTAREA/.test(document.activeElement.tagName)&&parts.view.contains(document.activeElement))return;
  const c=controls,l=state.live,can=control(),out=[];if(!c||!l){parts.view.replaceChildren(empty('Loading…'));if(!c)loadControls().then(()=>controls&&tab==='tools'&&state.live&&tools());return}
  const at=parts.view.scrollTop;
  for(const k of['media','audio'])if(l[k])out.push(player(k,l[k],can));
  if(out.length)out.unshift(h('h2',null,'Playing'));
  out.push(h('h2',null,'Timers'),...(c.timers.length?c.timers.map(t=>h('div',{class:'row'},h('div',{class:'n'},t.name),h('span',{class:'v','data-timer':t.id}),...(can?[h('button',{class:'icon'+(l.timer===t.id?' on':''),'aria-label':(l.timer===t.id?'Hide ':'Show ')+t.name+' on the screen','aria-pressed':String(l.timer===t.id),onclick:()=>send('timer',{id:t.id,do:l.timer===t.id?'hide':'show'})},icon('screen')),...[['start','play','Start'],['stop','pause','Stop'],['reset','reset','Reset']].map(([d,i,n])=>h('button',{class:'icon','aria-label':n+' '+t.name,onclick:()=>send('timer',{id:t.id,do:d})},icon(i)))]:[]))):[empty('No timers yet','Add them on the computer.')]));
  if(can&&c.macros.length)out.push(h('h2',null,'Macros'),h('div',{class:'tiles'},c.macros.map(m=>h('button',{color:m.color,onclick:()=>send('macro',{id:m.id})},m.name))));
  if(can&&c.props.length)out.push(h('h2',null,'Props'),h('div',{class:'tiles'},c.props.map(p=>{const on=l.props.includes(p.id);return h('button',{class:on?'on':'','aria-pressed':String(on),onclick:()=>send('prop',{id:p.id,on:!on})},p.name)})));
  if(can&&c.looks.length>1)out.push(h('h2',null,'Looks'),h('div',{class:'tiles'},c.looks.map(k=>h('button',{class:l.look===k.id?'pick':'','aria-pressed':String(l.look===k.id),onclick:()=>send('look',{id:k.id})},k.name))));
  parts.view.replaceChildren(...out);parts.view.scrollTop=at;times();
}
const time=s=>{s=Math.max(0,Math.floor(s));const m=Math.floor(s/60)%60,x=String(s%60).padStart(2,'0');return s>=3600?`${Math.floor(s/3600)}:${String(m).padStart(2,'0')}:${x}`:`${m}:${x}`};
let sliding=false;
function player(k,item,can){
  const seek=h('input',{type:'range',min:0,max:1,step:.1,'data-seek':k,'aria-label':'Position',disabled:!can,oninput:()=>{sliding=true},onchange:e=>{sliding=false;send('transport',{layer:k,do:'seek',seconds:+e.target.value})}});
  const skip=(n,t)=>h('button',{'aria-label':n,onclick:()=>send('transport',{layer:k,do:'skip',seconds:t})},(t>0?'+':'−')+Math.abs(t)+' s');
  return h('div',{class:'stack panel','data-player':k},h('div',{class:'pair'},h('div',null,item.name),h('div',{class:'v','data-time':k})),seek,can?h('div',{class:'pair'},skip('Back 15 seconds',-15),h('button',{'data-toggle':k,class:'main',onclick:()=>send('transport',{layer:k,do:'toggle'})},'Pause'),skip('Forward 15 seconds',15)):null);
}
function times(){
  const c=state.clock;if(!c)return;
  parts.view.querySelectorAll('[data-timer]').forEach(e=>{e.textContent=c.timers[e.dataset.timer]||'–';e.style.color=c.timerColors[e.dataset.timer]||''});
  for(const k of['media','audio']){const p=c[k],box=parts.view.querySelector(`[data-player=${k}]`);if(!box)continue;
    box.querySelectorAll('input,.pair:last-child button').forEach(e=>{e.disabled=!p||!control()});if(!p)continue;
    const s=box.querySelector('[data-seek]');if(!sliding){s.max=p.duration||1;s.value=p.position}box.querySelector('[data-time]').textContent=time(p.position)+(p.duration?' / '+time(p.duration):'');const b=box.querySelector('[data-toggle]');if(b)b.textContent=p.playing?'Pause':'Play'}
}
addEventListener('keydown',e=>{if(!control()||/INPUT|TEXTAREA/.test(e.target.tagName))return;if(e.key==='ArrowRight'||e.key==='PageDown'||e.key===' '){e.preventDefault();send('next')}else if(e.key==='ArrowLeft'||e.key==='PageUp'){e.preventDefault();send('previous')}});
begin();
