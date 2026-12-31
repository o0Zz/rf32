#pragma once

// The whole web interface: one page, the tabs fill themselves from the /api endpoints (web.h).
// Settings tabs come from the setting groups of web.cpp.
static const char kWebPage[] = R"html(<!DOCTYPE html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>rf32 Gateway</title>
<link rel=icon type="image/svg+xml" href="/favicon.svg">
<style>
:root{--bg:#f2f4f7;--card:#fff;--text:#1d2433;--muted:#6b7385;--line:#e3e6ec;--accent:#2563eb;--danger:#dc2626;--ok:#16a34a}
@media(prefers-color-scheme:dark){:root{--bg:#0f1218;--card:#181c24;--text:#e6e9ef;--muted:#8d95a6;--line:#2a303c;--accent:#4f8cff}}
*{box-sizing:border-box}
body{margin:0;font:15px/1.45 system-ui,-apple-system,Segoe UI,Roboto,sans-serif;background:var(--bg);color:var(--text)}
header{background:var(--card);border-bottom:1px solid var(--line);padding:12px 20px 0}
.top{display:flex;align-items:center;gap:12px;max-width:960px;margin:auto}
.logo{display:flex;align-items:center;gap:8px;font-weight:700;font-size:20px;color:var(--accent)}
.logo img{width:28px;height:28px}
#sub{color:var(--muted);font-size:13px}
nav{display:flex;gap:4px;overflow-x:auto;max-width:960px;margin:8px auto 0}
nav button{background:none;border:0;border-bottom:2px solid transparent;color:var(--muted);padding:8px 12px;font:inherit;cursor:pointer;white-space:nowrap}
nav button.on{color:var(--accent);border-bottom-color:var(--accent);font-weight:600}
main{max-width:960px;margin:20px auto;padding:0 16px}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(290px,1fr));gap:16px}
.card{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:16px 18px;margin-bottom:16px}
.card h3{margin:0 0 10px;font-size:14px;text-transform:uppercase;letter-spacing:.04em;color:var(--muted)}
table{width:100%;border-collapse:collapse}
td{padding:5px 0;border-top:1px solid var(--line);vertical-align:top;word-break:break-word}
tr:first-child td{border-top:0}
td:first-child{color:var(--muted);width:42%;padding-right:10px}
form{display:grid;grid-template-columns:repeat(auto-fill,minmax(260px,1fr));column-gap:20px}
form .check,form .btn{grid-column:1/-1;justify-self:start}
label{display:block;margin:12px 0 4px;font-size:13px;color:var(--muted)}
input[type=text],input[type=password],input[type=number]{width:100%;padding:8px 10px;border:1px solid var(--line);border-radius:6px;background:var(--bg);color:var(--text);font:inherit}
input:focus{outline:2px solid var(--accent);outline-offset:-1px}
.check{display:flex;align-items:center;gap:8px;color:var(--text);font-size:15px;margin-top:14px}
.check input{width:18px;height:18px;accent-color:var(--accent)}
.btn{padding:8px 16px;border:0;border-radius:6px;background:var(--accent);color:#fff;font:inherit;cursor:pointer;margin:14px 8px 0 0}
.btn.alt{background:var(--line);color:var(--text)}
.btn.danger{background:var(--danger)}
.note{color:var(--muted);font-size:13px;margin:10px 0 0}
.small{padding:4px 10px;margin:0 4px 0 0;font-size:13px}
td .btn{margin:2px 4px 2px 0}
.on-off td{vertical-align:middle;padding:0;height:38px}.on-off td:first-child{width:28px}.on-off td:last-child{text-align:right}.on-off .btn{margin:0}
select{padding:7px;border:1px solid var(--line);border-radius:6px;background:var(--bg);color:var(--text);font:inherit;width:100%}
pre{background:#0b0e13;color:#d5dae3;height:58vh;overflow:auto;padding:10px;margin:0;border-radius:8px;font:12px/1.4 ui-monospace,Consolas,monospace;white-space:pre-wrap;word-break:break-all}
.row{display:flex;gap:8px;margin-top:10px;align-items:center}.row input{flex:1;min-width:0}.row .btn{margin:0;white-space:nowrap}
table.list{margin-top:6px}
table.list td{vertical-align:middle;padding:6px 12px 6px 0;width:auto;color:var(--text);word-break:normal}
table.list tr:first-child td{color:var(--muted);font-size:13px;padding-bottom:4px}
table.list td:last-child{text-align:right;white-space:nowrap;padding-right:0}
table.list input,table.list select{width:auto;padding:4px 8px;margin-right:4px}
.mono{font-family:ui-monospace,Consolas,monospace}
progress{width:100%;height:10px;margin-top:12px}
#toast{position:fixed;bottom:20px;left:50%;transform:translateX(-50%);background:var(--text);color:var(--bg);padding:10px 18px;border-radius:8px;font-size:14px}
</style></head><body>
<header><div class=top><span class=logo><img src="/favicon.svg" alt="">rf32 Gateway</span><span id=sub></span></div><nav id=nav></nav></header>
<main id=main>
<section id=Status><div class=grid id=cards></div></section>
<section id=Protocols>
<div class=card><h3>Protocols</h3><p class=note>Only the enabled protocols are registered: received, sent, and reported to MQTT and the RFXCOM link. A radio starts when one of its protocols is enabled.</p>
<table class=on-off id=plist></table><button class=btn onclick=saveProtocols()>Save and restart</button></div>
<div class=card id=test hidden></div>
<div class=card id=somfy hidden><h3>Somfy RTS remotes</h3>
<p class=note>Each line is a virtual remote. To pair one with a motor: hold PROG on a remote already paired until the motor jogs, then press Prog here. Removing a remote does not unpair it from the motor.</p>
<table id=rts class=list></table>
<div class=row><input type=text id=rtsName placeholder="Name (gate, garage...)"><input type=text id=rtsAddress placeholder="Address hex (empty: new)" style="max-width:200px"><button class=btn onclick=addRemote()>Add</button></div></div>
<div class=card id=sauter hidden><h3>Sauter remotes</h3>
<p class=note>rf32 sends as a duplicate of a real remote: the heater takes its commands as if they came from that remote, and answers each one (confirmed mode). Press Learn, then a button on the remote near the gateway.</p>
<table id=stl class=list></table>
<div class=row><button class=btn id=learn onclick=learnSauter()>Learn a remote</button><span id=learnState class=note></span></div></div>
</section>
<section id=Console><div class=card><pre id=log></pre>
<div class=row><input type=text id=cmd placeholder="Command (Enter): somfy 1A2B3C up, arc C 3 on, settings, {&quot;protocol&quot;:...}">
<button class="btn alt" onclick="run('dump on')">Dump on</button><button class="btn alt" onclick="run('dump off')">Dump off</button></div>
<p class=note>Same commands as the USB console and MQTT &lt;topic&gt;/tx. "dump on" prints the raw pulses of every burst heard on 433 MHz.</p></div></section>
<section id=System>
<div class=card><h3>Firmware update</h3><input type=file id=fw accept=.bin><br><button class=btn onclick=upload()>Upload and restart</button>
<progress id=bar max=100 value=0 hidden></progress><p class=note>File: projects/esp32/build/rf32-esp32.bin</p></div>
<div class=card><h3>Maintenance</h3><button class="btn alt" onclick="confirm('Restart the gateway?')&&post('/api/restart')">Restart</button>
<button class="btn danger" onclick="confirm('Reset WiFi, MQTT, RFXCOM and hardware settings to their defaults? Somfy rolling codes are kept.')&&post('/api/reset')">Reset settings</button></div>
</section>
</main><div id=toast hidden></div>
<script>
const $=id=>document.getElementById(id);
const el=(tag,props,...kids)=>{const e=Object.assign(document.createElement(tag),props);e.append(...kids);return e};
const api=(url,options)=>fetch(url,options).then(r=>{if(!r.ok)throw r.statusText;return r});
let timer;
function toast(text,ms){$('toast').textContent=text;$('toast').hidden=!text;if(ms)setTimeout(()=>toast(''),ms)}
function done(text){toast(text);if(/restarting/.test(text))setTimeout(()=>location.reload(),9000)}
function post(url,body){toast('...');api(url,{method:'POST',body:body||''}).then(r=>r.text()).then(done).catch(e=>toast('Error: '+e,4000))}
function status(){api('/api/status').then(r=>r.json()).then(s=>{
  $('cards').replaceChildren(...Object.entries(s).map(([group,values])=>el('div',{className:'card'},el('h3',{textContent:group}),
    el('table',{},...Object.entries(values).map(([k,v])=>el('tr',{},el('td',{textContent:k}),el('td',{textContent:v})))))));
  $('sub').textContent=s.Network.Hostname+' \u00b7 '+s.Network.IP})}
function logs(){api('/api/logs').then(r=>r.text()).then(t=>{const l=$('log'),end=l.scrollTop+l.clientHeight>=l.scrollHeight-30;l.textContent=t;if(end)l.scrollTop=l.scrollHeight})}
function run(line){api('/api/command',{method:'POST',body:line}).then(()=>setTimeout(logs,300))}
const hex=n=>Number(n).toString(16).toUpperCase();
async function send(line){await api('/api/command',{method:'POST',body:line});
  const tx=(await api('/api/logs').then(r=>r.text())).split('\n').filter(l=>/ (TX|Somfy|Sauter)[ :]/.test(l)).pop();
  toast(tx?tx.replace(/^.*?: /,''):'sent',4000)}
function protocols(){api('/api/protocols').then(r=>r.json()).then(list=>{
  list.sort((a,b)=>a.name.localeCompare(b.name));
  $('plist').replaceChildren(...list.map(p=>el('tr',{},el('td',{},el('input',{type:'checkbox',checked:p.enabled,value:p.id})),
    el('td',{textContent:p.name}),el('td',{textContent:p.mhz.toFixed(2)+' MHz'}),
    el('td',{},p.enabled&&p.commands.length?el('button',{className:'btn alt small',textContent:'Test',onclick:()=>testForm(p)}):''))));
  const rts=list.find(p=>p.name=='somfy_rts');$('somfy').hidden=!rts.enabled;if(rts.enabled)remotes();
  const st=list.find(p=>p.name=='sauter');$('sauter').hidden=!st.enabled;if(st.enabled)heaters()})}
function saveProtocols(){let off=0n;for(const i of $('plist').querySelectorAll('input'))if(!i.checked)off|=1n<<BigInt(i.value);
  api('/api/command',{method:'POST',body:'protocols '+off.toString(16)}).then(()=>post('/api/restart'))}
function input(label,props){const i=el('input',props);return[i,el('div',{},el('label',{textContent:label}),i)]}
function testForm(p){
  const card=$('test'),f=el('form',{onsubmit:e=>e.preventDefault()}),get={};
  const [address,a]=input(`Address, hex (${hex(p.minAddress)} to ${hex(p.maxAddress)})`,{type:'text',value:hex(p.minAddress)});f.append(a);
  if(p.maxUnit){const [u,d]=input(`Unit (${p.minUnit} to ${p.maxUnit})`,{type:'number',min:p.minUnit,max:p.maxUnit,value:p.minUnit});get.unit=()=>+u.value;f.append(d)}
  if(p.commands.includes('set_heater')){const m=el('select',{},...['off','comfort','eco','boost'].map(x=>el('option',{textContent:x})));
    const [t,d]=input('Setpoint (C)',{type:'number',step:'0.5',value:20});
    get.mode=()=>m.value;get.setpoint=()=>+t.value;f.append(el('div',{},el('label',{textContent:'Mode'}),m),d)}
  if(p.commands.includes('raw')){const [r,d]=input('Raw code (protocol specific)',{type:'number',min:0,max:255,value:1});get.raw=()=>+r.value;f.append(d)}
  const buttons=el('div',{style:'grid-column:1/-1'});
  for(const c of p.commands)buttons.append(el('button',{className:'btn',textContent:c=='set_heater'?'Send':c,onclick:()=>{
    const m={protocol:p.name,address:'0x'+address.value,command:c};
    for(const k in get)if(k!='raw'||c=='raw')m[k]=get[k]();
    send(JSON.stringify(m))}}));
  f.append(buttons);
  card.replaceChildren(el('h3',{textContent:'Test '+p.name}),f);card.hidden=false;card.scrollIntoView({behavior:'smooth'})}
function remotes(){api('/api/somfy').then(r=>r.json()).then(list=>{
  $('rts').replaceChildren(list.length?el('tr',{},...['Name','Address','Next code',''].map(t=>el('td',{textContent:t}))):el('tr',{},el('td',{className:'note',style:'text-align:left',textContent:'No remote yet'})),
    ...list.map(r=>el('tr',{},el('td',{textContent:r.name||'-'}),el('td',{className:'mono',textContent:r.address}),el('td',{textContent:r.next}),
      el('td',{},...['up','stop','down','prog'].map(c=>el('button',{className:'btn alt small',textContent:c=='stop'?'my':c,
        onclick:()=>send(`somfy ${r.address} ${c}`).then(remotes)})),
        el('button',{className:'btn danger small',textContent:'remove',onclick:()=>confirm(`Remove ${r.name||r.address}?`)&&send('somfy remove '+r.address).then(remotes)})))))})}
function heaters(){return api('/api/sauter').then(r=>r.json()).then(d=>{
  $('learn').disabled=d.learning;$('learnState').textContent=d.learning?'Learning: press a button on the remote...':'';
  $('stl').replaceChildren(d.remotes.length?el('tr',{},...['Name','Remote','Heater','Confirmed',''].map(t=>el('td',{textContent:t}))):el('tr',{},el('td',{className:'note',style:'text-align:left',textContent:'No remote yet'})),
    ...d.remotes.map(r=>{const m=el('select',{},...['comfort','eco','boost','off'].map(x=>el('option',{textContent:x}))),
      t=el('input',{type:'number',step:'0.5',min:12,max:30,value:20,style:'width:70px'});
      return el('tr',{},el('td',{},el('input',{type:'text',value:r.name,placeholder:'name',style:'width:140px',onchange:e=>send(`sauter name ${r.remote} ${e.target.value}`)})),
        el('td',{className:'mono',textContent:r.remote}),el('td',{className:'mono',textContent:r.heater}),el('td',{textContent:r.state}),
        el('td',{},m,t,el('button',{className:'btn alt small',textContent:'send',onclick:()=>send(`sauter ${r.remote} ${m.value} ${t.value}`).then(()=>setTimeout(heaters,1500))}),
          el('button',{className:'btn danger small',textContent:'remove',onclick:()=>confirm(`Remove ${r.name||r.remote}?`)&&send('sauter remove '+r.remote).then(heaters)})))}));
  return d})}
async function learnSauter(){await send('sauter learn');
  for(let i=0;i<35;i++){await new Promise(r=>setTimeout(r,2000));const d=await heaters();
    if(!d.learning){toast(+('0x'+d.learned)?`Remote ${d.learned} learned`:'No remote heard',4000);return}}}
function addRemote(){send(`somfy add ${$('rtsAddress').value.trim()||'new'} ${$('rtsName').value.trim()}`).then(remotes);$('rtsName').value=$('rtsAddress').value=''}
function show(tab){
  if(!$(tab))tab='Status';
  history.replaceState(null,'','#'+tab);
  document.querySelectorAll('section').forEach(s=>s.hidden=s.id!=tab);
  document.querySelectorAll('nav button').forEach(b=>b.className=b.textContent==tab?'on':'');
  clearInterval(timer);
  if(tab=='Status'){status();timer=setInterval(status,5000)}
  if(tab=='Console'){logs();timer=setInterval(logs,2000)}
  if(tab=='Protocols')protocols();
}
function field(f){
  const input=el('input',{name:f.key,value:f.value,type:{p:'password',n:'number',b:'checkbox'}[f.type]||'text'});
  if(f.type=='p')input.placeholder='unchanged';
  if(f.type=='b'){input.checked=f.value=='1';return el('label',{className:'check'},input,f.label)}
  return el('div',{},el('label',{textContent:f.label}),input)}
function settings(group,fields){
  const form=el('form',{onsubmit:e=>{e.preventDefault();post('/api/settings',[...form.elements].filter(i=>i.name)
    .map(i=>i.name+'\t'+(i.type=='checkbox'?(i.checked?'1':'0'):i.value)).join('\n'))}},...fields.map(field),
    el('button',{className:'btn',textContent:'Save and restart'}));
  return el('section',{id:group},el('div',{className:'card'},el('h3',{textContent:group}),form))}
api('/api/settings').then(r=>r.json()).then(fields=>{
  const groups=[...new Set(fields.map(f=>f.group))];
  $('Console').before(...groups.map(g=>settings(g,fields.filter(f=>f.group==g))));
  $('nav').append(...['Status',...groups,'Protocols','Console','System'].map(t=>el('button',{textContent:t,onclick:()=>show(t)})));
  show(location.hash.slice(1));
});
$('cmd').onkeydown=e=>{if(e.key=='Enter'&&e.target.value){run(e.target.value);e.target.value=''}};
function upload(){
  const file=$('fw').files[0];if(!file)return toast('Choose a .bin file',3000);
  const xhr=new XMLHttpRequest(),bar=$('bar');bar.hidden=false;
  xhr.upload.onprogress=e=>{bar.value=100*e.loaded/e.total;toast('Uploading '+Math.round(bar.value)+' %')};
  xhr.onload=()=>done(xhr.responseText);xhr.onerror=()=>toast('Upload failed',4000);
  xhr.open('POST','/api/update');xhr.send(file)}
</script></body></html>
)html";

// Icon of the gateway: an antenna sending waves. Browser tab (/favicon.svg) and page header.
static const char kFavicon[] = R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64">
<rect width="64" height="64" rx="14" fill="#2563eb"/>
<g fill="none" stroke="#fff" stroke-width="5" stroke-linecap="round">
<path d="M20.4 18.2A18 18 0 0 0 20.4 45.8M43.6 18.2A18 18 0 0 1 43.6 45.8"/>
<path d="M26.2 25.1A9 9 0 0 0 26.2 38.9M37.8 25.1A9 9 0 0 1 37.8 38.9"/>
<path d="M32 32V54"/>
</g>
<circle cx="32" cy="32" r="5" fill="#fff"/>
</svg>)svg";
