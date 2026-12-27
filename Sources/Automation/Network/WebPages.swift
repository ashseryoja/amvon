import Foundation
import Render

/// The web remote and the stage view. Everything is served from here: no outside fonts, scripts or pictures.
/// Pages carry no data themselves; they sign in and use the same API as any other client.
enum WebPages {
    static func file(_ path: String) -> HTTPResponse? {
        switch path {
        case "/", "/remote": .text(page("Amvon remote", script: "/remote.js"), type: "text/html")
        case "/stage": .text(page("Amvon stage", script: "/stage.js"), type: "text/html")
        case "/remote.js": .text(shared + remote, type: "text/javascript")
        case "/stage.js": .text(shared + stage, type: "text/javascript")
        case "/style.css": .text(style, type: "text/css")
        case "/icon.svg", "/favicon.ico": .text(icon, type: "image/svg+xml")
        case "/unbounded.ttf": font
        default: nil
        }
    }
    /// Headings use the font the app itself carries (SIL Open Font License); without it the phone's own font is used.
    private static let font: HTTPResponse? = (try? Data(contentsOf: DS.displayFontFile)).map { HTTPResponse(status: 200, headers: [("Content-Type", "font/ttf"), ("Cache-Control", "private, max-age=604800")], body: $0) }
    static func page(_ title: String, script: String) -> String { """
    <!doctype html><html lang="en"><head><meta charset="utf-8"><title>\(title)</title>
    <meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover"><meta name="theme-color" content="#000000"><meta name="color-scheme" content="dark">
    <meta name="apple-mobile-web-app-capable" content="yes"><meta name="mobile-web-app-capable" content="yes"><meta name="apple-mobile-web-app-status-bar-style" content="black-translucent">
    <link rel="icon" href="/icon.svg" type="image/svg+xml"><link rel="stylesheet" href="/style.css"></head>
    <body><main id="app"></main><noscript>This page needs JavaScript.</noscript><script src="\(script)"></script></body></html>
    """ }
    static let icon = ##"<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64"><rect width="64" height="64" rx="14" fill="#000"/><rect x="12" y="16" width="40" height="24" rx="4" fill="none" stroke="#ffffff" stroke-width="4"/><path d="M20 50h24" stroke="#ffffff" stroke-width="4" stroke-linecap="round"/></svg>"##

    static let style = ##"""
    @font-face{font-family:Unbounded;src:url(/unbounded.ttf) format("truetype");font-weight:200 900;font-display:swap}
    :root{--bg:#000;--panel:#0b0b0b;--card:#ffffff0d;--raised:#ffffff17;--line:#ffffff14;--edge:#ffffff2e;--text:#fff;--soft:#ffffffcc;--dim:#ffffff94;--hint:#ffffff57;--air:#ed2121;--bad:#ff7a82;--r:18px;--system:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif}
    *{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
    html,body{margin:0;height:100%;background:var(--bg);color:var(--text);font:16px/1.35 var(--system);overscroll-behavior:none}
    #app{height:100dvh;display:flex;flex-direction:column;gap:6px;padding:max(8px,env(safe-area-inset-top)) max(8px,env(safe-area-inset-right)) max(8px,env(safe-area-inset-bottom)) max(8px,env(safe-area-inset-left))}
    .panel{position:relative;flex:none;overflow:hidden;border-radius:var(--r);background:linear-gradient(#ffffff0b,#ffffff02 50%,#fff0),var(--panel)}
    .panel::before{content:"";position:absolute;inset:0;border-radius:inherit;padding:1px;pointer-events:none;background:linear-gradient(#ffffff2e,#ffffff0f 35%,#ffffff08 70%,#ffffff14);-webkit-mask:linear-gradient(#000 0 0) content-box,linear-gradient(#000 0 0);-webkit-mask-composite:xor;mask:linear-gradient(#000 0 0) content-box exclude,linear-gradient(#000 0 0)}
    h1,header b,.empty b{font:500 15px/1.35 Unbounded,var(--system);letter-spacing:-.2px;margin:0;color:var(--text)}
    [hidden]{display:none!important}
    button,input,textarea{font:inherit;color:inherit}
    button{border:0;border-radius:999px;background:var(--raised);padding:0 18px;min-height:44px;cursor:pointer;touch-action:manipulation}
    button:active{filter:brightness(1.35)} button:focus-visible,input:focus-visible,textarea:focus-visible{outline:2px solid #fff;outline-offset:2px}
    button:disabled{opacity:.4;cursor:default}
    .main{background:#fff;color:#000;font-weight:600}.main:active{filter:brightness(.75)}
    input,textarea{width:100%;background:#ffffff08;border:1px solid #ffffff29;border-radius:12px;padding:10px 12px;min-height:44px}input::placeholder,textarea::placeholder{color:var(--hint);opacity:1}
    header{display:flex;align-items:center;gap:10px;padding:10px 14px}
    header .t{flex:1;min-width:0}header .t *{overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
    header b{display:block}header small{display:block;color:var(--dim);font-size:13px}
    .dot{width:10px;height:10px;border-radius:50%;background:var(--dim);flex:none}.dot.on{background:#fff}.dot.air{background:var(--air)}
    .clears{display:flex;gap:6px;overflow-x:auto;padding:2px 10px 10px;scrollbar-width:none}
    .clears::-webkit-scrollbar{display:none}
    .clears button{white-space:nowrap;min-height:40px;font-size:14px;color:var(--dim);background:var(--card)}.clears button.active{color:#fff;box-shadow:inset 0 0 0 1.5px var(--air)}
    .view{flex:1;overflow-y:auto;padding:8px 6px 16px;min-height:0}
    .grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(150px,1fr));gap:10px}
    .group{grid-column:1/-1;display:flex;align-items:center;gap:8px;font-size:13px;font-weight:600;color:var(--dim);margin:4px 8px 0}
    .group i{width:12px;height:12px;border-radius:4px;flex:none}
    .slide{padding:0;min-height:0;overflow:hidden;background:var(--panel);box-shadow:0 0 0 1px var(--line);text-align:left;position:relative;border-radius:10px;display:block;width:100%}
    .slide img{display:block;width:100%;background:#000}
    .slide span{display:flex;gap:6px;padding:4px 8px;font-size:12px;color:var(--dim);border-top:3px solid var(--c,#444)}
    .slide span em{font-style:normal;margin-left:auto;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
    .slide.live{box-shadow:0 0 0 3px var(--air)}.slide.live span{color:#fff}
    .slide.next{box-shadow:0 0 0 2px #fff}.slide:disabled{opacity:1}.slide.off{opacity:.35!important}
    .steps{display:grid;grid-template-columns:1fr 2fr;gap:8px;padding:10px 10px 4px}
    .steps button{min-height:60px;font-size:18px;font-weight:600}
    nav{display:grid;grid-auto-flow:column;grid-auto-columns:1fr;gap:4px;padding:6px 10px}
    nav button{background:none;color:var(--dim);font-size:14px;min-height:44px;padding:0}nav button.on{color:#fff;background:var(--raised)}
    h2{font-size:14px;color:var(--dim);margin:22px 8px 8px;font-weight:500}h2:first-child{margin-top:0}
    .row{display:flex;align-items:center;gap:8px;background:var(--card);border-radius:var(--r);padding:8px 10px 8px 14px;margin-bottom:6px;min-height:52px;width:100%;text-align:left}
    .row>.n{flex:1;min-width:0;overflow-wrap:anywhere}.row small{color:var(--dim);display:block}.row .v{font-variant-numeric:tabular-nums;font-weight:600}
    .row.on{box-shadow:inset 0 0 0 2px var(--air)}
    .stack{display:grid;gap:10px;padding:14px;margin-bottom:6px}.stack.on::before{display:none}.stack.on{box-shadow:inset 0 0 0 2px var(--air)}
    .pair{display:flex;gap:8px}.pair>*{flex:1}.pair>.v{flex:none}
    .icon{padding:0;width:44px;flex:none!important;display:grid;place-items:center}.icon svg{width:20px;height:20px;fill:currentColor}
    .tiles{display:grid;grid-template-columns:repeat(auto-fill,minmax(140px,1fr));gap:8px}
    .tiles button{min-height:56px;border-radius:var(--r);background:var(--card);text-align:left;overflow-wrap:anywhere}.tiles button[style]::before{content:"";display:inline-block;width:9px;height:9px;border-radius:50%;background:var(--c);margin-right:10px}
    .tiles button.on{box-shadow:inset 0 0 0 2px var(--air)}.tiles button.pick{box-shadow:inset 0 0 0 2px #fff}
    .empty{color:var(--dim);text-align:center;padding:32px 20px;display:grid;gap:6px;font-size:15px}.place{display:grid;gap:12px;justify-items:start;padding:4px 8px 12px}
    .chip{display:block;background:none;box-shadow:inset 0 0 0 1px var(--edge);font-size:14px}
    .toast{position:fixed;left:14px;right:14px;bottom:172px;background:#1d1d1d;border:1px solid var(--bad);color:var(--bad);border-radius:var(--r);padding:12px 14px;text-align:center;z-index:5}
    .login{margin:auto;padding:28px 20px 16px;width:min(380px,100% - 16px);display:grid;gap:14px;text-align:center}.login h1{font-size:20px}.login p{margin:0;color:var(--dim)}.login input{text-align:center;font-size:22px;letter-spacing:.12em}.login .bad{color:var(--bad);min-height:1.4em}
    input[type=range]{padding:0;border:0;min-height:32px;accent-color:#fff}
    @media (min-width:900px){.grid{grid-template-columns:repeat(auto-fill,minmax(210px,1fr))}}
    @media (max-height:480px) and (orientation:landscape){.top,.foot{display:flex;align-items:center}.top header{flex:none;max-width:45%;padding:8px 14px}.clears{padding:6px 10px}.foot>*{flex:1}.steps,nav{padding:6px 8px}.steps button{min-height:44px}header small{display:none}.toast{bottom:76px}}
    .stage{flex:1;display:grid;grid-template-rows:auto minmax(0,3fr) auto minmax(0,1fr) auto;gap:10px;padding:4px 10px;min-height:0}
    .bar{display:flex;flex-wrap:wrap;gap:6px 22px;align-items:baseline;font-variant-numeric:tabular-nums}.bar div small{color:var(--dim);font-size:13px;margin-right:6px}.bar div{font-size:22px;font-weight:600}.bar .clock{margin-left:auto}
    .fit{overflow:hidden;display:flex;flex-direction:column;align-items:center;justify-content:center;text-align:center;overflow-wrap:break-word;line-height:1.18;font-weight:600;min-height:0;text-wrap:balance}
    .fit.next{color:var(--dim);font-weight:500}.what{display:flex;gap:10px;color:var(--dim);font-size:15px;border-top:1px solid var(--line);padding-top:8px}.what b{color:#fff}.what span:last-of-type{margin-left:auto}.what button{min-height:32px;font-size:14px;padding:0 12px;margin:-6px 0}
    .note{background:#fff;color:#000;border-radius:var(--r);padding:10px 14px;font-size:22px;font-weight:600;text-align:center;overflow-wrap:anywhere}
    """##

    /// Signing in, the socket and small helpers. Text always goes in as text, never as markup: names of songs are not trusted.
    static let shared = ##"""
    'use strict';
    const app=document.getElementById('app');
    function h(tag,props,...kids){const e=document.createElement(tag);for(const[k,v]of Object.entries(props||{})){if(v==null||v===false)continue;if(k.startsWith('on'))e.addEventListener(k.slice(2),v);else if(k==='class')e.className=v;else if(k==='color')e.style.setProperty('--c',v);else if(k==='hidden'||k==='disabled')e[k]=!!v;else e.setAttribute(k,v===true?'':v)}e.append(...kids.flat().filter(k=>k!=null&&k!==false));return e}
    const icons={play:'M6 4l14 8-14 8z',pause:'M6 4h4v16H6zM14 4h4v16h-4z',reset:'M12 5V1L6 6l6 5V7a5 5 0 1 1-5 5H5a7 7 0 1 0 7-7z',stop:'M6 6h12v12H6z'};
    function icon(name){const s=document.createElementNS('http://www.w3.org/2000/svg','svg'),p=document.createElementNS('http://www.w3.org/2000/svg','path');s.setAttribute('viewBox','0 0 24 24');s.setAttribute('aria-hidden','true');p.setAttribute('d',icons[name]);s.append(p);return s}
    const state={role:null,live:null,clock:null,revision:null,online:false};
    let socket=null,delay=500,ask=0,onChange=()=>{};
    async function get(path){const r=await fetch('/api/v1/'+path);if(r.status===401){signedOut();throw new Error('Sign in again')}const o=await r.json();if(!r.ok)throw new Error(o.error||'This did not work');return o}
    function connect(){
      if(socket)return;
      const s=socket=new WebSocket('ws://'+location.host+'/api/v1/live');
      s.onopen=()=>{state.online=true;delay=500;onChange('online')};
      s.onmessage=e=>{const m=JSON.parse(e.data);
        if(m.topic==='reply'){if(!m.ok)toast(m.error)}
        else if(m.topic==='lists'){state.revision=m.data.revision;onChange('lists')}
        else{state[m.topic]=m.data;onChange(m.topic)}};
      s.onclose=async e=>{socket=null;state.online=false;onChange('online');if(e.code===4401)return signedOut();
        setTimeout(async()=>{try{const o=await(await fetch('/api/v1/hello')).json();if(o.role){state.role=o.role;connect()}else signedOut()}catch{connect()}},delay);delay=Math.min(delay*2,8000)};
    }
    function send(action,more){if(!socket||socket.readyState!==1)return toast('Not connected. Trying again…');socket.send(JSON.stringify({request:++ask,action,...more}))}
    let toastTimer;function toast(text){document.querySelector('.toast')?.remove();document.body.append(h('div',{class:'toast',role:'alert'},text));clearTimeout(toastTimer);toastTimer=setTimeout(()=>document.querySelector('.toast')?.remove(),3000)}
    function signedOut(message){state.role=null;login(message)}
    function deviceName(){const u=navigator.userAgent;return /iPhone/.test(u)?'iPhone':/iPad/.test(u)?'iPad':/Android/.test(u)?'Android phone':/Macintosh/.test(u)?'Mac browser':/Windows/.test(u)?'Windows browser':'Browser'}
    async function signIn(password){const r=await fetch('/api/v1/login',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({password,name:deviceName()})});const o=await r.json();if(!r.ok)throw new Error(o.error);state.role=o.role;start();connect()}
    function login(message){
      const field=h('input',{type:'text',name:'code',autocomplete:'off',autocapitalize:'characters',autocorrect:'off',spellcheck:'false','aria-label':'Code or password'}),bad=h('div',{class:'bad',role:'alert'},message||'');
      const go=h('button',{class:'main',type:'submit'},'Connect');
      app.replaceChildren(h('form',{class:'login panel',onsubmit:async e=>{e.preventDefault();if(!field.value.trim())return;go.disabled=true;bad.textContent='';try{await signIn(field.value.trim())}catch(x){bad.textContent=x.message;go.disabled=false;field.select()}}},h('h1',null,'Connect to Amvon'),h('p',null,'Enter the code shown on the Mac in Settings, Network.'),field,go,bad));field.focus();
    }
    let start=()=>{};
    async function begin(){
      const code=new URLSearchParams(location.hash.slice(1)).get('code');if(code)history.replaceState(null,'',location.pathname);
      try{const o=await(await fetch('/api/v1/hello')).json();state.role=o.role;if(o.role&&!code){start();connect()}else if(code)await signIn(code);else login()}catch(e){login(code?e.message:'The Mac does not answer. Check that both are on the same network.')}
    }

    """##

    static let remote = ##"""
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
      const l=state.live.layers,names={slide:'Slide',media:'Media',audio:'Audio',messages:'Messages',props:'Props',announcements:'Announcements',videoInput:'Video input'},any=Object.values(l).some(x=>x);
      parts.clears.replaceChildren(h('button',{class:any?'active':'',onclick:()=>send('clearAll')},'Clear all'),...Object.keys(names).map(k=>h('button',{class:l[k]?'active':'','aria-label':'Clear '+names[k].toLowerCase(),onclick:()=>send('clear',{layer:k})},names[k])),...(controls?.clearGroups||[]).filter(g=>g.name.toLowerCase()!=='all').map(g=>h('button',{onclick:()=>send('clearGroup',{id:g.id})},g.name)));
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
      if(!p){parts.view.replaceChildren(empty('No presentation yet','Open one in Library or show a slide on the Mac.'));const id=state.live?.slide?.presentation||state.live?.current;if(id)load(id);return}
      const grid=h('div',{class:'grid'});let group=null;
      for(const s of p.slides){
        if(s.group!==group){group=s.group;const dot=h('i');dot.style.background=s.color||'#555';grid.append(h('div',{class:'group'},dot,group||'Slides'))}
        const img=h('img',{src:`/api/v1/presentations/${p.id}/slides/${encodeURIComponent(s.slide)}/thumbnail?width=420&v=${s.version}`,loading:'lazy',alt:s.text||'Slide without text'});img.style.aspectRatio=p.width+'/'+p.height;
        grid.append(h('button',{class:'slide'+(s.enabled?'':' off'),color:s.color||'#555','data-at':s.position,'data-slide':s.slide,disabled:!control()||!s.enabled,onclick:()=>{follow=true;send('trigger',{presentation:p.id,slide:s.slide,position:s.position})}},img,h('span',null,String(s.position+1),h('em',null,s.label))));
      }
      parts.jump=h('button',{class:'chip',onclick:()=>{follow=true;load(state.live.slide.presentation)}},'Go to what is on air');parts.place=h('div',{class:'place'},h('h1',null,p.name),parts.jump);
      parts.view.replaceChildren(parts.place,grid);touched=0;mark(true);
    }
    function mark(jump){
      if(tab!=='slides'||!shown)return;const s=state.live?.slide,here=s&&s.presentation===shown.id;if(parts.place){parts.place.hidden=!!here;parts.jump.hidden=!s||!!here}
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
          box.append(h('h2',null,'Playlists'),...(p.playlists.length?p.playlists.map(x=>h('button',{class:'row',onclick:()=>{library=x;libraryView()}},h('div',{class:'n'},x.name),h('small',null,String(x.items.length)))):[empty('No playlists yet','Make one on the Mac.')]),h('h2',null,'Libraries'),...l.libraries.map(x=>h('button',{class:'row',onclick:()=>{library=x;libraryView()}},h('div',{class:'n'},x.name),h('small',null,String(x.count)))));
        }
      }catch(e){box.append(empty(e.message))}
    }
    const typed={};
    function tools(force){
      if(!force&&document.activeElement&&/INPUT|TEXTAREA/.test(document.activeElement.tagName)&&parts.view.contains(document.activeElement))return;
      const c=controls,l=state.live,can=control(),out=[];if(!c||!l){parts.view.replaceChildren(empty('Loading…'));if(!c)loadControls().then(()=>controls&&tab==='tools'&&state.live&&tools());return}
      const at=parts.view.scrollTop;
      for(const k of['media','audio'])if(l[k])out.push(player(k,l[k],can));
      if(out.length)out.unshift(h('h2',null,'Playing'));
      out.push(h('h2',null,'Timers'),...(c.timers.length?c.timers.map(t=>h('div',{class:'row'},h('div',{class:'n'},t.name),h('span',{class:'v','data-timer':t.id}),...(can?[['start','play','Start'],['stop','pause','Stop'],['reset','reset','Reset']].map(([d,i,n])=>h('button',{class:'icon','aria-label':n+' '+t.name,onclick:()=>send('timer',{id:t.id,do:d})},icon(i))):[]))):[empty('No timers yet','Add them on the Mac.')]));
      if(can){const text=h('textarea',{rows:2,placeholder:'Text for the people on stage','aria-label':'Stage message',oninput:e=>{typed.stage=e.target.value}});text.value=typed.stage??l.stageMessage;
        out.push(h('h2',null,'Stage message'),h('div',{class:'stack panel'},text,h('div',{class:'pair'},h('button',{disabled:!l.stageMessage,onclick:()=>{typed.stage='';text.value='';send('stageMessage',{text:''})}},'Clear'),h('button',{class:'main',onclick:()=>send('stageMessage',{text:text.value})},'Send to stage'))))}
      if(c.messages.length)out.push(h('h2',null,'Messages'),...c.messages.map(m=>{const on=l.messages.includes(m.id),fields=m.tokens.map(t=>{const key=m.id+t,f=h('input',{placeholder:t,'aria-label':t,oninput:e=>{typed[key]=e.target.value}});f.value=typed[key]||'';return[t,f]});
        return h('div',{class:'stack panel'+(on?' on':'')},h('div',null,m.name),...(can?[...fields.map(f=>f[1]),h('div',{class:'pair'},h('button',{disabled:!on,onclick:()=>send('hideMessage',{id:m.id})},'Hide'),h('button',{class:'main',onclick:()=>send('message',{id:m.id,tokens:Object.fromEntries(fields.map(([t,f])=>[t,f.value]))})},on?'Update':'Show'))]:[]))}));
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
    """##

    static let stage = ##"""
    const p={};
    start=()=>{
      p.timers=h('div',{class:'bar'});p.now=h('div',{class:'fit'});p.next=h('div',{class:'fit next'});p.what=h('div',{class:'what'});p.note=h('div',{class:'note',role:'status',hidden:true});
      app.replaceChildren(h('div',{class:'stage'},p.timers,p.now,p.what,p.next,p.note));tick();
    };
    let names={};
    onChange=what=>{
      if(!p.now||!state.role)return;
      if(what==='lists')get('controls').then(c=>{names=Object.fromEntries(c.timers.map(t=>[t.id,t.name]));tick()}).catch(()=>{});
      if(what==='clock')tick();
      if(what==='live'||what==='online'){
        const s=state.live?.slide;lines(p.now,!state.online?'Connecting…':s?s.text:'');lines(p.next,s?.nextText||'');
        p.what.replaceChildren(h('b',null,s?s.group||'Slide':'Nothing on air'),h('span',null,s?`${s.position+1} of ${s.total}`:''),h('span',null,s?(s.nextText?'Next below':'Last slide'):''),h('button',{onclick:()=>{location.href='/'}},'Back to remote'));
        p.note.textContent=state.live?.stageMessage||'';p.note.hidden=!state.live?.stageMessage;fit();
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
    """##
}
