#pragma once

// The whole web interface: one page, the tabs fill themselves from the /api endpoints (web.h).
// Settings tabs come from the setting groups of web.cpp.
static const char kWebPage[] = R"html(<!DOCTYPE html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>rf32</title>
<style>
:root{--bg:#f2f4f7;--card:#fff;--text:#1d2433;--muted:#6b7385;--line:#e3e6ec;--accent:#2563eb;--danger:#dc2626;--ok:#16a34a}
@media(prefers-color-scheme:dark){:root{--bg:#0f1218;--card:#181c24;--text:#e6e9ef;--muted:#8d95a6;--line:#2a303c;--accent:#4f8cff}}
*{box-sizing:border-box}
body{margin:0;font:15px/1.45 system-ui,-apple-system,Segoe UI,Roboto,sans-serif;background:var(--bg);color:var(--text)}
header{background:var(--card);border-bottom:1px solid var(--line);padding:12px 20px 0}
.top{display:flex;align-items:baseline;gap:12px;max-width:960px;margin:auto}
.logo{font-weight:700;font-size:20px;color:var(--accent)}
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
pre{background:#0b0e13;color:#d5dae3;height:58vh;overflow:auto;padding:10px;margin:0;border-radius:8px;font:12px/1.4 ui-monospace,Consolas,monospace;white-space:pre-wrap;word-break:break-all}
.row{display:flex;gap:8px;margin-top:10px}.row input{flex:1}.row .btn{margin:0}
progress{width:100%;height:10px;margin-top:12px}
#toast{position:fixed;bottom:20px;left:50%;transform:translateX(-50%);background:var(--text);color:var(--bg);padding:10px 18px;border-radius:8px;font-size:14px}
</style></head><body>
<header><div class=top><span class=logo>rf32</span><span id=sub></span></div><nav id=nav></nav></header>
<main id=main>
<section id=Status><div class=grid id=cards></div></section>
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
function show(tab){
  if(!$(tab))tab='Status';
  history.replaceState(null,'','#'+tab);
  document.querySelectorAll('section').forEach(s=>s.hidden=s.id!=tab);
  document.querySelectorAll('nav button').forEach(b=>b.className=b.textContent==tab?'on':'');
  clearInterval(timer);
  if(tab=='Status'){status();timer=setInterval(status,5000)}
  if(tab=='Console'){logs();timer=setInterval(logs,2000)}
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
  $('nav').append(...['Status',...groups,'Console','System'].map(t=>el('button',{textContent:t,onclick:()=>show(t)})));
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
