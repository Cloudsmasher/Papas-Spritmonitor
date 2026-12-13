// Webseite des Spritmonitors (eine Seite, Daten per JSON-API)
#pragma once

static const char PORTAL_HTML[] = R"HTML(<!DOCTYPE html>
<html lang="de"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Papas Spritmonitor</title>
<style>
:root{--g:#1e8c3c;--r:#c81e1e;--b:#1e46b4;--y:#ebc800;--bg:#f4f4f0}
*{box-sizing:border-box}body{margin:0;font:16px/1.45 -apple-system,system-ui,Segoe UI,Roboto,sans-serif;background:var(--bg);color:#141414}
header{background:#141414;color:#fff;padding:14px 18px;display:flex;justify-content:space-between;align-items:baseline}
header b{font-size:19px}header small{opacity:.7}
main{max-width:560px;margin:0 auto;padding:14px}
.tabs{display:flex;gap:6px;margin-bottom:12px}.tabs button{flex:1;background:#fff;color:#141414;border:2px solid #141414;padding:9px 4px;font-weight:600}
.tabs button.on{background:#141414;color:#fff}
.card{background:#fff;border-radius:12px;padding:16px;margin-bottom:14px;box-shadow:0 1px 3px #0002}
h2{font-size:18px;margin:0 0 10px}label{display:block;font-weight:600;margin:12px 0 4px}
input,select{width:100%;padding:11px;font-size:16px;border:1.5px solid #999;border-radius:8px;background:#fff}
input[type=checkbox]{width:auto;margin-right:8px;transform:scale(1.3)}
.row{display:flex;gap:10px}.row>*{flex:1}
button{background:var(--g);color:#fff;border:0;border-radius:10px;padding:13px 16px;font-size:17px;font-weight:700;width:100%;margin-top:14px;cursor:pointer}
button.sec{background:#fff;color:#141414;border:2px solid #141414}button.red{background:var(--r)}
button:disabled{opacity:.5}
.hint{font-size:14px;color:#555;margin-top:4px}
.msg{padding:12px;border-radius:8px;margin-top:12px;display:none}.msg.ok{background:#e3f4e8;border-left:5px solid var(--g)}
.msg.err{background:#fbe6e6;border-left:5px solid var(--r)}.msg.info{background:#fff7cc;border-left:5px solid var(--y)}
.bar{height:14px;background:#ddd;border-radius:7px;overflow:hidden;margin-top:10px;display:none}.bar div{height:100%;width:0;background:var(--g);transition:width .3s}
details summary{cursor:pointer;font-weight:700;padding:10px 0}
.big{font-size:20px;padding:16px}
.hide{display:none}
label.chk{font-weight:400;margin:6px 0}
footer{text-align:center;font-size:13px;color:#666;padding:6px 14px 28px}
footer b{color:#1e8c3c}
</style></head><body>
<header><b>Papas Spritmonitor</b><small id="ver"></small></header>
<main>

<!-- Vereinfachte Ansicht im Geschenkmodus -->
<div id="simple" class="hide">
 <div class="card"><h2>Mit deinem WLAN verbinden</h2>
  <p class="hint">Wähle dein WLAN und gib das Passwort ein. Alles andere ist schon eingestellt.</p>
  <label for="s_ssid">WLAN</label><select id="s_ssid"></select>
  <input id="s_ssid_m" class="hide" placeholder="WLAN-Name eingeben" style="margin-top:8px">
  <label for="s_pass">WLAN-Passwort</label><input id="s_pass" type="password" autocomplete="off">
  <button class="big" onclick="simpleConnect()">Verbinden</button>
  <div id="s_msg" class="msg"></div>
 </div>
 <details id="adv"><summary>Erweitert</summary><div id="advbox"></div></details>
</div>

<div id="full">
 <div class="tabs"><button id="t_set" class="on" onclick="tab('set')">Einstellungen</button>
 <button id="t_upd" onclick="tab('upd')">Update</button><button id="t_gift" onclick="tab('gift')">Geschenkmodus</button></div>

 <div id="p_set"><div class="card"><h2>Einstellungen</h2>
  <label for="ssid">WLAN</label><select id="ssid"></select>
  <input id="ssid_m" class="hide" placeholder="WLAN-Name eingeben" style="margin-top:8px">
  <button class="sec" style="margin-top:8px;padding:8px" onclick="scan(1)">WLAN-Liste neu laden</button>
  <label for="pass">WLAN-Passwort</label><input id="pass" type="password" autocomplete="off">
  <div class="hint" id="pass_h"></div>
  <label for="key">Tankerkönig-API-Key (optional)</label><input id="key" autocomplete="off" placeholder="xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx">
  <div class="hint" id="key_h"></div>
  <label for="loc">Postleitzahl oder Adresse</label><input id="loc" placeholder="z. B. 01067 oder Hauptstraße 1, Dresden">
  <div class="hint" id="loc_h"></div>
  <label for="rad">Umkreis (km)</label><input id="rad" type="number" min="1" max="25">
  <label>Spritsorten</label>
  <label class="chk"><input type="checkbox" id="f0">Super E5</label>
  <label class="chk"><input type="checkbox" id="f1">Super E10</label>
  <label class="chk"><input type="checkbox" id="f2">Diesel</label>
  <div class="hint">Mit den Pfeiltasten am Display schaltest du zwischen den ausgewählten Sorten um (mittlere Taste = nächste, linke Taste = vorherige). Super E5 wird immer zuerst angezeigt.</div>
  <label for="lay">Ansicht</label><select id="lay"><option value="0">Klassisch</option><option value="1">Modern</option></select>
  <div class="hint">Klassisch: schlichte Liste. Modern: Karten mit großen Preisen und Wetterkachel. Beide zeigen dieselben Informationen.</div>
  <label for="intv">Aktualisieren alle</label><select id="intv"><option value="15">15 Minuten</option><option value="30">30 Minuten</option><option value="60">60 Minuten</option></select>
  <label><input type="checkbox" id="night">Nachtpause (keine Updates)</label>
  <label><input type="checkbox" id="cz">Tschechien-Vergleich (Tank ONO) anzeigen</label>
  <div class="hint" id="cz_h"></div>
  <div class="row"><div><label for="nfrom">von</label><input id="nfrom" type="time"></div><div><label for="nto">bis</label><input id="nto" type="time"></div></div>
  <div id="adm_new"><label for="adm">Admin-Passwort festlegen (für den Geschenkmodus)</label><input id="adm" type="password" autocomplete="new-password" placeholder="mind. 6 Zeichen">
  <div class="hint">Nur einmal nötig. Ohne Admin-Passwort bleibt der Reiter „Geschenkmodus" gesperrt.</div></div>
  <details><summary>Erweitert</summary><label for="repo">GitHub-Repo für Updates (benutzer/repo)</label><input id="repo" placeholder="Standard"></details>
  <button onclick="save()">Speichern</button>
  <div id="msg" class="msg"></div>
  <button id="fin" class="hide" onclick="finish()">Fertig – Display aktualisieren</button>
 </div></div>

 <div id="p_upd" class="hide"><div class="card"><h2>Firmware-Update</h2>
  <p>Installiert: <b id="u_cur"></b></p>
  <button onclick="otaCheck()">Nach Updates suchen</button>
  <div id="u_msg" class="msg"></div>
  <button id="u_inst" class="hide" onclick="otaInstall()">Jetzt installieren</button>
  <div class="bar" id="u_bar"><div></div></div>
 </div>
 <div class="card"><h2>Firmware-Datei hochladen</h2>
  <p class="hint">Datei <b>firmware.bin</b> aus Downloads, WhatsApp oder Mail auswählen.</p>
  <input type="file" id="f_bin" accept=".bin,application/octet-stream">
  <button onclick="upload()">Hochladen und installieren</button>
  <div id="f_msg" class="msg"></div><div class="bar" id="f_bar"><div></div></div>
 </div></div>

 <div id="p_gift" class="hide"><div class="card"><h2>Geschenkmodus</h2>
  <div id="g_lock"><p id="g_noadm" class="hide">Bitte zuerst unter „Einstellungen" ein Admin-Passwort festlegen.</p>
   <div id="g_login"><label for="g_pw">Admin-Passwort</label><input id="g_pw" type="password">
   <button onclick="login()">Entsperren</button></div></div>
  <div id="g_form" class="hide">
   <p class="hint">Beim Aktivieren werden nur die WLAN-Zugangsdaten sowie Trend- und Tagestief-Daten gelöscht. <b>Der API-Key bleibt gespeichert</b>, ebenso Ort, Sorte, Intervall, Nachtpause und Admin-Passwort.</p>
   <label for="g1">Grußtext Zeile 1</label><input id="g1" maxlength="40">
   <label for="g2">Grußtext Zeile 2</label><input id="g2" maxlength="80">
   <label for="gap">Name des Einrichtungs-WLANs</label><input id="gap" maxlength="32">
   <label for="gpw">Passwort des Einrichtungs-WLANs</label><input id="gpw" maxlength="63">
   <div class="hint">Mindestens 8 Zeichen. Steht im Klartext auf dem Display.</div>
   <button class="sec" onclick="giftSave()">Texte speichern</button>
   <label for="gword">Zur Sicherheit <b>GESCHENK</b> eintippen</label><input id="gword" autocomplete="off" autocapitalize="characters">
   <label><input type="checkbox" id="gchk">Ich weiß, dass die WLAN-Daten gelöscht werden</label>
   <button class="red" onclick="gift()">Geschenkmodus aktivieren</button>
   <div id="g_msg" class="msg"></div>
  </div>
 </div></div>
</div>
</main>
<footer>© 2026 Papas Spritmonitor · Entstanden aus einer <b>Super-Idee von Nino</b></footer>
<script>
let C={},TOK='',busy=false;
const $=id=>document.getElementById(id);
async function J(u,o){const r=await fetch(u,o);return r.json()}
function P(u,d){return J(u,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams(d)})}
function msg(id,t,k){const e=$(id);e.className='msg '+(k||'info');e.style.display=t?'block':'none';e.innerHTML=t}
function tab(t){for(const x of['set','upd','gift']){$('p_'+x).classList.toggle('hide',x!=t);$('t_'+x).classList.toggle('on',x==t)}}
function hm(m){return String(Math.floor(m/60)).padStart(2,'0')+':'+String(m%60).padStart(2,'0')}
function mh(s){const p=s.split(':');return +p[0]*60+ +p[1]}
function esc(s){return String(s).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]))}
async function load(){
 C=await J('/api/config');
 $('ver').textContent='Version '+C.version;$('u_cur').textContent=C.version;
 $('pass_h').textContent=C.hasPass?'Gespeichert – leer lassen, um es zu behalten.':'';
 $('key_h').textContent=C.hasKey?'Gespeichert – leer lassen, um ihn zu behalten.':'Optional – ohne Key startet das Display, zeigt aber keine Preise. Kostenlos unter creativecommons.tankerkoenig.de';
 $('loc').value=C.location;$('loc_h').textContent=C.geoOk?('Gefunden: '+C.place):'';
 $('rad').value=C.radius;for(let i=0;i<3;i++)$('f'+i).checked=!!(C.fuelMask&(1<<i));$('intv').value=C.interval;$('lay').value=C.layout||0;
 $('night').checked=C.night;$('cz').checked=C.cz;$('cz_h').textContent=C.onoStatus||'';$('nfrom').value=hm(C.nightFrom);$('nto').value=hm(C.nightTo);
 $('repo').value=C.repo;$('adm_new').classList.toggle('hide',C.hasAdmin);
 $('g_noadm').classList.toggle('hide',C.hasAdmin);$('g_login').classList.toggle('hide',!C.hasAdmin);
 if(C.mode=='gift'){$('simple').classList.remove('hide');$('advbox').appendChild($('full'));}
 scan(0);
}
function fillSel(sel,man,list){
 const cur=C.ssid;sel.innerHTML='';
 for(const n of list){const o=document.createElement('option');o.value=o.textContent=n.ssid;o.textContent=n.ssid+(n.rssi>-60?' ●●●':n.rssi>-75?' ●●':' ●');sel.appendChild(o)}
 if(cur&&!list.find(n=>n.ssid==cur)){const o=document.createElement('option');o.value=cur;o.textContent=cur+' (gespeichert)';sel.prepend(o)}
 const o=document.createElement('option');o.value='__m';o.textContent='Anderes WLAN …';sel.appendChild(o);
 if(cur)sel.value=cur;
 sel.onchange=()=>man.classList.toggle('hide',sel.value!='__m');man.classList.toggle('hide',sel.value!='__m');
}
async function scan(r){
 const s=await J('/api/scan'+(r?'?refresh=1':''));
 if(s.scanning){setTimeout(()=>scan(0),1500)}
 fillSel($('ssid'),$('ssid_m'),s.list||[]);fillSel($('s_ssid'),$('s_ssid_m'),s.list||[]);
}
function ssidOf(sel,man){return $(sel).value=='__m'?$(man).value.trim():$(sel).value}
async function save(){
 const d={ssid:ssidOf('ssid','ssid_m'),pass:$('pass').value,key:$('key').value.trim(),loc:$('loc').value.trim(),
  rad:$('rad').value,cz:$('cz').checked?1:0,fmask:($('f0').checked?1:0)|($('f1').checked?2:0)|($('f2').checked?4:0),intv:$('intv').value,lay:$('lay').value,night:$('night').checked?1:0,
  nfrom:mh($('nfrom').value||'22:00'),nto:mh($('nto').value||'06:00'),adm:$('adm').value,repo:$('repo').value.trim()};
 msg('msg','Speichere …');$('fin').classList.add('hide');
 const r=await P('/api/save',d);
 if(!r.ok){msg('msg',esc(r.error),'err');return}
 poll('msg');
}
async function simpleConnect(){
 const d={ssid:ssidOf('s_ssid','s_ssid_m'),pass:$('s_pass').value,simple:1};
 if(!d.ssid){msg('s_msg','Bitte ein WLAN auswählen.','err');return}
 msg('s_msg','Verbinde mit „'+esc(d.ssid)+'" … Das Handy kann dabei kurz die Verbindung verlieren.');
 const r=await P('/api/save',d);
 if(!r.ok){msg('s_msg',esc(r.error),'err');return}
 poll('s_msg');
}
async function poll(id){
 let s;try{s=await J('/api/status')}catch(e){setTimeout(()=>poll(id),2000);return}
 if(s.state=='busy'){msg(id,esc(s.message));setTimeout(()=>poll(id),1500);return}
 if(s.state=='fail'){msg(id,esc(s.message),'err');return}
 if(s.state=='done'){msg(id,esc(s.message),'ok');return}
 if(s.state=='ok'){let t=esc(s.message);if(s.place)t+='<br>Ort: <b>'+esc(s.place)+'</b>';if(s.display)t+='<br><small>'+esc(s.display)+'</small>';
  msg(id,t,'ok');if(id=='msg')$('fin').classList.remove('hide');C=await J('/api/config');$('pass_h').textContent=C.hasPass?'Gespeichert – leer lassen, um es zu behalten.':'';$('adm_new').classList.toggle('hide',C.hasAdmin);$('g_noadm').classList.toggle('hide',C.hasAdmin);$('g_login').classList.toggle('hide',!C.hasAdmin)}
}
async function finish(){
 $('fin').classList.add('hide');
 await P('/api/finish',{});
 msg('msg','Das Display aktualisiert sich jetzt, das dauert ca. 30 Sekunden. Die Seite wird danach nicht mehr erreichbar sein.','ok');
}
async function otaCheck(){
 msg('u_msg','Suche nach Updates …');$('u_inst').classList.add('hide');
 const r=await P('/api/ota/check',{});
 if(!r.ok){msg('u_msg',esc(r.error),'err');return}
 if(!r.newer){msg('u_msg','Du hast bereits die neueste Version ('+esc(r.version)+').','ok');return}
 msg('u_msg','Neue Version <b>'+esc(r.version)+'</b> verfügbar.<br>'+esc(r.notes||''),'info');$('u_inst').classList.remove('hide');
}
async function otaInstall(){
 if(!confirm('Update jetzt installieren? Das Display startet danach neu.'))return;
 $('u_inst').classList.add('hide');
 const r=await P('/api/ota/install',{});
 if(!r.ok){msg('u_msg',esc(r.error),'err');return}
 $('u_bar').style.display='block';otaPoll();
}
async function otaPoll(){
 let s;try{s=await J('/api/ota/progress')}catch(e){setTimeout(otaPoll,2000);return}
 $('u_bar').firstElementChild.style.width=s.progress+'%';msg('u_msg',esc(s.status),s.failed?'err':'info');
 if(s.done){msg('u_msg','Update installiert. Das Display startet neu und lädt die Preise – das dauert ca. 1 Minute.','ok');return}
 if(!s.failed)setTimeout(otaPoll,1000);
}
function upload(){
 const f=$('f_bin').files[0];if(!f){msg('f_msg','Bitte zuerst eine Datei auswählen.','err');return}
 if(!f.name.toLowerCase().endsWith('.bin')){msg('f_msg','Das ist keine .bin-Datei.','err');return}
 if(!confirm('Firmware „'+f.name+'" installieren?'))return;
 const x=new XMLHttpRequest();x.open('POST','/api/ota/upload?size='+f.size);
 $('f_bar').style.display='block';
 x.upload.onprogress=e=>{if(e.lengthComputable)$('f_bar').firstElementChild.style.width=(e.loaded*100/e.total)+'%'};
 x.onload=()=>{let r={};try{r=JSON.parse(x.responseText)}catch(e){}
  if(r.ok)msg('f_msg','Installiert. Das Display startet neu und lädt die Preise – das dauert ca. 1 Minute.','ok');else msg('f_msg',esc(r.error||'Fehler beim Hochladen'),'err')};
 x.onerror=()=>msg('f_msg','Verbindung unterbrochen.','err');
 const fd=new FormData();fd.append('firmware',f,f.name);x.send(fd);msg('f_msg','Lade hoch …');
}
async function login(){
 const r=await P('/api/admin/login',{pw:$('g_pw').value});
 if(!r.ok){alert(r.error);return}
 TOK=r.token;$('g_lock').classList.add('hide');$('g_form').classList.remove('hide');
 $('g1').value=r.g1;$('g2').value=r.g2;$('gap').value=r.apSsid;$('gpw').value=r.apPass;
}
function giftData(){return{token:TOK,g1:$('g1').value,g2:$('g2').value,apssid:$('gap').value.trim(),appass:$('gpw').value}}
async function giftSave(){const r=await P('/api/gift/texts',giftData());msg('g_msg',r.ok?'Gespeichert.':esc(r.error),r.ok?'ok':'err')}
async function gift(){
 const d=giftData();d.word=$('gword').value.trim();d.chk=$('gchk').checked?1:0;
 const r=await P('/api/gift/activate',d);
 if(!r.ok){msg('g_msg',esc(r.error),'err');return}
 msg('g_msg','Das Display zeigt gleich „Grüne Taste drücken" (Bildaufbau ca. 30 Sekunden). Dann innerhalb von 30 Sekunden die <b>grüne Taste</b> am Gerät drücken.','info');
 giftPoll();
}
async function giftPoll(){
 let s;try{s=await J('/api/status')}catch(e){msg('g_msg','Geschenkmodus vermutlich aktiv – das Display zeigt jetzt den Weihnachtsbildschirm.','ok');return}
 if(s.state=='busy'){setTimeout(giftPoll,2000);return}
 msg('g_msg',esc(s.message),s.state=='fail'?'err':'ok');
}
load();
</script></body></html>)HTML";
