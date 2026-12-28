-- Run from the repository root with luajit tools/turns.lua 42 > build/turns.html
package.path="lua/?.lua"
if jit and jit.opt then jit.opt.start("maxtrace=8000","maxmcode=16384") end
local B=require "battle"
local g=B.new(tonumber(arg[1] or "42"))
while not g.result do
    assert(g.time<2000000,"stalled battle")
    B.step(g)
end
local s=g.stats
local fmt=string.format
local bins={{0,0},{0,0},{0,0},{0,0}}
local hot=0
for i,r in ipairs(s.rows) do
    local bin=bins[math.min(4,math.floor(r.temperature/25)+1)]
    bin[1],bin[2]=bin[1]+1,bin[2]+r.seconds
    if r.temperature>s.rows[hot==0 and 1 or hot].temperature then hot=i end
end
print([=[<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>Battle | Turn history</title>
<style>
*{box-sizing:border-box}body{margin:0 auto;max-width:1220px;padding:4vw;color:#e8f4fa;background:#080f16;font:16px/1.5 system-ui,sans-serif}
header,section,.tools{display:flex;flex-wrap:wrap;justify-content:space-between;align-items:center;gap:12px}
h1{font-size:clamp(22px,3vw,34px);letter-spacing:-.03em}h2{font-size:18px;margin:0}
small,th{font-size:12px;letter-spacing:.08em;text-transform:uppercase;color:#acbdc8}b{display:block;font:600 24px/1.6 ui-monospace,monospace}
section{padding:18px 0;border-block:1px solid #2e4354}main{margin:28px 0;background:#111e29;padding:18px;border-radius:8px}
canvas{width:100%;height:330px;display:block;touch-action:pan-y}button{padding:7px 12px;color:#dfebf1;border:1px solid #385267;background:#162734;border-radius:5px;cursor:pointer}
button:hover,button[aria-pressed=true]{color:#111e29;background:#75dbe0}
input{width:100%;accent-color:#75dbe0}output{display:block;font:14px/1.6 ui-monospace,monospace;margin:14px 0;min-height:44px}
table{width:100%;border-collapse:collapse;font-variant-numeric:tabular-nums}td,th{padding:9px 5px;text-align:right;border-bottom:1px solid #263948}td:first-child,th:first-child{text-align:left}
p{color:#acbdc8;max-width:80ch}em{font-style:normal;color:#75dbe0}strong{color:#ffcb65}
</style>]=])
print(fmt('<header><h1>Battle / Turn history</h1><small>Seed %d &nbsp; / &nbsp; %s</small></header>',g.seed,g.result))
print(fmt([=[<section>
<div><small>Completed turns</small><b>%d</b></div>
<div><small>Mean step</small><b>%.2f s</b></div>
<div><small>Step range</small><b>%d–%d s</b></div>
<div><small>Mean temperature</small><b>%.2f</b></div>
<div><small>Peak temperature</small><b>%d / 100</b></div>
</section>]=],s.count,s.elapsed/s.count,s.min,s.max,s.sum/s.count,s.peak))
print([=[<main><div class="tools"><h2>One clock for both sides</h2><div>
<button id="all" aria-pressed="true">Full battle</button>
<button id="windowed">120 turns</button> <button id="peak">Peak activity</button>
</div></div>
<canvas aria-label="Turn length and temperature by turn number"></canvas>
<label><small>Inspect turn</small><input type="range" min="1" id="cursor"></label>
<output></output><button id="save">Download turn data (CSV)</button></main>
<h2>Turn length by temperature</h2>
<p>Temperature combines current requests for ten seconds or less with recent shots and drone impacts. It cools with simulated time. Each turn counts once in the averages. Red and Blue show the mean request on each side.</p>
<table><thead><tr><th>Temperature</th><th>Turns</th><th>Mean step</th></tr></thead><tbody>]=])
for i,bin in ipairs(bins) do
    print(fmt("<tr><td>%d–%d</td><td>%d</td><td>%s</td></tr>",(i-1)*25,i==4 and 100 or i*25-1,
        bin[1],bin[1]>0 and fmt("%.2f s",bin[2]/bin[1]) or "—"))
end
print("</tbody></table><script>")
print("const peakTurn="..math.max(1,hot)..", rows=[")
for _,r in ipairs(s.rows) do
    print(fmt('[%d,%d,%d,%.2f,%.2f,%d,%d,"%s"],',r.time,r.seconds,r.temperature,r.red,r.blue,r.urgent,r.voters,r.reason))
end
print([=[
];
const el=id=>document.getElementById(id), canvas=document.querySelector('canvas'), ctx=canvas.getContext('2d');
const slider=el('cursor'), n=rows.length;
let selected=peakTurn-1, span=n, begin=0;
slider.max=n;
function render(){
  const w=canvas.clientWidth,h=canvas.clientHeight,ratio=devicePixelRatio||1;
  canvas.width=w*ratio;canvas.height=h*ratio;ctx.scale(ratio,ratio);
  const x=i=>36+(w-52)*(i-begin)/Math.max(span-1,1);
  ctx.font='12px system-ui';ctx.lineWidth=1;
  function series(col,top,limit,color,title){
    const y=v=>top+99-v*99/limit;
    ctx.fillStyle=color;ctx.fillText(title,36,top-12);
    for(const value of [0,limit/2,limit]){
      ctx.fillStyle='#acc1ce';ctx.fillText(value,4,y(value)+4);ctx.fillStyle='#283948';ctx.fillRect(36,y(value),w-52,1);
    }
    ctx.strokeStyle=color;ctx.beginPath();
    for(let i=begin;i<begin+span;i++) ctx.lineTo(x(i),y(rows[i][col]));
    ctx.stroke();ctx.fillStyle=color;ctx.beginPath();ctx.arc(x(selected),y(rows[selected][col]),4,0,Math.PI*2);ctx.fill();
  }
  const maxStep=rows.slice(begin,begin+span).some(r=>r[1]>60)?600:60;
  series(1,42,maxStep,'#75dbe0','Turn duration (seconds)');
  series(2,190,100,'#ffcb65','Temperature');
  ctx.fillStyle='#b8cbd7';ctx.fillRect(x(selected),39,1,253);
  ctx.fillText('Turn '+(begin+1),36,311);ctx.textAlign='right';ctx.fillText(begin+span,w-16,311);
  const [time,step,temp,red,blue,fast,total,why]=rows[selected];
  const clock=[Math.floor(time/3600),Math.floor(time/60)%60,time%60].map(v=>String(v).padStart(2,'0')).join(':');
  slider.value=selected+1;
  document.querySelector('output').innerHTML='Turn '+(selected+1)+' · '+clock+' · <em>'+step+' s</em> · <strong>'+temp+'/100</strong> · '+why+'<br>Red '+red+' s · Blue '+blue+' s · '+fast+' of '+total+' requested ≤10 s';
  el('all').setAttribute('aria-pressed',span===n);el('windowed').setAttribute('aria-pressed',span<n);
}
function zoom(count){span=Math.min(n,count);begin=Math.max(0,Math.min(n-span,selected-Math.floor(span/2)));render()}
el('all').onclick=()=>zoom(n);el('windowed').onclick=()=>zoom(120);
el('peak').onclick=()=>{selected=peakTurn-1;zoom(120)};
slider.oninput=()=>{selected=Number(slider.value)-1;zoom(span)};
canvas.onpointermove=canvas.onclick=e=>{
  selected=begin+Math.round(Math.min(1,Math.max(0,(e.clientX-canvas.getBoundingClientRect().left-36)/(canvas.clientWidth-52)))*(span-1));render()
};
el('save').onclick=()=>{
  const text=['turn,end_seconds,step_seconds,temperature,red_mean,blue_mean,urgent,voters,reason',...rows.map((r,i)=>[i+1,...r].join(','))].join('\n');
  const a=document.createElement('a');a.href=URL.createObjectURL(new Blob([text],{type:'text/csv'}));a.download='turns.csv';a.click();setTimeout(()=>URL.revokeObjectURL(a.href),1000);
};
window.onresize=render;render();
</script></html>]=])
