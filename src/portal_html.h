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
.tabs{display:flex;flex-wrap:wrap;gap:6px;margin-bottom:12px}.tabs button{flex:1 1 auto;background:#fff;color:#141414;border:2px solid #141414;padding:9px 6px;font-weight:600;font-size:15px;margin-top:0}
.ev{display:flex;align-items:center;gap:10px;padding:10px 0;border-bottom:1px solid #ddd}.ev:last-child{border-bottom:0}
.ev .i{font-size:22px;width:30px;text-align:center}.ev .t{flex:1}.ev .t small{color:#555;display:block}
.ev button{width:auto;margin:0;padding:6px 12px;font-size:15px;background:#fff;color:var(--r);border:2px solid var(--r)}
.wd{display:flex;gap:5px;flex-wrap:wrap}.wd label{flex:1 0 40px;margin:0;text-align:center;border:2px solid #141414;border-radius:8px;padding:8px 0;font-weight:600;cursor:pointer;user-select:none}
.wd input{display:none}.wd label.on{background:#141414;color:#fff}
.fixed{background:#fbe6e6;border-radius:10px;padding:8px 10px;margin-bottom:6px}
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
 <button id="t_ev" onclick="tab('ev')">Termine</button><button id="t_sh" onclick="tab('sh')">Schichten</button><button id="t_upd" onclick="tab('upd')">Update</button><button id="t_gift" onclick="tab('gift')">Geschenkmodus</button></div>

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
  <div class="hint">Mit den Pfeiltasten am Display blätterst du durch die ausgewählten Sorten (mittlere Taste = weiter, linke Taste = zurück), danach kommen die Seiten „Jetzt im TV“ und „Regenradar“, falls eingeschaltet. Super E5 wird immer zuerst angezeigt.</div>
  <label for="lay">Ansicht</label><select id="lay"><option value="0">Klassisch</option><option value="1">Modern</option></select>
  <div class="hint">Klassisch: schlichte Liste. Modern: Karten mit großen Preisen und Wetterkachel. Beide zeigen dieselben Informationen.</div>
  <label for="intv">Preise aktualisieren alle</label><select id="intv"><option value="15">15 Minuten</option><option value="30">30 Minuten</option><option value="60">60 Minuten</option></select>
  <label><input type="checkbox" id="night">Nachtpause (keine Updates)</label>
  <div class="row"><div><label for="nfrom">von</label><input id="nfrom" type="time"></div><div><label for="nto">bis</label><input id="nto" type="time"></div></div>
  <label for="fav">Lieblingstankstelle</label><select id="fav"><option value="">Keine</option></select>
  <div class="hint" id="fav_h">Wird immer mit Stern angezeigt. Ist sie nicht unter den angezeigten günstigsten, steht sie auf dem letzten Platz mit ihrem echten Rang.</div>
  <label for="tank">Tankinhalt in Litern</label><input id="tank" type="number" min="0" max="150">
  <div class="hint">Für den Hinweis „Volltanken spart …“ bei Platz 1. 0 = ausblenden.</div>
  <label><input type="checkbox" id="cz">Tschechien-Vergleich (Tank ONO) anzeigen</label>
  <div class="hint" id="cz_h"></div>
  <label><input type="checkbox" id="ov" onchange="ovShow()">Bus &amp; Bahn anzeigen</label>
  <div class="hint">Zeigt die nächsten zwei Abfahrten je Verbindung, dafür eine Tankstelle weniger. Nur für den Verkehrsverbund Oberelbe (Dresden und Umgebung).</div>
  <label for="ovi">Abfahrten aktualisieren alle</label><select id="ovi"><option value="5">5 Minuten</option><option value="10">10 Minuten</option><option value="15">15 Minuten</option><option value="20">20 Minuten</option><option value="30">30 Minuten</option></select>
  <div class="hint">Gilt nur, wenn Bus &amp; Bahn eingeschaltet ist. Die Preise kommen weiter im oben eingestellten Abstand. Jede Aktualisierung kostet Akku (das Bild baut sich jedes Mal ca. 30 Sekunden neu auf). In der Nachtpause ruht auch Bus &amp; Bahn.</div>
  <div id="ovbox" class="hide">
  <label><input type="checkbox" id="ovb">Bus &amp; Bahn groß anzeigen</label>
  <div class="hint">Nur zwei Tankstellen, dafür die Abfahrten in großer Schrift und je Verbindung drei statt zwei.</div>
  <label>Verbindung 1</label>
  <div class="row"><div><input id="ov1f" placeholder="Start, z. B. Postplatz"></div><div><input id="ov1t" placeholder="Ziel, z. B. Hauptbahnhof"></div></div>
  <div class="hint" id="ov1_h"></div>
  <label>Verbindung 2 (optional)</label>
  <div class="row"><div><input id="ov2f" placeholder="Start"></div><div><input id="ov2t" placeholder="Ziel"></div></div>
  <div class="hint" id="ov2_h"></div>
  <div class="hint">Haltestellennamen wie auf dem Fahrplan. Beim Speichern sucht das Display die Haltestellen und merkt sich die Linien, die ohne Umsteigen fahren. Das Ergebnis steht danach hier.</div>
  <div class="hint" id="ov_h"></div>
  </div>
  <label><input type="checkbox" id="tv">Seite „Jetzt im TV“ anzeigen</label>
  <div class="hint">Mit den Pfeiltasten am Display blätterst du nach den Spritsorten weiter zur TV-Seite: was gerade läuft und was danach kommt. Ab 11 Sendern gibt es eine zweite TV-Seite (höchstens 20 Sender). Programmdaten: MagentaTV.</div>
  <label>Sender (Reihenfolge wie auf dem Display)</label>
  <div id="tv_list"></div>
  <div class="row" style="margin-top:8px"><div><select id="tv_add"><option value="">Senderliste wird geladen …</option></select></div><div style="flex:0 0 auto"><button class="sec" style="margin-top:0;padding:10px 14px" onclick="tvAdd()">Hinzufügen</button></div></div>
  <div class="hint" id="tv_h">Änderungen werden mit „Speichern“ übernommen.</div>
  <label><input type="checkbox" id="rd">Seite „Regenradar“ anzeigen</label>
  <div class="hint">Regen rund um den Bahnhof Dresden-Niedersedlitz: Karte von jetzt, Vorhersage für 30, 60 und 90 Minuten und ob es in den nächsten 2 Stunden bei dir regnet. Solange die Seite angezeigt wird, aktualisiert sie sich alle 15 Minuten (nicht in der Nachtpause). Radardaten: Deutscher Wetterdienst.</div>
  <div id="adm_new"><label for="adm">Admin-Passwort festlegen (für den Geschenkmodus)</label><input id="adm" type="password" autocomplete="new-password" placeholder="mind. 6 Zeichen">
  <div class="hint">Nur einmal nötig. Ohne Admin-Passwort bleibt der Reiter „Geschenkmodus" gesperrt.</div></div>
  <details><summary>Erweitert</summary><label for="repo">GitHub-Repo für Updates (benutzer/repo)</label><input id="repo" placeholder="Standard"></details>
  <button onclick="save()">Speichern</button>
  <div id="msg" class="msg"></div>
  <button id="fin" class="hide" onclick="finish()">Fertig – Display aktualisieren</button>
 </div></div>

 <div id="p_ev" class="hide"><div class="card"><h2>Termine</h2>
  <p class="hint" style="margin-top:0">Termine erscheinen eine Woche vorher oben im Display, z.&nbsp;B. „Mamas Geburtstag in 3 Tagen“.</p>
  <div class="ev fixed"><span class="i">🎂</span><span class="t"><b>Ninos Geburtstag</b><small>25. April · jedes Jahr · fest eingebaut, erscheint schon 2 Wochen vorher</small></span></div>
  <div id="ev_list"></div>
 </div>
 <div class="card"><h2>Neuer Termin</h2>
  <label for="ev_name">Wie heißt der Termin?</label><input id="ev_name" maxlength="30" placeholder="z. B. Mamas Geburtstag">
  <label for="ev_date">Wann?</label><input id="ev_date" type="date">
  <label class="chk"><input type="checkbox" id="ev_rep" checked>Jedes Jahr wiederholen</label>
  <button onclick="evAdd()">Termin hinzufügen</button>
  <div id="ev_msg" class="msg"></div>
 </div></div>

 <div id="p_sh" class="hide"><div class="card"><h2>Schichtplan</h2>
  <p class="hint" style="margin-top:0">Vor einer Schicht zeigt das Display, ob sich Tanken jetzt lohnt, und das Wetter für Hin- und Heimweg. Es wacht dafür etwa 1&nbsp;Stunde vor Schichtbeginn extra auf, auch in der Nachtpause.</p>
  <div id="sh_rules"></div><div id="sh_dates"></div>
  <p id="sh_empty" class="hint">Noch keine Schichten eingetragen.</p>
 </div>
 <div class="card"><h2>Regelmäßige Schicht</h2>
  <label>An welchen Tagen beginnt die Schicht?</label>
  <div class="wd" id="sh_wd"></div>
  <div class="row"><div><label for="sh_s">Beginn</label><input id="sh_s" type="time" value="22:00"></div><div><label for="sh_e">Ende</label><input id="sh_e" type="time" value="06:00"></div></div>
  <p class="hint">Schichten über Mitternacht (z.&nbsp;B. 22:00 bis 06:00) einfach so eintragen.</p>
  <button onclick="shAddRule()">Regelmäßige Schicht hinzufügen</button>
 </div>
 <div class="card"><h2>Schicht geändert?</h2>
  <p class="hint" style="margin-top:0">Für einzelne Tage: frei statt Schicht, eine andere Uhrzeit oder eine zusätzliche Schicht. Vergangene Tage werden automatisch entfernt.</p>
  <label for="sh_d">An welchem Tag?</label><input id="sh_d" type="date">
  <label for="sh_k">Was ist an dem Tag?</label><select id="sh_k" onchange="shKind()"><option value="0">Schicht (andere Uhrzeit oder zusätzlich)</option><option value="1">Frei – keine Schicht</option></select>
  <div id="sh_t" class="row"><div><label for="sh_ds">Beginn</label><input id="sh_ds" type="time" value="22:00"></div><div><label for="sh_de">Ende</label><input id="sh_de" type="time" value="06:00"></div></div>
  <button onclick="shAddDate()">Eintragen</button>
  <div id="sh_msg" class="msg"></div>
 </div></div>

 <div id="p_upd" class="hide"><div class="card"><h2>Firmware-Update</h2>
  <p>Installiert: <b id="u_cur"></b></p>
  <div class="hint">Das Display sucht jeden Tag gegen 12 und 21 Uhr selbst nach einer neuen Version und installiert sie (bei mehr als 30 % Akku). Hier lässt sich auch sofort suchen.</div>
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
function tab(t){for(const x of['set','ev','sh','upd','gift']){$('p_'+x).classList.toggle('hide',x!=t);$('t_'+x).classList.toggle('on',x==t)}}
function hm(m){return String(Math.floor(m/60)).padStart(2,'0')+':'+String(m%60).padStart(2,'0')}
function mh(s){const p=s.split(':');return +p[0]*60+ +p[1]}
function esc(s){return String(s).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]))}
async function load(){
 C=await J('/api/config');
 $('ver').textContent='Version '+C.version;$('u_cur').textContent=C.version;
 $('pass_h').textContent=C.hasPass?'Gespeichert – leer lassen, um es zu behalten.':'';
 $('key_h').textContent=C.hasKey?'Gespeichert – leer lassen, um ihn zu behalten.':'Optional – ohne Key startet das Display, zeigt aber keine Preise. Kostenlos unter creativecommons.tankerkoenig.de';
 $('loc').value=C.location;$('loc_h').textContent=C.geoOk?('Gefunden: '+C.place):'';
 $('rad').value=C.radius;for(let i=0;i<3;i++)$('f'+i).checked=!!(C.fuelMask&(1<<i));$('intv').value=C.interval;$('lay').value=C.layout||0;$('tank').value=C.tank;
 $('night').checked=C.night;$('cz').checked=C.cz;$('cz_h').textContent=C.onoStatus||'';$('nfrom').value=hm(C.nightFrom);$('nto').value=hm(C.nightTo);
 $('ov').checked=!!C.ov;$('ovi').value=C.ovi||10;$('ovb').checked=!!C.ovb;for(let i=0;i<2;i++){const c=(C.ovConn||[])[i]||{};$('ov'+(i+1)+'f').value=c.from||'';$('ov'+(i+1)+'t').value=c.to||'';$('ov'+(i+1)+'_h').textContent=c.lines?('Linien: '+c.lines):''}
 $('ov_h').textContent=C.ovStatus||'';ovShow();
 $('tv').checked=!!C.tv;$('rd').checked=C.rd!==false;TVC=C.tvc||[];tvDraw();
 $('repo').value=C.repo;$('adm_new').classList.toggle('hide',C.hasAdmin);
 $('g_noadm').classList.toggle('hide',C.hasAdmin);$('g_login').classList.toggle('hide',!C.hasAdmin);
 if(C.mode=='gift'){$('simple').classList.remove('hide');$('advbox').appendChild($('full'));}
 scan(0);stations();tvChannels();evLoad();shWd();shLoad();
}
async function stations(){
 let l=[];try{l=await J('/api/stations')}catch(e){}
 const s=$('fav');s.innerHTML='<option value="">Keine</option>';
 for(const x of l){const o=document.createElement('option');o.value=x.id;o.textContent=x.t+', '+x.s+' ('+String(x.d.toFixed(1)).replace('.',',')+' km)';o.dataset.n=x.t+', '+x.s;s.appendChild(o)}
 if(C.fav&&!l.find(x=>x.id==C.fav)){const o=document.createElement('option');o.value=C.fav;o.textContent=(C.favName||'Gespeicherte Tankstelle')+' (gespeichert)';o.dataset.n=C.favName;s.appendChild(o)}
 s.value=C.fav||'';
 if(!l.length)$('fav_h').textContent='Die Liste erscheint nach der ersten Preisabfrage.';
}
let EV=[];
const MON=['Januar','Februar','März','April','Mai','Juni','Juli','August','September','Oktober','November','Dezember'];
function evDate(e){const p=e.date.split('-');const d=+p[2]+'. '+MON[+p[1]-1];return e.yearly?d+' · jedes Jahr':d+' '+p[0]+' · einmalig'}
function evDraw(){
 const l=$('ev_list');l.innerHTML='';
 EV.forEach((e,i)=>{const d=document.createElement('div');d.className='ev';
  d.innerHTML='<span class="i">'+(e.yearly?'🔁':'📅')+'</span><span class="t"><b>'+esc(e.name)+'</b><small>'+evDate(e)+'</small></span><button onclick="evDel('+i+')">Löschen</button>';l.appendChild(d)});
}
async function evLoad(){try{EV=(await J('/api/events')).events||[]}catch(e){EV=[]}evDraw()}
async function evSave(ok){
 const r=await P('/api/events',{events:JSON.stringify(EV)});
 if(!r.ok){msg('ev_msg',esc(r.error),'err');await evLoad();return false}
 evDraw();msg('ev_msg',ok+' Das Display zeigt es beim nächsten Aktualisieren.','ok');return true;
}
async function evAdd(){
 const name=$('ev_name').value.trim(),date=$('ev_date').value;
 if(!name){msg('ev_msg','Bitte einen Namen eintragen.','err');return}
 if(!date){msg('ev_msg','Bitte ein Datum wählen.','err');return}
 if(EV.length>=12){msg('ev_msg','Es passen höchstens 12 Termine hinein.','err');return}
 EV.push({name,date,yearly:$('ev_rep').checked});
 EV.sort((a,b)=>a.date.slice(5).localeCompare(b.date.slice(5)));
 if(await evSave('„'+esc(name)+'“ gespeichert.')){$('ev_name').value='';$('ev_date').value='';$('ev_rep').checked=true}
}
async function evDel(i){
 if(!confirm('„'+EV[i].name+'“ löschen?'))return;
 const n=EV[i].name;EV.splice(i,1);await evSave('„'+esc(n)+'“ gelöscht.');
}
const WD=['Mo','Di','Mi','Do','Fr','Sa','So'],WDL=['Sonntag','Montag','Dienstag','Mittwoch','Donnerstag','Freitag','Samstag'];
let SH={rules:[],dates:[]};
function shToday(){const d=new Date(Date.now()-864e5);return d.getFullYear()+'-'+String(d.getMonth()+1).padStart(2,'0')+'-'+String(d.getDate()).padStart(2,'0')}
function shTime(r){return hm(r.start)+' – '+hm(r.end)+' Uhr'}
function shDays(m){const t=[];for(let i=0;i<7;i++)if(m>>i&1)t.push(WD[i]);return t.join(', ')}
function shDateTxt(d){const p=d.date.split('-');const x=new Date(+p[0],+p[1]-1,+p[2]);return WDL[x.getDay()]+', '+(+p[2])+'. '+MON[+p[1]-1]}
function shDraw(){
 const a=$('sh_rules'),b=$('sh_dates');a.innerHTML='';b.innerHTML='';
 SH.rules.forEach((r,i)=>{const d=document.createElement('div');d.className='ev';
  d.innerHTML='<span class="i">🔁</span><span class="t"><b>'+shDays(r.mask)+'</b><small>'+shTime(r)+' · jede Woche</small></span><button onclick="shDel(0,'+i+')">Löschen</button>';a.appendChild(d)});
 SH.dates.forEach((e,i)=>{const d=document.createElement('div');d.className='ev';
  d.innerHTML='<span class="i">'+(e.off?'🏖️':'📅')+'</span><span class="t"><b>'+shDateTxt(e)+'</b><small>'+(e.off?'frei – keine Schicht':'Schicht '+shTime(e))+'</small></span><button onclick="shDel(1,'+i+')">Löschen</button>';b.appendChild(d)});
 $('sh_empty').style.display=SH.rules.length||SH.dates.length?'none':'block';
}
function shWd(){const w=$('sh_wd');w.innerHTML='';WD.forEach((n,i)=>{const l=document.createElement('label');l.innerHTML='<input type="checkbox" value="'+i+'">'+n;
 l.firstChild.onchange=e=>l.classList.toggle('on',e.target.checked);w.appendChild(l)})}
function shKind(){$('sh_t').style.display=$('sh_k').value=='1'?'none':'flex'}
async function shLoad(){try{const r=await J('/api/shifts');SH={rules:r.rules||[],dates:r.dates||[]}}catch(e){}shDraw()}
async function shSave(ok){
 const t=shToday();SH.dates=SH.dates.filter(d=>d.date>=t).sort((a,b)=>a.date.localeCompare(b.date));
 const r=await P('/api/shifts',{shifts:JSON.stringify(SH)});
 if(!r.ok){msg('sh_msg',esc(r.error),'err');await shLoad();return false}
 shDraw();msg('sh_msg',ok+' Das Display berücksichtigt es beim nächsten Aktualisieren.','ok');return true;
}
async function shAddRule(){
 let m=0;$('sh_wd').querySelectorAll('input').forEach(c=>{if(c.checked)m|=1<<+c.value});
 if(!m){msg('sh_msg','Bitte mindestens einen Tag antippen.','err');return}
 if(!$('sh_s').value||!$('sh_e').value){msg('sh_msg','Bitte Beginn und Ende eintragen.','err');return}
 if($('sh_s').value==$('sh_e').value){msg('sh_msg','Beginn und Ende sind gleich.','err');return}
 if(SH.rules.length>=4){msg('sh_msg','Es passen höchstens 4 regelmäßige Schichten hinein.','err');return}
 SH.rules.push({mask:m,start:mh($('sh_s').value),end:mh($('sh_e').value)});
 if(await shSave('Regelmäßige Schicht gespeichert.'))shWd();
}
async function shAddDate(){
 const date=$('sh_d').value,off=$('sh_k').value=='1';
 if(!date){msg('sh_msg','Bitte einen Tag wählen.','err');return}
 if(!off&&(!$('sh_ds').value||!$('sh_de').value)){msg('sh_msg','Bitte Beginn und Ende eintragen.','err');return}
 if(!off&&$('sh_ds').value==$('sh_de').value){msg('sh_msg','Beginn und Ende sind gleich.','err');return}
 SH.dates=SH.dates.filter(d=>d.date!=date);
 if(SH.dates.length>=16){msg('sh_msg','Es passen höchstens 16 einzelne Tage hinein. Bitte alte löschen.','err');return}
 SH.dates.push({date,off,start:off?0:mh($('sh_ds').value),end:off?0:mh($('sh_de').value)});
 if(await shSave(off?'Freier Tag gespeichert.':'Schicht gespeichert.'))$('sh_d').value='';
}
async function shDel(k,i){
 if(!confirm('Diesen Eintrag löschen?'))return;
 (k?SH.dates:SH.rules).splice(i,1);await shSave('Gelöscht.');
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
let TVC=[];
function tvDraw(){
 const l=$('tv_list');l.innerHTML='';
 if(!TVC.length){l.innerHTML='<p class="hint">Keine Sender ausgewählt.</p>';return}
 TVC.forEach((c,i)=>{const d=document.createElement('div');d.className='ev';
  d.innerHTML='<span class="i" style="font-size:16px;font-weight:700">'+(i+1)+'</span><span class="t"><b>'+esc(c.name)+'</b></span>'+
   '<button style="color:#141414;border-color:#141414" onclick="tvMove('+i+',-1)"'+(i?'':' disabled')+'>▲</button>'+
   '<button style="color:#141414;border-color:#141414" onclick="tvMove('+i+',1)"'+(i<TVC.length-1?'':' disabled')+'>▼</button>'+
   '<button onclick="tvDel('+i+')">✕</button>';l.appendChild(d)});
}
function tvMove(i,d){const j=i+d;if(j<0||j>=TVC.length)return;const t=TVC[i];TVC[i]=TVC[j];TVC[j]=t;tvDraw()}
function tvDel(i){TVC.splice(i,1);tvDraw()}
function tvAdd(){
 const s=$('tv_add');if(!s.value)return;
 if(TVC.length>=20){$('tv_h').textContent='Es passen höchstens 20 Sender auf die TV-Seiten.';return}
 if(TVC.find(c=>c.id==s.value)){$('tv_h').textContent='Dieser Sender ist schon in der Liste.';return}
 TVC.push({id:s.value,name:s.selectedOptions[0].dataset.n});tvDraw();s.value='';
 $('tv_h').textContent='Änderungen werden mit „Speichern“ übernommen.';
}
async function tvChannels(){
 let l=null;try{l=await J('/api/tvchannels')}catch(e){}
 const s=$('tv_add');
 if(!Array.isArray(l)||!l.length){s.innerHTML='<option value="">'+esc((l&&l.error)||'Senderliste nicht verfügbar')+'</option>';return}
 s.innerHTML='<option value="">Sender wählen …</option>';
 for(const x of l){const o=document.createElement('option');o.value=x.id;o.textContent=x.no+'  '+x.name;o.dataset.n=x.name;s.appendChild(o)}
}
function ovShow(){$('ovbox').classList.toggle('hide',!$('ov').checked)}
function ssidOf(sel,man){return $(sel).value=='__m'?$(man).value.trim():$(sel).value}
async function save(){
 const d={ssid:ssidOf('ssid','ssid_m'),pass:$('pass').value,key:$('key').value.trim(),loc:$('loc').value.trim(),
  rad:$('rad').value,cz:$('cz').checked?1:0,fmask:($('f0').checked?1:0)|($('f1').checked?2:0)|($('f2').checked?4:0),intv:$('intv').value,lay:$('lay').value,tank:$('tank').value||0,fav:$('fav').value,favn:($('fav').selectedOptions[0]||{dataset:{}}).dataset.n||'',night:$('night').checked?1:0,
  nfrom:mh($('nfrom').value||'22:00'),nto:mh($('nto').value||'06:00'),adm:$('adm').value,repo:$('repo').value.trim(),
  ov:$('ov').checked?1:0,ovi:$('ovi').value,ovb:$('ovb').checked?1:0,ov1f:$('ov1f').value.trim(),ov1t:$('ov1t').value.trim(),ov2f:$('ov2f').value.trim(),ov2t:$('ov2t').value.trim(),
  tv:$('tv').checked?1:0,rd:$('rd').checked?1:0,tvc:TVC.map(c=>c.id+'|'+c.name).join('\n')};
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
