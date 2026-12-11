#ifndef ARM_WEB_PAGE_H
#define ARM_WEB_PAGE_H

/*
 * ESP32 ARM5 — управление по Wi-Fi网页（单页应用）
 * 与 servo_control_serial_esp32.ino 配套；由 WebServer 在根路径 "/" 返回。
 * 功能复刻自 Python 上位机 Сервоприводы.py：
 *   - 5 路滑块 / 数字框 / 单路复位 / 回中
 *   - TX/RX 日志（着色、Копировать、Очистить、Автопрокрутка）
 *   - Своя команда + 实时命令预览
 *   - 2D 机械臂示意图（正运动学）+ 关节 / 夹爪拖拽反解
 *   - 轨迹捕捉 / 播放 / 循环 / 调速 / кадр(ов)列表编辑 / 保存载入 JSON / 内置示例
 */

const char ARM_WEB_PAGE[] = R"HTML_RAW(
<!DOCTYPE html>
<html lang="zh">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>ARM5 — управление по Wi-Fi</title>
<style>
  :root{
    --bg:#1e1e2e; --panel:#313244; --input:#1e1e2e; --term:#11111b;
    --accent:#89b4fa; --green:#a6e3a1; --red:#f38ba8; --yellow:#f9e2af; --mauve:#cba6f7;
    --text:#cdd6f4; --sub:#a6adc8;
  }
  *{box-sizing:border-box}
  body{margin:0;background:var(--bg);color:var(--text);font-family:system-ui,"Segoe UI",sans-serif;font-size:14px}
  header{display:flex;align-items:center;gap:14px;padding:12px 18px;background:var(--panel)}
  header h1{font-size:17px;margin:0}
  .status{display:flex;align-items:center;gap:8px;color:var(--sub);font-size:13px}
  .dot{width:12px;height:12px;border-radius:50%;background:var(--red);display:inline-block}
  header .spacer{flex:1}
  button{border:0;border-radius:8px;cursor:pointer;font-size:13px;padding:8px 14px;background:var(--accent);color:#1e1e2e;font-weight:bold}
  button.ghost{background:var(--panel);color:var(--sub)}
  button.green{background:var(--green)}
  button.mauve{background:var(--mauve)}
  main{display:grid;grid-template-columns:1fr 1fr 1.32fr;gap:14px;padding:14px}
  section.panel{background:var(--panel);border-radius:12px;padding:14px}
  section.panel h3{margin:0 0 10px;font-size:13px;color:var(--sub)}
  .row{display:grid;grid-template-columns:114px minmax(0,1fr) 46px auto;align-items:center;gap:8px;margin:11px 0}
  .row .name{font-size:12px;font-weight:bold;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
  .row input[type=range]{width:100%;min-width:0;margin:0}
  .row input[type=number]{width:46px;background:var(--input);border:0;color:var(--text);padding:5px;text-align:center;border-radius:6px;font-family:Consolas,monospace}
  .row button{padding:6px 8px;font-size:12px}
  .arm-wrap{display:flex;justify-content:center;min-width:0;max-width:100%}
  canvas#arm{background:var(--term);border-radius:10px;touch-action:none;width:100%;max-width:100%;height:auto;display:block}
  .traj-btns{display:flex;flex-wrap:wrap;gap:8px;margin:8px 0}
  .traj-btns button{font-size:12px;padding:7px 11px}
  .check{display:flex;align-items:center;gap:6px;color:var(--text);font-size:13px;margin:8px 0}
  .speed-row{display:flex;align-items:center;gap:8px;margin:8px 0;color:var(--sub);font-size:13px}
  .speed-row input[type=range]{flex:1}
  .traj-list{width:100%;max-height:180px;overflow-y:auto;background:var(--input);border:1px solid var(--panel);border-radius:8px;padding:6px}
  .traj-row{display:flex;align-items:center;gap:6px;margin:4px 0}
  .traj-row .idx{width:34px;flex:none;color:var(--sub);font-size:12px}
  .traj-row input{width:46px;flex:none;background:var(--panel);border:0;color:var(--text);padding:4px;text-align:center;border-radius:5px;font-family:Consolas,monospace}
  .traj-row button{flex:none;background:var(--panel);color:var(--sub);border:0;border-radius:5px;padding:4px 8px;font-size:12px;cursor:pointer}
  .traj-row.active{outline:1px solid var(--accent);border-radius:6px}
  .traj-empty{color:var(--sub);font-size:12px;padding:8px 4px}
  .cmd-row{display:flex;gap:8px;margin:8px 0}
  .cmd-row input{flex:1;background:var(--input);border:0;color:var(--text);padding:8px;border-radius:6px;font-family:Consolas,monospace}
  .preview{color:var(--accent);font-family:Consolas,monospace;font-size:13px;margin-top:6px}
  .hint{color:var(--sub);font-size:12px;margin-top:6px}
  #log{height:150px;overflow-y:auto;background:var(--term);border-radius:10px;padding:10px;font-family:Consolas,monospace;font-size:12px;line-height:1.6}
  #log div{white-space:pre-wrap}
  .log-info{color:var(--sub)} .log-ok{color:var(--green)} .log-warn{color:var(--yellow)}
  .log-err{color:var(--red)} .log-tx{color:var(--accent)} .log-rx{color:var(--mauve)}
  footer{padding:0 14px 14px}
  footer .log-bar{display:flex;align-items:center;gap:10px;margin-bottom:8px}
  footer .log-bar .spacer{flex:1}
  @media (max-width:1100px){
    main{grid-template-columns:1fr}
    main>section{min-width:0}
    .row{grid-template-columns:104px minmax(0,1fr) 46px auto}
    .row .name{font-size:11px}
    header{flex-wrap:wrap;gap:8px;padding:10px 12px}
    header h1{font-size:15px}
    header .spacer{display:none}
    footer .log-bar{flex-wrap:wrap}
  }
</style>
</head>
<body>
<header>
  <h1>ARM5 — управление по Wi-Fi</h1>
  <div class="status"><span id="statusDot" class="dot"></span><span id="statusText">Не подключено</span></div>
  <div class="spacer"></div>
  <button id="homeBtn" class="green">Центр 90°</button>
</header>

<main>
  <section class="panel">
    <h3>Схема (перетаскивайте звенья / захват)</h3>
    <div class="arm-wrap"><canvas id="arm" width="430" height="420"></canvas></div>
  </section>

  <section class="panel">
    <h3>Траектория</h3>
    <div class="traj-btns">
      <button id="playBtn">▶ Пуск</button>
      <button id="stopBtn" class="ghost">⏹ Стоп</button>
      <button id="clearBtn" class="ghost">Очистить</button>
    </div>
    <div class="traj-btns">
      <button id="snapBtn" class="green">⊚ Захват</button>
      <button id="saveBtn" class="green">⇩ Сохранить…</button>
      <button id="loadBtn" class="green">⇧ Загрузить…</button>
      <button id="exampleBtn" class="mauve">Пример</button>
    </div>
    <div class="speed-row"><span>Скорость</span><input type="range" id="speedRange" min="1000" max="5000" step="50" value="2000"><span id="speedVal">2000 мс/кадр</span></div>
    <label class="check"><input type="checkbox" id="loopCheck"> Цикл</label>
    <div id="trajList" class="traj-list"></div>

    <h3 style="margin-top:16px">Своя команда</h3>
    <div class="cmd-row">
      <input id="customInput" placeholder="Например: 0 60  /  0 90 90 90 40">
      <button id="sendCustomBtn">Отправить</button>
    </div>
    <div class="preview">→ <span id="cmdPreview">90 90 90 90 90</span></div>
    <div class="hint">Пример: 90 | 0 60 | 0 90 90 90 40    Лимиты: S0–S3 0–180°, S4 захват 0–90°, S2 инвертирован</div>
  </section>

  <section class="panel">
    <h3>Сервоприводы</h3>
    <div id="servoRows"></div>
  </section>
</main>

<footer>
  <div class="log-bar">
    <strong style="font-size:13px;color:var(--sub)">Serial Log</strong>
    <span class="spacer"></span>
    <label class="check"><input type="checkbox" id="autoscrollCheck" checked> Автопрокрутка</label>
    <button id="copyLogBtn" class="ghost">Копировать</button>
    <button id="clearLogBtn" class="ghost">Очистить</button>
  </div>
  <div id="log"></div>
  <input type="file" id="trajFile" accept="application/json,.json" style="display:none">
</footer>

<script>
/* ===================== 常量与状态 ===================== */
var LIMITS = [180,180,180,180,90];
var NAMES  = ["S0 база","S1 плечо","S2 локоть","S3 кисть","S4 захват"];
var COLORS = ["#f38ba8","#fab387","#f9e2af","#a6e3a1","#89b4fa"];

var target   = [90,90,90,90,90];
var actual   = [90,90,90,90,90];
var autoSend = true, autoscroll = true;

var trajectory = [];
var playing = false, playIndex = 0;
var playSpeed = 2000, trajLoop = false;
var playTimer = null, lastSnapTs = 0;
var armJoints = [], dragJoint = null;

function $(id){return document.getElementById(id);}
function rad(d){return d*Math.PI/180;}
function clamp(i,a){return Math.max(0,Math.min(LIMITS[i],a));}

/* ===================== 网络下发 ===================== */
function sendSet(id,a){
  fetch('/set?id='+id+'&angle='+a);
  log('→ '+id+' '+a,'tx');
}
function sendAll(arr){
  fetch('/all?a0='+arr[0]+'&a1='+arr[1]+'&a2='+arr[2]+'&a3='+arr[3]+'&a4='+arr[4]);
  log('→ '+arr.join(' '),'tx');
}
function sendRaw(cmd){
  fetch('/raw?cmd='+encodeURIComponent(cmd));
  log('→ '+cmd,'tx');
}
async function refreshStatus(){
  try{
    var r = await fetch('/status');
    var d = await r.json();
    if(d && d.angles){ actual = d.angles.slice(); updateActualLabels(); }
    setConnected(true);
  }catch(e){ setConnected(false); }
}
function setConnected(ok){
  $('statusDot').style.background = ok ? 'var(--green)' : 'var(--red)';
  $('statusText').textContent = ok ? 'Подключено 192.168.4.1' : 'Не подключено';
}

/* ===================== 日志 ===================== */
function log(msg,level){
  level = level||'info';
  var box=$('log'), t=document.createElement('div');
  t.className='log-'+level;
  var ts=new Date().toLocaleTimeString('zh-Hans-CN',{hour12:false});
  t.textContent='['+ts+'] '+msg;
  box.appendChild(t);
  while(box.children.length>200) box.removeChild(box.firstChild);
  if(autoscroll) box.scrollTop=box.scrollHeight;
}
function clearLog(){$('log').innerHTML='';}
function copyLog(){
  var txt=$('log').innerText;
  navigator.clipboard && navigator.clipboard.writeText(txt);
}

/* ===================== 控制面板 ===================== */
function buildRows(){
  var box=$('servoRows'); box.innerHTML='';
  for(var i=0;i<5;i++){
    var row=document.createElement('div'); row.className='row';
    row.innerHTML =
      '<span class="name" style="color:'+COLORS[i]+'">'+NAMES[i]+' '+LIMITS[i]+'°</span>'+
      '<input type="range" id="sl'+i+'" min="0" max="'+LIMITS[i]+'" value="90">'+
      '<input type="number" id="num'+i+'" min="0" max="'+LIMITS[i]+'" value="90">'+
      '<button id="rst'+i+'" class="ghost" title="Сброс на 90°">↺</button>';
    box.appendChild(row);
    (function(idx){
      $('sl'+idx).addEventListener('input',function(){onSlider(idx);});
      $('num'+idx).addEventListener('change',function(){onEntry(idx);});
      $('rst'+idx).addEventListener('click',function(){resetServo(idx);});
    })(i);
  }
}
function onSlider(idx){
  var v=parseInt($('sl'+idx).value,10);
  target[idx]=v; $('num'+idx).value=v;
  if(autoSend) sendSet(idx,v);
  afterTargetChange();
}
function onEntry(idx){
  var v=parseInt($('num'+idx).value,10);
  if(isNaN(v)) return;
  v=clamp(idx,v);
  target[idx]=v; $('num'+idx).value=v; $('sl'+idx).value=v;
  sendSet(idx,v);
  afterTargetChange();
}
function resetServo(idx){
  target[idx]=90; $('num'+idx).value=90; $('sl'+idx).value=90;
  sendSet(idx,90); afterTargetChange();
}
function homeAll(){
  for(var i=0;i<5;i++){target[i]=90;$('sl'+i).value=90;$('num'+i).value=90;}
  sendAll(target.slice()); afterTargetChange();
}
function afterTargetChange(){ updateActualLabels(); drawArm(); updatePreview(); }
function updateActualLabels(){
  for(var i=0;i<5;i++){
    var el=$('act'+i); if(!el) continue;
    var mark = actual[i]===target[i] ? '✓' : '→';
    el.textContent = mark+' '+actual[i]+'°';
    el.style.color = actual[i]===target[i] ? 'var(--green)' : 'var(--yellow)';
  }
}
function syncInputsFromTarget(){
  for(var i=0;i<5;i++){$('sl'+i).value=target[i];$('num'+i).value=target[i];}
}

/* ===================== 命令预览 ===================== */
function updatePreview(){
  var custom=$('customInput').value.trim();
  $('cmdPreview').textContent = custom || target.join(' ');
}
function sendCustom(){
  var cmd=$('customInput').value.trim();
  if(!cmd) return;
  syncFromCommand(cmd);
  sendRaw(cmd);
  $('customInput').value=''; updatePreview();
}
// 与 Py 的 _parse_and_sync_sliders 一致：数字指令先把本地滑块对齐
function syncFromCommand(cmd){
  var parts=cmd.split(/\s+/); if(!parts.length) return;
  if(['h','help','s','status'].indexOf(parts[0].toLowerCase())>=0) return;
  var nums;
  try{ nums=parts.map(function(p){return parseInt(p,10);}); }catch(e){return;}
  if(nums.length===5){ for(var i=0;i<5;i++){target[i]=clamp(i,nums[i]);} }
  else if(nums.length===1){ for(var j=0;j<5;j++){target[j]=clamp(j,nums[0]);} }
  else if(nums.length===2){ var sid=nums[0]; if(sid>=0&&sid<5){target[sid]=clamp(sid,nums[1]);} }
  syncInputsFromTarget(); afterTargetChange();
}

/* ===================== 2D 机械臂示意图（正运动学） ===================== */
function fkTip(a,w,h){
  var s = Math.min(w/280, h/420);
  var cx=w/2, cyBase=h-60*s, sx=cx, sy=cyBase-13*s;
  var L1=137*(2/3)*s, L2=83*(2/3)*s, L3=42*s;
  var s1r=rad(a[1]);
  var ex=sx+L1*Math.cos(s1r), ey=sy-L1*Math.sin(s1r);
  var fdir=rad(a[1]+(a[2]-90));
  var fx=ex+L2*Math.cos(fdir), fy=ey-L2*Math.sin(fdir);
  var wdir=rad(a[1]+(a[2]-90)+(a[3]-90));
  var wx=fx+L3*Math.cos(wdir), wy=fy-L3*Math.sin(wdir);
  return [wx,wy];
}
function drawTrail(ctx,w,h){
  if(!trajectory.length) return;
  if(playing && playIndex>=0 && playIndex<trajectory.length){
    var pp=fkTip(trajectory[playIndex],w,h);
    ctx.fillStyle='var(--mauve)'; ctx.beginPath(); ctx.arc(pp[0],pp[1],6,0,Math.PI*2); ctx.fill();
    ctx.strokeStyle='var(--mauve)'; ctx.beginPath(); ctx.arc(pp[0],pp[1],10,0,Math.PI*2); ctx.stroke();
  }
}
function drawArm(){
  var cv=$('arm'), ctx=cv.getContext('2d');
  var w=cv.width, h=cv.height;
  ctx.clearRect(0,0,w,h);
  var s=Math.min(w/280,h/420);
  var cx=w/2, cyBase=h-60*s;
  var s0=target[0],s1=target[1],s2=target[2],s3=target[3],s4=target[4];

  // 地面线
  ctx.strokeStyle='var(--sub)'; ctx.setLineDash([2,4]); ctx.lineWidth=1;
  ctx.beginPath(); ctx.moveTo(0,cyBase+18*s); ctx.lineTo(w,cyBase+18*s); ctx.stroke(); ctx.setLineDash([]);

  // 底座块
  var mw=52*s, mhTop=13*s, mhBot=26*s;
  ctx.fillStyle='#4d96ff'; ctx.fillRect(cx-mw,cyBase-mhTop,2*mw,mhTop+mhBot);

  var L1=137*(2/3)*s,L2=83*(2/3)*s,L3=42*s;
  var sx=cx, sy=cyBase-mhTop;
  var s1r=rad(s1);
  var ex=sx+L1*Math.cos(s1r), ey=sy-L1*Math.sin(s1r);
  var fdir=rad(s1+(s2-90));
  var fx=ex+L2*Math.cos(fdir), fy=ey-L2*Math.sin(fdir);
  var wdir=rad(s1+(s2-90)+(s3-90));
  var wx=fx+L3*Math.cos(wdir), wy=fy-L3*Math.sin(wdir);

  var ARM_BLUE='#4d96ff';
  function seg(x1,y1,x2,y2,color,lw){ctx.strokeStyle=color;ctx.lineWidth=Math.max(2,lw*s);ctx.lineCap='round';ctx.beginPath();ctx.moveTo(x1,y1);ctx.lineTo(x2,y2);ctx.stroke();}
  seg(sx,sy,ex,ey,ARM_BLUE,20);
  seg(ex,ey,fx,fy,ARM_BLUE,17);
  seg(fx,fy,wx,wy,ARM_BLUE,12);

  function ring(x,y,r,color){
    ctx.fillStyle='var(--term)';
    ctx.beginPath(); ctx.arc(x,y,r,0,Math.PI*2); ctx.fill();
    ctx.strokeStyle=color; ctx.lineWidth=3;
    ctx.beginPath(); ctx.arc(x,y,r,0,Math.PI*2); ctx.stroke();
  }
  ring(sx,sy,Math.max(3,13*s),'#ffffff');
  ring(ex,ey,Math.max(3,12*s),'#ffffff');
  ring(fx,fy,Math.max(3,8*s),'#ffffff');
  ring(wx,wy,Math.max(3,7*s),'#ffffff');

  // 夹爪
  var openRatio=Math.max(0,Math.min(1,s4/90));
  var half=rad(45)*openRatio, gripLen=31*s;
  var lA=wdir-half, rA=wdir+half;
  seg(wx,wy,wx+gripLen*Math.cos(lA),wy-gripLen*Math.sin(lA),'var(--red)',3);
  seg(wx,wy,wx+gripLen*Math.cos(rA),wy-gripLen*Math.sin(rA),'var(--red)',3);

  drawTrail(ctx,w,h);

  // S0 база指示指针（随角度摆动）
  var s0r=rad(s0), indLen=75*(2/3)*s;
  ctx.strokeStyle='#fff'; ctx.lineWidth=Math.max(2,3*s);
  ctx.beginPath(); ctx.moveTo(cx,sy); ctx.lineTo(cx+indLen*Math.cos(s0r),sy-indLen*Math.sin(s0r)); ctx.stroke();

  // 顶部角度标签
  ctx.font='bold 12px Consolas,monospace'; ctx.textBaseline='top';
  var lx=10;
  for(var i=0;i<5;i++){
    ctx.fillStyle=COLORS[i]; ctx.fillText('S'+i,lx,8);
    ctx.fillStyle='var(--text)'; ctx.fillText(target[i]+'°',lx+22*s,8);
    lx+=60*s;
  }

  // 缓存关节位置供拖拽命中
  armJoints=[
    {jx:cx+indLen*Math.cos(s0r), jy:sy-indLen*Math.sin(s0r), id:0, kind:'polar', ax:sx, ay:sy, r:Math.max(22,28*s)},
    {jx:ex, jy:ey, id:1, kind:'polar', ax:sx, ay:sy, r:Math.max(18,22*s)},
    {jx:fx, jy:fy, id:2, kind:'polar', ax:ex, ay:ey, r:Math.max(14,18*s)},
    {jx:wx, jy:wy, id:3, kind:'polar', ax:fx, ay:fy, r:Math.max(12,16*s)},
    {jx:wx, jy:wy, id:4, kind:'perp', fx:Math.cos(wdir), fy:-Math.sin(wdir), r:Math.max(34,46*s)}
  ];
}

/* ===================== 关节拖拽反解 ===================== */
function jointUnder(x,y,pad){
  pad=pad||0;
  for(var i=0;i<armJoints.length;i++){
    var j=armJoints[i], dx=j.jx-x, dy=j.jy-y, rr=j.r+pad;
    if(dx*dx+dy*dy <= rr*rr) return i;
  }
  return -1;
}
function canvasPos(e){
  var cv=$('arm'), rect=cv.getBoundingClientRect();
  var t=(e.touches&&e.touches[0])||(e.changedTouches&&e.changedTouches[0]);
  var clientX=t?t.clientX:e.clientX, clientY=t?t.clientY:e.clientY;
  var x=(clientX-rect.left)*(cv.width/rect.width);
  var y=(clientY-rect.top)*(cv.height/rect.height);
  return [x,y];
}
function isTouch(e){return !!(e.touches||e.changedTouches);}
function armPress(e){
  var p=canvasPos(e), idx=jointUnder(p[0],p[1],isTouch(e)?18:0);
  if(idx>=0){dragJoint=idx; cvCursor('grab'); if(e.cancelable) e.preventDefault();}
}
function armMove(e){
  if(dragJoint===null) return;
  if(e.cancelable) e.preventDefault();
  var p=canvasPos(e), x=p[0], y=p[1];
  var j=armJoints[dragJoint], sid=j.id;
  var newA;
  if(j.kind==='perp'){
    var dx=x-j.jx, dy=y-j.jy;
    var perp=dx*(-j.fy)+dy*j.fx;
    var maxPerp=31*Math.sin(rad(45)); if(maxPerp<1) maxPerp=1;
    newA=Math.abs(perp)/maxPerp*90;
  }else{
    newA=Math.atan2(j.ay-y, x-j.ax)*180/Math.PI;
    if(sid===2){ newA=90+newA-target[1]; }
    else if(sid===3){ newA=180+newA-target[1]-target[2]; }
  }
  if(j.kind!=='perp'){ newA=((newA%360)+360)%360; if(newA>180) newA-=360; }
  newA=clamp(sid, Math.round(newA));
  if(target[sid]===newA) return;
  target[sid]=newA; $('sl'+sid).value=newA; $('num'+sid).value=newA;
  afterTargetChange();
  if(autoSend) sendSet(sid,newA);
}
function armRelease(){dragJoint=null; cvCursor('');}
function cvCursor(c){$('arm').style.cursor=c||'';}
function armHover(e){
  var p=canvasPos(e);
  cvCursor(jointUnder(p[0],p[1])>=0?'grab':'');
}

/* ===================== 轨迹捕捉 / 回放 ===================== */
function snapshot(force){
  var now=Date.now();
  if(!force && now-lastSnapTs<60) return;
  lastSnapTs=now;
  var ang=target.slice();
  if(trajectory.length && trajectory[trajectory.length-1].join()===ang.join()) return;
  trajectory.push(ang);
  refreshTrajList();
}
function togglePlay(){
  if(playing){stopPlay(); return;}
  if(!trajectory.length){log('Нечего воспроизводить — сначала захват или загрузка','warn'); return;}
  playing=true; playIndex=0;
  $('playBtn').textContent='⏸ Пауза'; log('Воспроизведение — кадров: '+trajectory.length+' кадр(ов)','info');
  playTick();
}
function playTick(){
  if(!playing) return;
  if(!trajectory.length){stopPlay(); return;}
  if(playIndex>=trajectory.length){
    if(trajLoop){playIndex=0;}else{stopPlay(); return;}
  }
  var frame=trajectory[playIndex].slice();
  for(var i=0;i<5;i++){target[i]=frame[i];}
  syncInputsFromTarget(); afterTargetChange();
  sendAll(frame);
  highlightFrame(playIndex);
  playIndex++;
  playTimer=setTimeout(playTick, playSpeed);
}
function stopPlay(){
  if(playTimer){clearTimeout(playTimer); playTimer=null;}
  playing=false; $('playBtn').textContent='▶ Пуск';
  log('Воспроизведение остановлено','info');
}
function clearTraj(){
  if(playing) stopPlay();
  trajectory=[]; playIndex=0; refreshTrajList(); log('Траектория очищена','info');
}
function saveTraj(){
  if(!trajectory.length){log('Нечего сохранять — траектория пуста','warn'); return;}
  var payload={format:'servo_control.trajectory.v1', frame_count:trajectory.length, frames:trajectory};
  var blob=new Blob([JSON.stringify(payload,null,2)],{type:'application/json'});
  var a=document.createElement('a');
  a.href=URL.createObjectURL(blob); a.download='arm_trajectory.json'; a.click();
  log('Сохранено: '+trajectory.length+' кадр(ов)','info');
}
function loadTrajFile(e){
  var file=e.target.files[0]; if(!file) return;
  var reader=new FileReader();
  reader.onload=function(){
    try{
      var payload=JSON.parse(reader.result);
      var frames=payload && payload.frames;
      if(!frames || !Array.isArray(frames)){log('Файл не является траекторией (нет массива frames)','err'); return;}
      var cleaned=[];
      frames.forEach(function(f){
        if(!Array.isArray(f)||f.length!==5) return;
        var row=[]; for(var i=0;i<5;i++){var a=parseInt(f[i],10); if(isNaN(a)) return; row.push(clamp(i,a));}
        if(row.length===5) cleaned.push(row);
      });
      if(!cleaned.length){log('В файле нет корректных кадров','err'); return;}
      trajectory=cleaned; playIndex=0; refreshTrajList();
      log('Загружено: '+cleaned.length+' кадр(ов)','info');
    }catch(ex){log('Ошибка загрузки: '+ex,'err');}
  };
  reader.readAsText(file); e.target.value='';
}
function loadExample(){
  if(playing) stopPlay();
  var ex=[
    [90,90,90,90,45],
    [35,115,70,75,70],
    [90,90,90,90,45],
    [145,115,70,105,70],
    [90,90,90,90,45],
    [25,125,60,70,80],
    [90,90,90,90,45],
    [155,125,60,110,80],
    [40,65,115,95,25],
    [140,65,115,85,25],
    [90,105,70,90,60],
    [90,90,90,90,45]
  ];
  trajectory=ex.map(function(f){return f.slice();}); playIndex=0; refreshTrajList();
  log('Пример загружен — кадров: '+trajectory.length+' кадр(ов)','info');
  togglePlay();
}
function refreshTrajList(){
  var box=$('trajList'); box.innerHTML='';
  if(!trajectory.length){
    var empty=document.createElement('div'); empty.className='traj-empty';
    empty.textContent='Нет кадров — используйте «Захват» или «Загрузить»'; box.appendChild(empty); return;
  }
  for(var i=0;i<trajectory.length;i++){
    (function(idx){
      var row=document.createElement('div'); row.className='traj-row'; row.dataset.idx=idx;
      var idxLab=document.createElement('span'); idxLab.className='idx'; idxLab.textContent='#'+(idx+1);
      row.appendChild(idxLab);
      for(var s=0;s<5;s++){
        var inp=document.createElement('input');
        inp.type='number'; inp.min=0; inp.max=LIMITS[s]; inp.value=trajectory[idx][s];
        inp.addEventListener('change',function(){commitFrame(idx);});
        row.appendChild(inp);
      }
      var del=document.createElement('button'); del.textContent='✕'; del.title='Удалить кадр';
      del.addEventListener('click',function(ev){ev.stopPropagation();deleteFrame(idx);});
      row.appendChild(del);
      row.addEventListener('click',function(){jumpToFrame(idx);});
      box.appendChild(row);
    })(i);
  }
}
function highlightFrame(idx){
  var rows=$('trajList').querySelectorAll('.traj-row');
  rows.forEach(function(r,k){r.classList.toggle('active',k===idx);});
}
function commitFrame(idx){
  var rowEl=$('trajList').querySelector('.traj-row[data-idx="'+idx+'"]');
  if(!rowEl) return;
  var inputs=rowEl.querySelectorAll('input');
  var row=[];
  for(var i=0;i<5;i++){var a=parseInt(inputs[i].value,10); if(isNaN(a)) a=0; row.push(clamp(i,a));}
  trajectory[idx]=row;
  if(!playing){
    for(var k=0;k<5;k++){target[k]=row[k];}
    syncInputsFromTarget(); afterTargetChange();
  }
}
function deleteFrame(idx){
  if(playing){log('Нельзя удалять кадры при воспроизведении','warn'); return;}
  trajectory.splice(idx,1); playIndex=0; refreshTrajList();
  log('Кадр '+(idx+1)+' кадр(ов)','info');
}
function jumpToFrame(idx){
  if(playing) return;
  if(idx<0||idx>=trajectory.length) return;
  var frame=trajectory[idx].slice();
  for(var i=0;i<5;i++){target[i]=frame[i];}
  syncInputsFromTarget(); afterTargetChange(); sendAll(frame);
  log('Переход к кадру '+(idx+1)+'/'+trajectory.length+': '+frame.join(' '),'info');
}

/* ===================== 事件绑定与初始化 ===================== */
function init(){
  buildRows(); refreshTrajList(); drawArm(); updatePreview();
  setConnected(false); refreshStatus();
  log('Готово. Подключитесь к точке доступа и откройте 192.168.4.1','info');

  $('homeBtn').addEventListener('click',homeAll);
  $('customInput').addEventListener('input',updatePreview);
  $('sendCustomBtn').addEventListener('click',sendCustom);
  $('autoscrollCheck').addEventListener('change',function(){autoscroll=this.checked;});
  $('clearLogBtn').addEventListener('click',clearLog);
  $('copyLogBtn').addEventListener('click',copyLog);

  $('playBtn').addEventListener('click',togglePlay);
  $('stopBtn').addEventListener('click',stopPlay);
  $('clearBtn').addEventListener('click',clearTraj);
  $('snapBtn').addEventListener('click',function(){snapshot(true);});
  $('saveBtn').addEventListener('click',saveTraj);
  $('loadBtn').addEventListener('click',function(){$('trajFile').click();});
  $('trajFile').addEventListener('change',loadTrajFile);
  $('exampleBtn').addEventListener('click',loadExample);
  $('speedRange').addEventListener('input',function(){playSpeed=parseInt(this.value,10);$('speedVal').textContent=playSpeed+' мс/кадр';});
  $('loopCheck').addEventListener('change',function(){trajLoop=this.checked;});

  var cv=$('arm');
  cv.addEventListener('mousedown',armPress);
  window.addEventListener('mousemove',armMove);
  window.addEventListener('mouseup',armRelease);
  cv.addEventListener('mousemove',armHover);
  cv.addEventListener('touchstart',armPress,{passive:false});
  window.addEventListener('touchmove',armMove,{passive:false});
  window.addEventListener('touchend',armRelease);
  window.addEventListener('touchcancel',armRelease);

  setInterval(refreshStatus,1000);
}
window.addEventListener('DOMContentLoaded',init);
</script>
</body>
</html>
)HTML_RAW";

#endif // ARM_WEB_PAGE_H
