'use strict';
const app=document.getElementById('app');
function h(tag,props,...kids){const e=document.createElement(tag);for(const[k,v]of Object.entries(props||{})){if(v==null||v===false)continue;if(k.startsWith('on'))e.addEventListener(k.slice(2),v);else if(k==='class')e.className=v;else if(k==='color')e.style.setProperty('--c',v);else if(k==='hidden'||k==='disabled')e[k]=!!v;else e.setAttribute(k,v===true?'':v)}e.append(...kids.flat().filter(k=>k!=null&&k!==false));return e}
const icons={play:'M6 4l14 8-14 8z',pause:'M6 4h4v16H6zM14 4h4v16h-4z',reset:'M12 5V1L6 6l6 5V7a5 5 0 1 1-5 5H5a7 7 0 1 0 7-7z',stop:'M6 6h12v12H6z',screen:'M3 4h18v13H3zM8 19h8v2H8z'};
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
  app.replaceChildren(h('form',{class:'login panel',onsubmit:async e=>{e.preventDefault();if(!field.value.trim())return;go.disabled=true;bad.textContent='';try{await signIn(field.value.trim())}catch(x){bad.textContent=x.message;go.disabled=false;field.select()}}},h('h1',null,'Connect to Amvon'),h('p',null,'Enter the code shown on the computer in Settings, Network.'),field,go,bad));field.focus();
}
let start=()=>{};
async function begin(){
  const code=new URLSearchParams(location.hash.slice(1)).get('code');if(code)history.replaceState(null,'',location.pathname);
  try{const o=await(await fetch('/api/v1/hello')).json();state.role=o.role;if(o.role&&!code){start();connect()}else if(code)await signIn(code);else login()}catch(e){login(code?e.message:'The computer does not answer. Check that both are on the same network.')}
}

