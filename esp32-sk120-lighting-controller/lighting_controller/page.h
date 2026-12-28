#pragma once
#include <Arduino.h>

const char PAGE[] PROGMEM = R"HTML(<!doctype html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>SK120 Power Monitor</title>
<style>
:root{color-scheme:dark;--bg:#0d0d0e;--panel:#1b1b1c;--card:#000;--line:#333;--mut:#a9a9ad;--g:#22c55e;--a:#f59e0b;--r:#ef4444}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:#f2f2f3;font:15px system-ui,"Segoe UI",sans-serif}
main{max-width:760px;margin:0 auto;padding:12px}
section{background:var(--panel);border:1px solid #38383a;border-radius:16px;padding:16px;margin-bottom:12px}
header,.row{display:flex;justify-content:space-between;align-items:center;gap:10px;flex-wrap:wrap}
h1{font-size:19px;margin:0}h2{font-size:15px;margin:0 0 12px}small,.mut{color:var(--mut)}
.badge{border-radius:8px;padding:4px 10px;font-size:13px;background:#12301f;color:var(--g)}
.badge.bad{background:#3a1717;color:var(--r)}
#alert{display:none;margin-top:12px;border-radius:10px;padding:10px 12px;background:#3a2a10;color:#ffd48a}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(160px,1fr));gap:8px;margin-top:12px}
.card{background:var(--card);border-radius:12px;padding:12px}.card span{font-size:13px;color:#ccc}
.card b{display:block;font-size:25px;margin-top:8px;font-variant-numeric:tabular-nums}
.green{color:var(--g)}
.bar{height:10px;background:#000;border-radius:5px;overflow:hidden;margin:10px 0}
#fill{height:100%;width:0;background:var(--g);transition:width .5s}
button,.btn{font:inherit;color:#f2f2f3;background:#2a2a2c;border:1px solid #444;border-radius:10px;padding:10px 14px;cursor:pointer;text-decoration:none}
button:focus-visible,input:focus-visible,.btn:focus-visible{outline:2px solid var(--g);outline-offset:2px}
button.sel{background:var(--g);border-color:var(--g);color:#04170b;font-weight:600}
#pw{width:100%;font-weight:700;padding:14px}#pw.on{background:#3a1717;border-color:#7f2d2d}#pw.off{background:var(--g);color:#04170b}
.ctl{margin:14px 0}.ctl label{display:flex;justify-content:space-between;margin-bottom:6px}
input[type=time]{font:inherit;color:#f2f2f3;background:#000;border:1px solid #444;border-radius:8px;padding:8px}
input[type=range]{width:100%;accent-color:var(--g)}
canvas{width:100%;height:240px;display:block;margin-top:10px}
</style></head><body><main>
<section>
<header><div><h1>SK120 Power Monitor</h1><small id="net">ESP32</small></div><span class="badge bad" id="st">Connecting</span></header>
<div id="alert"></div>
<div class="grid">
<div class="card"><span>Battery voltage</span><b class="green" id="vbat">–</b></div>
<div class="card"><span>Battery level</span><b id="soc">–</b></div>
<div class="card"><span>Output voltage</span><b class="green" id="vout">–</b></div>
<div class="card"><span>Output current</span><b id="iout">–</b></div>
<div class="card"><span>Output power</span><b id="pout">–</b></div>
<div class="card"><span>Battery draw (estimate)</span><b id="draw">–</b></div>
<div class="card"><span>Delivered capacity</span><b id="ah">–</b></div>
<div class="card"><span>Energy delivered</span><b id="wh">–</b></div>
<div class="card"><span>SK120 temperature</span><b id="temp">–</b></div>
<div class="card"><span>Fan</span><b id="fs">–</b></div>
</div>
<div class="bar"><div id="fill"></div></div>
<div class="row mut"><span>Operating mode: <span id="mode">–</span></span><span id="up"></span><span>Output: <span id="os">–</span></span></div>
</section>
<section>
<div class="row"><h2 style="margin:0">History</h2><div id="range"><button data-v="0" class="sel">5 min</button> <button data-v="1">24 h</button></div></div>
<div id="metric" style="margin-top:10px"><button data-v="2" class="sel">Power</button> <button data-v="0">Battery V</button> <button data-v="1">Current</button></div>
<canvas id="c"></canvas>
</section>
<section>
<h2>Controls</h2>
<button id="pw">–</button>
<div class="ctl"><label for="vset">Output voltage <b id="vsetv"></b></label><input id="vset" type="range" min="7" max="18" step="0.1"></div>
<div class="ctl"><label for="iset">Current limit <b id="isetv"></b></label><input id="iset" type="range" min="0.5" max="6" step="0.1"></div>
<div class="ctl row"><span>Fan</span><div id="fan"><button data-v="2">Auto</button> <button data-v="1">On</button> <button data-v="0">Off</button></div></div>
<div class="ctl row"><span>ESP32 speed</span><div id="eco"><button data-v="1">Power saving (80 MHz)</button> <button data-v="0">Normal (240 MHz)</button></div></div>
<div class="ctl"><label for="fant">Fan starts at <b id="fantv"></b></label><input id="fant" type="range" min="30" max="70" step="1"></div>
<div class="ctl"><label for="cut">Cut off below <b id="cutv"></b></label><input id="cut" type="range" min="7" max="12" step="0.1"></div>
<div class="ctl"><label for="back">Reconnect above <b id="backv"></b></label><input id="back" type="range" min="7.4" max="13" step="0.1"></div>
</section>
<section>
<h2>Night schedule</h2>
<div class="ctl row"><span id="sinfo" class="mut"></span><div id="sched"><button data-v="1">On</button> <button data-v="0">Off</button></div></div>
<div class="ctl row"><label for="dim">Dim at</label><input type="time" id="dim"></div>
<div class="ctl"><label for="nightv">Night voltage <b id="nightvv"></b></label><input id="nightv" type="range" min="7" max="18" step="0.1"></div>
<div class="ctl row"><label for="off">Lights off at</label><input type="time" id="off"></div>
<div class="ctl row"><label for="onat">Lights on at</label><input type="time" id="onat"></div>
</section>
<section>
<h2>Data</h2>
<div class="row" style="justify-content:flex-start"><a class="btn" href="/log.csv">Download log</a><a class="btn" href="/old.csv">Older log</a>
<button id="reset">Reset counters</button><button id="clear">Clear logs</button></div>
</section>
</main>
<script>
const $=id=>document.getElementById(id),units={nightv:'V',vset:'V',iset:'A',fant:'°C',cut:'V',back:'V'};
let d,h=[],range=0,metric=2,busy={};
const post=o=>fetch('/set',{method:'POST',body:new URLSearchParams(o)}).then(tick);
const times=['dim','off','onat'],hm=m=>String(Math.floor(m/60)).padStart(2,'0')+':'+String(m%60).padStart(2,'0');
const txt=(id,v)=>$(id).textContent=v;
function pick(group,v){for(const b of $(group).children)b.classList.toggle('sel',b.dataset.v==v)}
async function tick(){
try{d=await(await fetch('/api')).json()}catch(e){txt('st','Offline');$('st').className='badge bad';return}
txt('st',d.sk?'Connected':'SK120 not answering');$('st').className='badge'+(d.sk?'':' bad');
txt('net','ESP32 · '+(d.lan?'House Wi-Fi':'Own hotspot'));
const a=d.low?'Battery below cutoff: the lights are off until it is charged.':d.prot?'SK120 protection tripped (code '+d.prot+').':d.vbat>14.5?'Voltage too high for a gel battery: switch the charger off.':d.sk&&d.vbat<10.5?'Battery deeply discharged: charge it as soon as you can.':'';
$('alert').style.display=a?'block':'none';txt('alert',a);
txt('vbat',d.vbat.toFixed(2)+' V');txt('soc',d.soc+' %'+(d.charging?' ⚡':''));txt('vout',d.vout.toFixed(2)+' V');
txt('iout',d.iout.toFixed(3)+' A');txt('pout',d.pout.toFixed(2)+' W');txt('draw',d.draw.toFixed(2)+' A');
txt('ah',d.ah.toFixed(3)+' Ah');txt('wh',d.wh.toFixed(2)+' Wh');txt('temp',d.temp.toFixed(1)+' °C');txt('fs',d.fanOn?'Running':'Off');
$('fill').style.width=d.soc+'%';$('fill').style.background=d.soc>60?'var(--g)':d.soc>25?'var(--a)':'var(--r)';
txt('mode',d.cc?'CC':'CV');txt('os',d.on?'ON':'OFF');txt('up','Up '+Math.floor(d.up/3600)+' h '+Math.floor(d.up/60)%60+' min');
txt('pw',d.on?'Turn lights off':'Turn lights on');$('pw').className=d.on?'on':'off';
for(const k in units)if(!busy[k]){$(k).value=d[k];txt(k+'v',d[k]+' '+units[k])}
pick('fan',d.fan);pick('sched',d.sched);pick('eco',d.eco);
for(const k of times){const v=k=='onat'?d.onat:d[k];if(document.activeElement!==$(k))$(k).value=hm(v)}
txt('sinfo',d.now<0?'Clock not set yet':'Time '+hm(d.now)+' · '+['normal','dimmed','scheduled off'][d.phase])}
async function loadH(){try{h=await(await fetch('/history?r='+range)).json();draw()}catch(e){}}
function draw(){const cv=$('c'),r=devicePixelRatio||1,W=cv.clientWidth,H=cv.clientHeight;cv.width=W*r;cv.height=H*r;
const c=cv.getContext('2d');c.scale(r,r);c.font='13px system-ui';
const u=['V','A','W'][metric],v=h.map(x=>x[metric]);
let lo=v.length?Math.min(...v):0,hi=v.length?Math.max(...v):1;const pad=Math.max((hi-lo)*.15,.5);lo=Math.max(0,lo-pad);hi+=pad;
const L=58,B=H-24,y=n=>B-(n-lo)/(hi-lo)*(B-10),n=range?288:60,x=i=>L+(n-v.length+i)*(W-L-6)/(n-1);
c.strokeStyle='#333';c.fillStyle='#a9a9ad';
for(let k=0;k<4;k++){const t=lo+(hi-lo)*k/3;c.beginPath();c.moveTo(L,y(t));c.lineTo(W-6,y(t));c.stroke();c.fillText(t.toFixed(1)+' '+u,4,y(t)+4)}
c.fillText(range?'−24 h':'−5 min',L,H-6);c.fillText('Now',W-34,H-6);
if(!v.length){c.fillText('Collecting data…',L+10,H/2);return}
c.beginPath();v.forEach((n,i)=>i?c.lineTo(x(i),y(n)):c.moveTo(x(i),y(n)));
c.strokeStyle='#22c55e';c.lineWidth=2.5;c.stroke();
c.lineTo(x(v.length-1),B);c.lineTo(x(0),B);c.fillStyle='rgba(34,197,94,.14)';c.fill()}
for(const k in units){$(k).oninput=()=>{busy[k]=1;txt(k+'v',$(k).value+' '+units[k])};
$(k).onchange=()=>{
if((k=='vset'||k=='nightv')&&+$(k).value>14&&!confirm($(k).value+' V can burn out 12 V bulbs. Apply it?')){busy[k]=0;tick();return}
post({[k]:$(k).value}).then(()=>{busy[k]=0})}}
$('pw').onclick=()=>post({want:d&&d.on?0:1});
$('fan').onclick=e=>{if(e.target.dataset.v)post({fan:e.target.dataset.v})};
$('eco').onclick=e=>{if(e.target.dataset.v)post({eco:e.target.dataset.v})};
$('sched').onclick=e=>{if(e.target.dataset.v)post({sched:e.target.dataset.v})};
for(const k of times)$(k).onchange=()=>{const [a,b]=$(k).value.split(':');if(b!==undefined)post({[k]:a*60+ +b})};
$('range').onclick=e=>{if(e.target.dataset.v){range=+e.target.dataset.v;pick('range',range);loadH()}};
$('metric').onclick=e=>{if(e.target.dataset.v){metric=+e.target.dataset.v;pick('metric',metric);draw()}};
$('reset').onclick=()=>post({reset:1});
$('clear').onclick=()=>{if(confirm('Delete both log files?'))post({clear:1})};
onresize=draw;
post({time:Math.floor(Date.now()/1000),tz:-new Date().getTimezoneOffset()});loadH();setInterval(tick,2000);setInterval(loadH,5000);
</script></body></html>)HTML";
