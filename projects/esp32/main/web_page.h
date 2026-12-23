#pragma once

// The whole web interface: one page, the tabs fill themselves from the /api endpoints (web.h).
static const char kWebPage[] = R"html(<!DOCTYPE html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>rf32</title>
<style>
body{font-family:sans-serif;margin:0;background:#f3f4f6;color:#222}
nav{background:#1f6feb;padding:10px 16px}
nav b{color:#fff;font-size:1.2em;margin-right:16px}
nav button{background:none;border:0;color:#fff;opacity:.7;font-size:1em;cursor:pointer}
nav button.on{opacity:1;text-decoration:underline}
main{max-width:800px;margin:16px auto;background:#fff;padding:16px 20px;border-radius:6px}
td{padding:4px 16px 4px 0}td:first-child{color:#666}
label{display:block;margin-top:10px;font-size:.9em;color:#444}
input{width:100%;padding:6px;box-sizing:border-box;margin-top:2px}
.b{margin-top:14px;padding:8px 14px;background:#1f6feb;color:#fff;border:0;border-radius:4px;cursor:pointer}
pre{background:#111;color:#ddd;height:60vh;overflow:auto;padding:8px;font-size:12px;white-space:pre-wrap;word-break:break-all}
</style></head><body>
<nav><b>rf32</b><button data-t=status>Status</button><button data-t=settings>Settings</button><button data-t=console>Console</button><button data-t=update>Update</button></nav>
<main>
<section id=status><table id=st></table><button class=b onclick="send('/api/restart')">Restart</button></section>
<section id=settings><form id=form></form><button class=b onclick=save()>Save and restart</button></section>
<section id=console><pre id=log></pre><input id=cmd placeholder="Command, Enter to send: somfy 1A2B3C up, dump on, settings, {&quot;protocol&quot;:...}"></section>
<section id=update><p>Firmware image: <code>projects/esp32/build/rf32-esp32.bin</code></p><input type=file id=fw accept=.bin><button class=b onclick="send('/api/update',$('fw').files[0])">Update</button></section>
<p id=msg></p>
</main>
<script>
const $=id=>document.getElementById(id);
const get=(url,then)=>fetch(url).then(r=>r.json()).then(then);
const send=(url,body)=>{$('msg').textContent='...';fetch(url,{method:'POST',body:body||''}).then(r=>r.text()).then(t=>{$('msg').textContent=t;if(/restarting/.test(t))setTimeout(()=>location.reload(),8000)})};
let timer;
function show(tab){
  document.querySelectorAll('section').forEach(s=>s.hidden=s.id!=tab);
  document.querySelectorAll('nav button').forEach(b=>b.className=b.dataset.t==tab?'on':'');
  $('msg').textContent='';
  clearInterval(timer);
  if(tab=='status')get('/api/status',s=>{$('st').innerHTML='';for(const k in s){const r=$('st').insertRow();r.insertCell().textContent=k;r.insertCell().textContent=s[k]}});
  if(tab=='settings')get('/api/settings',fields=>{$('form').innerHTML='';for(const f of fields){const l=document.createElement('label'),i=document.createElement('input');
    l.textContent=f.label;i.name=f.key;i.value=f.value;if(f.secret){i.type='password';i.placeholder='unchanged'}l.append(i);$('form').append(l)}});
  if(tab=='console'){logs();timer=setInterval(logs,2000)}
}
function logs(){fetch('/api/logs').then(r=>r.text()).then(t=>{const l=$('log'),end=l.scrollTop+l.clientHeight>=l.scrollHeight-30;l.textContent=t;if(end)l.scrollTop=l.scrollHeight})}
function save(){send('/api/settings',[...$('form').elements].map(i=>i.name+'\t'+i.value).join('\n'))}
$('cmd').onkeydown=e=>{if(e.key=='Enter'&&e.target.value){send('/api/command',e.target.value);e.target.value='';setTimeout(logs,500)}};
document.querySelectorAll('nav button').forEach(b=>b.onclick=()=>show(b.dataset.t));
show('status');
</script></body></html>
)html";
