import { defaults, kinds, Mirror } from './mirror.mjs';
import { parameters } from './settings.mjs';
import { Overview } from './overview.mjs';
import { modes } from './layers.mjs';
import { openBatch } from './batch.mjs';
import { View, types, chart } from './view.mjs';

const $=id=>document.getElementById(id);
const paths={
 legend:'M3 5h3v3H3z M10 6.5h11 M3 12h3v3H3z M10 13.5h11 M3 19h3 M10 19h11',
 parallel:'M4 5h16v5H4z M4 14h16v5H4z M8 7.5h1 M8 16.5h1',
 play:'M6 4L19 12 6 20Z',pause:'M6 4h4v16H6zM14 4h4v16h-4z',
 step:'M5.5 5 15 12 5.5 19z M18 5v14',
 reset:'M4 10a8.5 8.5 0 1 1 1.8 7 M4 4v6h6',
 sliders:'M3 7h4m4 0h10 M3 17h10m4 0h4 M11 7a2 2 0 1 0-4 0 2 2 0 1 0 4 0 M17 17a2 2 0 1 0-4 0 2 2 0 1 0 4 0',
 help:'M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0 M9 9a3 3 0 1 1 5 2.3Q12 12.5 12 14 M12 17v.2',
 chart:'M3 20h18 M6 16v-5 M12 16V4 M18 16V8',
 cursor:'M4 3 20 12 13 13 10 20Z',
 hand:'M7.5 12V6a1.6 1.6 0 0 1 3.2 0v4-6a1.6 1.6 0 1 1 3.2 0v6-4a1.6 1.6 0 1 1 3.2 0v5-3a1.6 1.6 0 1 1 3.2 0v6a7 7 0 0 1-7 7h-1Q9 21 7 18l-4-6Q3 9 6 11l1.5 2z',
 layers:'M2 7 12 2 22 7 12 12z M2 12 12 17 22 12 M2 17 12 22 22 17',
 fit:'M4 9V4h5 M15 4h5v5 M20 15v5h-5 M9 20H4v-5',
 plus:'M5 12H19 M12 5v14',minus:'M5 12H19',x:'M5 5l14 14 M5 19 19 5',
 left:'M15 5 8 12l7 7',right:'M9 5l7 7-7 7'
};
function icon(name,size=18) {
  const fill=['play','pause','cursor'].includes(name);
  return `<svg width="${size}" height="${size}" viewBox="0 0 24 24" fill="${fill?'currentColor':'none'}" stroke="currentColor" stroke-linejoin="round" stroke-linecap="round" stroke-width="${fill?1.1:1.85}"><path d="${paths[name]??name}"/></svg>`;
}
function badge(t) {
  return `<span class="badge" style="background:${t.tint};color:${t.dark}">${icon(t.path,19)}</span>`;
}
for(const b of document.querySelectorAll('[data-icon]')) {
  b.innerHTML=icon(b.dataset.icon)+b.innerHTML;b.setAttribute('aria-label',b.title||b.textContent);
}
$('more').innerHTML+=' '+icon('right',14);
$('palette').innerHTML=`<span>${icon('plus',16)}添加器件</span>`+kinds.map(k=>`<button data-kind="${k}" title="放置${types[k].name}器件 · ${types[k].eq}">${badge(types[k])}${types[k].name}</button>`).join('');
$('types').innerHTML=kinds.map(k=>`<div class="row">${badge(types[k])}${types[k].name}<span class="eq">${types[k].eq}</span><span class="num" id="n${k}"></span></div>`).join('');
$('strip').innerHTML=kinds.map(k=>`<span id="s${k}" style="background:${types[k].color}"></span>`).join('');
const canvas=$('field'),view=new View(canvas),overview=new Overview();
let world=new Mirror(), running=true, speed=Infinity, mode='choose', add=null, drag=null, replay=null;
// Device memory is a coarse browser estimate. Reserve room for the OS, GC,
// the old world during a restart, and the existing graph. Never probe by OOM.
const heapLimit=performance.memory?.jsHeapSizeLimit || (navigator.deviceMemory||2)*2**29;
// Stress sample: about 1.7 GiB RSS for 109k dense devices. Leave
// roughly half the JS budget for restart, future expansion and garbage.
const initialLimit=Math.floor(heapLimit/2/(18*1024));
let selected,focus,panel='overview',noticeTimer,dirty=true,autoFrame=true;
const clock=ticks=>[Math.floor(ticks/108000),Math.floor(ticks/1800)%60,Math.floor(ticks/30)%60].map(n=>String(n).padStart(2,'0')).join(':');
const num=v=>Math.abs(v)>9999 ? v.toExponential(1) : v.toFixed(2);
const labelBit=v=>v>0?'A':v<0?'B':'未稳定';
const portName=p=>'端口 '+(p.index+1);
const idTag=n=>'#'+String(n).padStart(2,'0');
const small=()=>matchMedia('(max-width:850px)').matches;
function notice(msg,ms=2200){
  clearTimeout(noticeTimer);$('notice').textContent=msg;$('notice').hidden=!msg;
  if(ms)noticeTimer=setTimeout(()=>$('notice').hidden=true,ms);
}
function play(on){
  running=on;
  $('play').innerHTML=icon(on?'pause':'play',16)+(on?'暂停':'运行');
  $('state').textContent=replay?'回放中':on?'运行中':'已暂停';
  $('runstate').classList.toggle('paused',!on);
  syncClock(true);
}
function show(name,open=true) {
  panel=name;requestUpdate();
  for(const id of ['overview','inspection','events','params'])$(id).hidden=id!==name;
  $('settings').classList.toggle('chosen',name==='params');
  $('side').classList.toggle('open',open);
  $('side').scrollTop=0;
  if(name!=='inspection')selected=focus=null;
  dirty=true;
}
function modal(title,html) {
  $('modalTitle').textContent=title;$('content').innerHTML=html;$('modal').showModal();
}
$('close').onclick=()=>$('modal').close();
$('modal').onclick=e=>{
  if(e.target!==$('modal'))return;
  const r=e.target.getBoundingClientRect();
  if(e.clientX<r.left||e.clientX>r.right||e.clientY<r.top||e.clientY>r.bottom)$('modal').close();
};
$('reset').onclick=()=>{
  modal('重新开始',`<p>种子 ${world.config.seed} · ${world.initial.count} 个初始器件 · ${world.initial.scenario==='demo'?'示例回路':'随机散布'}</p>
  <button id="rebase" class="primary full">按起始参数重新开始</button>
  <button id="restart" class="outline full">按当前漂移值重新开始</button>
  <button id="rerun" class="outline full">回放本次实验 · ${clock(world.tick)}</button>
  <button id="newseed" class="outline full">换一个随机种子</button><p style="margin-top:12px">重新开始会替换当前世界。回放按原始参数重做本次操作，抵达当前步后暂停。</p>`);
  $('rebase').onclick=()=>{$('modal').close();start(world.base)};
  $('restart').onclick=()=>{$('modal').close();start(world.config)};
  $('rerun').disabled=world.tick===0;
  $('rerun').onclick=()=>{$('modal').close();start(world.initial,true)};
  $('newseed').onclick=()=>{$('modal').close();start({...world.config,seed:Math.floor(Math.random()*1e6)})};
};
$('help').onclick=()=>modal('信号世界 · 操作说明',`<h3>四方向运动与接线噪声</h3><p>机身只能朝上、下、左、右。一次最多移动一格，遇阻停下，转向每次顺时针 90°。在双方空谱的新线上各收到同一个随机相位的小脉冲，此后仅由信号运算推进。峰值低于 0.0008 的弱谱仍可放大，不触发运动、累计损耗或重置静默计时。</p><h3>无极性三稳态锁存器</h3><p>四端等价，初始与新生记忆均为空白。上一拍的记忆只改变现有载波的相位和幅度。每拍从四端实际频谱写入，下拍才影响预测。无载波时不主动发信。按 0 看锁存记忆，点选器件查看具体数值。A 与 B 是记号，颜色相同不代表遗传。</p><h3>累计漂移</h3><p>参数从当前值继续随机变化。设幅度为 0 即冻结。手调滑块设置新的漂移起点，重置菜单可选择按起始或当前值开局。按同一种子回放时自动重现全部漂移。</p><h3>观察与计算</h3><p>左上角选择视图，或用数字键 1～9 切换。图例按钮可收起色标。仿真和绘图独立运行。并行实验会暂停主世界，按当前参数从不同种子独立开局，关闭后恢复。</p>
<h3>9 · 最近邻信号场</h3><p>只有未连接端口感受空间信号。取最近另一台器件上峰值最强的完好端口，上一拍频谱乘以 1/D²。D 是接收端口到对方中心的距离，单位为格。近处静默器件也会遮挡远处信号，D 小于 1 时放大。点空闲端口可查看来源和距离。</p>
<h3>无极性端口与学习</h3><p>所有端口都能参与预测。线性器件用另一端口，叠加和乘积器件按环形编号取前、后端口。实际接线的两端各自预测，取两者平均。器件根据预测和均值的误差同步更新 a 和 b。参数面板将学习率设为 0 可冻结系数。不同结构可同时使用相同频率。</p><h3>实验与操作</h3>
<p>首次打开默认从随机散布开始，也可在参数中切换为预接四个回路的示例开局。空格暂停，→ 单步，滚轮缩放，F 恢复视野。</p>
<h3>网格与全速</h3><p>每格容纳一台器件，方向分 4 档。空白区域按需分配，器件可向初始视野之外生长。F 显示全部器件，点击缩放百分比回到中心。全速不限制步数，1× 为每秒 30 步。所有时间以模拟时间计算。</p>
<h3>静默断开</h3><p>连线两端的频谱持续为空时自动断开，向相反的轴向累积反冲，满 140 后下一步尝试分开一格，原端口对经过冷却才能重连。橙色波纹表示释放。可在参数中调节时间和反冲。</p>
<h3>器件自爆</h3><p>曾经激活的器件全部完好端口连续静默达到设定时间后自爆，默认 0.5 秒。玫红光圈标记原位置，绿色光点表示寿命转移。寿命由上下左右的存留器件均分，再均分给各自完好的端口。无邻居则消散。点击自爆记录查看去向。</p>
<h3>器件与端口</h3><p>点选器件检查信号、误差与损耗。拖动器件调整位置，拖动两个不同器件的空闲端口即可连接。线性器件有两个端口，叠加和乘积各三个，锁存器四个。</p>
<h3>运动与频率</h3><p>没有随机运动。端口本轮 MAV 进度在 5%～20% 时，1～${world.config.cutoff} Hz 驱动前进，${world.config.cutoff+1}～12 Hz 驱动顺时针旋转。按额定速度积累有效指令，无惯性。不够接线的吸引和过长的电缆可产生格点牵引。</p>
<h3>召唤与损毁</h3><p>MAV 累计流经信号的绝对值。每跨过一个召唤间隔，符合振幅条件的频率可生成器件，按上、下、左、右找空位。超过损毁值会永久断开该端口。</p>
<p>召唤频率按整数 Hz 计算：1～4 线性，5～8 叠加，9～12 乘积，启用锁存器时 13～14 锁存。同一端口同批候选中，13、14 Hz 优先，其余按频率升序。前三种器件的系数由相位决定。</p>`);
$('play').onclick=()=>play(!running);
$('step').onclick=()=>{play(false);post({type:'step'});requestUpdate()};
for(const b of $('speeds').children)b.onclick=()=>{
  speed=b.id==='maxSpeed'?Infinity:parseFloat(b.textContent);syncClock();
  for(const item of $('speeds').children)item.classList.toggle('chosen',item===b);
};
function fit(){autoFrame=true;view.focusAll(world);dirty=true}
$('fit').onclick=fit;
$('percent').onclick=()=>{autoFrame=false;view.x=view.y=0;view.zoom=1;dirty=true};
$('plus').onclick=()=>{autoFrame=false;view.changeZoom(1.2);dirty=true};
$('minus').onclick=()=>{autoFrame=false;view.changeZoom(1/1.2);dirty=true};
$('drawer').onclick=()=>{if($('side').classList.contains('open'))$('side').classList.remove('open');else show('overview')};
function tool(name,kind=null){
  mode=name;add=kind;
  for(const k of ['choose','hand'])$(k).classList.toggle('chosen',mode===k);
  for(const b of $('palette').querySelectorAll('button'))b.classList.toggle('chosen',add===b.dataset.kind);
  $('layeropts').hidden=true;
  canvas.style.cursor=kind?'crosshair':mode==='hand'?'grab':'default';
  if(small())$('side').classList.remove('open');
  notice(kind?'点击空位放置'+types[kind].name+'器件 · Esc 退出':'',0);dirty=true;
}
$('choose').onclick=()=>tool('choose');
$('hand').onclick=()=>tool('hand');
$('palette').onclick=e=>{const k=e.target.closest('button')?.dataset.kind;if(k)tool(k===add?'choose':'add',k===add?null:k)};
$('layers').onclick=()=>{$('layeropts').hidden=!$('layeropts').hidden};
for(const [key,label] of Object.entries({grid:'点阵网格',flow:'信号流动',labels:'器件编号'})) {
  const l=document.createElement('label');
  l.innerHTML=`<input type="checkbox" ${view.options[key]?'checked':''}>${label}`;
  l.firstChild.onchange=e=>{view.options[key]=e.target.checked;dirty=true};
  $('layeropts').appendChild(l);
}
function pointer(e){
  const r=canvas.getBoundingClientRect();
  const pos=view.screenToWorld(e.clientX-r.left,e.clientY-r.top,world);
  view.pos=pos;dirty=true;
  if(world.fast){
    if(e.type==='wheel'||drag?.pan||mode==='hand'||e.button===1)return {...pos,d:null,p:null};
    const index=world.fast.nearest(pos.x,pos.y);
    if(index<0)return {...pos,d:null,p:null};
    if(e.type==='pointermove'&&!drag)return {...pos,d:true,p:null};
    world.expand();
  }
  return {...pos,...view.hit(pos,world)};
}
canvas.addEventListener('wheel',e=>{
  e.preventDefault();autoFrame=false;view.changeZoom(Math.exp(-.0014*e.deltaY),e.offsetX,e.offsetY);pointer(e);
},{passive:false});
canvas.onpointerdown=e=>{
  $('layeropts').hidden=true;
  if(small()&&$('side').classList.contains('open')){$('side').classList.remove('open');return}
  const {x,y,d,p}=pointer(e);
  autoFrame=false;
  if(add) {
    if(!edit({type:'add',kind:add,x,y}))notice('这里没有足够空间');
    return;
  }
  canvas.setPointerCapture(e.pointerId);
  const pan=mode==='hand'||e.button===1||!d;
  drag={x:e.clientX,y:e.clientY,pan,px:view.x,py:view.y,d,p,moved:false};
  if(!pan) Object.assign(drag,{dx:d.x-x,dy:d.y-y,pin:d.pinned,wire:p&&!p.peer&&!p.broken});
};
canvas.onpointermove=e=>{
  const {x,y,d,p}=pointer(e);
  if(!drag) {
    canvas.style.cursor=add?'crosshair':mode==='hand'?'grab':p?'crosshair':d?'pointer':'default';
    return;
  }
  const dx=e.clientX-drag.x,dy=e.clientY-drag.y;
  if(!drag.moved&&Math.hypot(dx,dy)<4)return;
  drag.moved=true;
  if(drag.pan){view.x=drag.px+dx;view.y=drag.py+dy;canvas.style.cursor='grabbing'}
  else if(!drag.wire)edit({type:'move',id:drag.d.id,x:x+drag.dx,y:y+drag.dy,pin:true});
};
canvas.onpointerup=canvas.onpointercancel=e=>{
  if(!drag)return;
  const {p}=pointer(e),g=drag;drag=null;
  if(g.pan){if(!g.moved&&mode==='choose')show('overview',false);return}
  if(!world.get(g.d.id))return;
  if(!g.moved)inspect(g.d,g.p);
  else if(g.wire) {
    if(!p||!edit({type:'wire',id:g.d.id,port:g.p.index,other:p.device,target:p.index}))notice('请连接两个不同器件的空闲端口');
  } else edit({type:'move',id:g.d.id,x:g.d.x,y:g.d.y,pin:g.pin});
};
canvas.onpointerleave=()=>{if(!drag){view.pos={x:-1e3,y:-1e3};dirty=true}};
window.addEventListener('keydown',e=>{
  if(document.querySelector('dialog[open]')||['INPUT','SELECT','TEXTAREA'].includes(e.target.tagName))return;
  if(e.key==='0'){switchMode('memory');return}
  if(/^[1-9]$/.test(e.key)){switchMode(Object.keys(modes)[Number(e.key)-1]);return}
  if(e.code==='Space'){e.preventDefault();if(!e.repeat)play(!running)}
  if(e.key==='ArrowRight'){e.preventDefault();$('step').click()}
  if(e.key==='Escape'){tool('choose');show('overview',false)}
  if(e.code==='KeyH')tool('hand');
  if(e.code==='KeyV')tool('choose');
  if(e.code==='KeyF')fit();
});
const back=`<button class="back">${icon('left',16)}世界概览</button>`;
$('side').addEventListener('click',e=>{
  if(e.target.closest('.back'))show('overview');
  const explosion=e.target.closest('[data-burst]');
  if(explosion){
    const info=JSON.parse(explosion.dataset.burst);
    autoFrame=false;
    view.x=(world.width/2-info.x)*view.scale;view.y=(world.height/2-info.y)*view.scale;
    dirty=true;
    const shares=info.recipients.map(r=>`<div class="pair">器件 ${idTag(r.id)}<b>+${num(r.amount)} MAV</b></div>`).join('');
    modal(idTag(info.id)+' 自爆 · '+clock(info.tick),`<p>剩余寿命 ${num(info.remaining)} MAV，实际分配 ${num(info.shared)} MAV。</p>`+
      (shares||'<p>四邻没有可接收的器件，剩余额度已消散。</p>'));
    return;
  }
  const entry=e.target.closest('[data-device]');
  if(entry){
    const d=world.get(+entry.dataset.device);
    if(!d)return notice('器件已消失');
    inspect(d);
    view.x=(world.width/2-d.x)*view.scale;view.y=(world.height/2-d.y)*view.scale;
  }
});
function inspect(d,p){
  if(world.detailId!==d.id){
    pendingInspect={id:d.id,index:p?.index};
    requestUpdate();
    return;
  }
  autoFrame=false;
  selected=d;focus=p||d.ports.find(p=>!p.peer&&p.spectrum.size)||d.ports.find(p=>p.spectrum.size)||d.ports.find(p=>!p.broken)||d.ports[0];
  show('inspection');
  const t=types[d.kind],o=d.origin;
  $('inspection').innerHTML=`<div class="section">${back}
  <div class="title"><div class="row">${badge(t)}<h2>${t.name} ${idTag(d.id)}</h2><span class="eq">${t.eq}</span></div></div>
  <p style="margin-top:10px">${o?`${clock(d.born)} 由 ${idTag(o.id)} · 端口 ${o.port+1} 召唤<br>${o.frequency} Hz · 相位 ${num(o.phase)} rad`:d.manual?'手动添加':d.example?'初始示例回路':'初始散布'}</p>
  <div id="modeInfo"></div><div ${d.kind==='latch'?'hidden':''} class="pair">系数 a <input type="number" aria-label="系数 a" id="coefA" step="any" min="-10" max="10" value="${d.a}"></div>
  ${d.kind==='sum'?`<div class="pair">系数 b <input type="number" aria-label="系数 b" id="coefB" step="any" min="-10" max="10" value="${d.b}"></div>`:''}
  <div class="pair">驱动指令<b id="drive"></b></div>
  <div class="controls"><button class="outline" id="pin"></button><button class="outline danger" id="remove">移除器件</button></div></div>
  <div class="section"><div class="title"><h2>端口</h2><span id="linkinfo" class="muted"></span></div>
  <div class="ports">${d.ports.map(q=>`<button class="${q===focus?'chosen':''}" title="端口 ${q.index+1}">${portName(q)}</button>`).join('')}</div>
  <div class="pair">瞬时信号<b class="mono" id="signal"></b></div>
  <canvas class="scope" id="detailChart"></canvas><div class="axis"><span>−3 s</span><span>现在</span></div>
  <div class="pair">累计 MAV<b class="mono" id="damage"></b></div><div class="track"><div id="wear"></div></div>
  <div class="pair">本轮召唤进度<b class="mono" id="progress"></b></div>
  <div class="track" style="background:linear-gradient(90deg,#ececf7 5%,#a2eada 5% 20%,#ececf7 20%)"><div id="cycle"></div></div>
  <p class="muted" style="margin-top:5px">驱动区间 5%～20%</p>
  <div class="pair"><b>频率</b><b>振幅</b><b>相位</b></div><div id="spectrum"></div>
  <button id="cut" class="outline full" style="margin-top:12px">断开连接</button></div>`;
  for(const [i,b] of [...$('inspection').querySelectorAll('.ports button')].entries())b.onclick=()=>{
    focus=d.ports[i];
    for(const node of b.parentElement.children)node.classList.toggle('chosen',node===b);
    dirty=true;
  };
  for(const key of ['a','b']){
    const el=$('coef'+key.toUpperCase());
    if(el)el.onchange=()=>{
      if(el.value===''||!el.checkValidity()){el.value=d[key];notice('请输入 −10 到 10 的数值');return}
      edit({type:'device',id:d.id,key,value:+el.value});
    };
  }
  $('pin').onclick=()=>edit({type:'device',id:d.id,key:'pinned',value:!d.pinned});
  $('remove').onclick=()=>{edit({type:'remove',id:d.id});show('overview',false)};
  $('cut').onclick=()=>{if(edit({type:'cut',id:d.id,port:focus.index}))notice('已断开，靠近时仍会再次吸引')};
  updateInspector();
}
function updateInspector(){
  const p=focus,d=selected;
  if(world.detailId!==d.id)return;
  const fields=['初代 '+idTag(d.rootId)+' · 第 '+d.generation+' 代','年龄 '+((world.tick-d.born)/30).toFixed(1)+' s','朝向 '+['右','下','左','上'][Math.round(d.angle*2/Math.PI)&3]];
  const wait=world.config.burstSeconds;
  const inactivity=d.lastActive<0?'尚未激活':d.lastActive===world.tick?'信号活跃':
    wait?'静默中 · 距自爆 '+(Math.max(0,Math.round(30*wait)-world.tick+d.lastActive)/30).toFixed(2)+' s':'静默中 · 自爆关闭';
  fields.push(inactivity,'累计获赠 '+num(d.received)+' MAV');
  if(d.bonus>0)fields.push('每个完好端口阈值 +'+num(d.bonus));
  if(view.mode==='network')fields.unshift('结构 '+idTag(d.component)+' · '+d.groupSize+' 台');
  if(view.mode==='heat')fields.unshift('本格近 10 秒生成 '+d.birthCount+' 台');
  for(const key of ['a','b']){
    const el=$('coef'+key.toUpperCase());
    if(el&&document.activeElement!==el)el.value=String(+d[key].toPrecision(7));
  }
  if(p.peer){
    fields.unshift('预测 '+num(p.predicted)+' · 均值 '+num(p.target),
      '反传误差 '+p.error.toPrecision(4)+(d.kind==='latch'?'':' · 学习率 '+world.config.learningRate));
  }else if(!p.broken){
    if(p.fieldId)fields.unshift('最近元件 '+idTag(p.fieldId)+' · D = '+p.fieldDistance.toFixed(3)+' 格',
      'V = '+(p.fieldPeak*p.fieldDistance**2).toPrecision(4)+' · V/D² = '+p.fieldPeak.toPrecision(4));
    else fields.unshift('尚无邻居采样');
  }
  if(view.mode==='wear')fields.unshift('最高损耗 '+(100*d.wear).toFixed(1)+'%');
  if(['frequency','amplitude'].includes(view.mode))fields.unshift(d.hz<0?'无信号':'主频 '+d.hz+' Hz · 振幅 '+d.amp.toPrecision(3));
  const delta=x=>x===0?'0':(x>0?'+':'')+x.toPrecision(3);
  if(d.kind==='latch'){
    fields.unshift('第 '+world.tick+' 步 · 锁存 '+labelBit(d.level)+' · m = '+d.memory.toFixed(4)+' · 已保持 '+d.held+' 步',
      '本拍写入驱动 '+d.excitation.toFixed(4),
      d.firstAt?'首次连续 3 步稳定 '+labelBit(d.firstSign)+' · 第 '+d.firstAt+' 步':'尚未连续稳定 3 步');
    if(d.origin?.parentSign!==undefined)fields.push('召唤前亲代记号 '+labelBit(d.origin.parentSign)+' · 新生记忆为 0');
  }else fields.push('本拍 Δa '+delta(d.deltaA)+(d.kind==='sum'?' · Δb '+delta(d.deltaB):''));
  $('modeInfo').innerHTML=fields.join('<br>');
  if(!world.get(d.id)){show('overview',false);notice('选中的器件已全部损毁');return}
  $('signal').textContent=num(p.value);
  const quiet=p.quiet;
  $('linkinfo').textContent=p.broken?'永久损毁':p.peer?'连接至 '+idTag(p.peer.device)+(quiet?' · 静默 '+(quiet/30).toFixed(1)+' s':''):'空闲';
  $('drive').textContent=d.pinned?'已固定':[d.forward?'前进':'',d.turn?'旋转':''].filter(Boolean).join(' + ')||'无';
  $('pin').textContent=d.pinned?'解除固定':'固定位置';
  const limit=p.limitAtBreak??d.limit;
  $('damage').textContent=num(p.mav)+' / '+num(limit);
  const progress=100*(p.mav%world.config.interval)/world.config.interval;
  $('progress').textContent=progress.toFixed(1)+'%';
  $('wear').style.width=Math.min(100,p.mav/limit*100)+'%';
  $('cycle').style.width=progress+'%';
  $('spectrum').innerHTML=[...p.spectrum].sort((a,b)=>a[0]-b[0]).map(([f,t])=>
    `<div class="pair mono"><span>${f} Hz</span><span>${num(t.amplitude)}</span><span>${num(t.phase)} rad</span></div>`).join('')||'<p>暂无频率分量</p>';
  $('cut').hidden=!p.peer;
  chart($('detailChart'),p.history,90,true,types[d.kind].color);
}
const inputs=parameters;
const driftInputs=[['jitterSeconds','间隔 · 模拟秒',1,120,1],['jitterPercent','单次幅度 · %',0,20,1]];
function updateParams(){
  const cfg=world.config;
  const active=cfg.jitterPercent>0;
  const left=Math.max(0,(world.nextJitter-world.tick)/30);
  $('driftInfo').textContent=active?'已调整 '+world.jitterCount+' 次 · 下次 '+left.toFixed(1)+' 秒后':'漂移已关闭，保留当前值';
  const toggle=$('driftToggle');
  toggle.textContent=active?'暂停漂移':'开启漂移';
  toggle.classList.toggle('chosen',active);
  for(const [key] of [...inputs,...driftInputs]){
    const slider=$('p_'+key);
    if(dragging===slider)continue;
    const value=cfg[key];
    if(+slider.value!==value)slider.value=value;
    const label=$('v_'+key);
    if(label)label.textContent=value;
    const ref=$('ref_'+key);
    if(ref)ref.textContent=world.base[key];
  }
}
let dragging=null,lastPercent=defaults.jitterPercent;
$('settings').onclick=()=>{
  if(panel==='params'&&(!small()||$('side').classList.contains('open')))return show('overview',false);
  show('params');
  const cfg=world.config;
  $('params').innerHTML=`<div class="section">${back}<div class="title"><h2>累计漂移</h2><button id="driftToggle">暂停漂移</button></div>
  <p id="driftInfo" class="tip"></p>
  ${driftInputs.map(([key,label,min,max,step])=>`<label class="pair" for="p_${key}">${label}<span><b id="v_${key}">${cfg[key]}</b></span></label>
  <input id="p_${key}" type="range" min="${min}" max="${max}" step="${step}" value="${cfg[key]}">`).join('')}
  <p class="tip">按上一轮数值继续随机变化，越界反弹。关闭的项目保持为 0，频率累积到整数档才生效。</p>
  <div class="title paramTitle"><h2>实时参数</h2><span class="tip">起始 → 当前</span></div>
  <p class="tip">每格 1 字节，机身有四种朝向。<br>地图边长 ${world.grid.side.toLocaleString()} 格，器件状态另计。</p>
  <p class="tip">连接处取两端预测的平均值，误差只用于本器件学习。空闲端口按 V/D² 接收最近元件的信号。</p>
  <p class="tip">自爆与连线断开独立计时，调短或重开时按上次活跃时间计算。</p>
  ${inputs.map(([key,label,min,max,step])=>`<label class="pair" for="p_${key}">${label}<span><small class="tip" id="ref_${key}">${world.base[key]}</small> → <b id="v_${key}">${cfg[key]}</b></span></label>
  <input id="p_${key}" type="range" min="${min}" max="${max}" step="${step}" value="${cfg[key]}">`).join('')}
  <button class="full outline" id="restore">恢复默认参数</button></div>
  <div class="section"><h3>新实验</h3>
  <div class="pair">初始布局<select id="scenario"><option value="demo">示例回路</option><option value="random">随机散布</option></select></div>

  <div class="pair">锁存器<select id="latchMode"><option value="on">启用记忆</option><option value="blank">四端空白对照</option><option value="off">关闭锁存器</option></select></div>
  <p class="tip">开启时散布序号每四台中一台为锁存器，13～14 Hz 可召唤，同一批优先占位。空白对照固定 m = 0，保留相同端口与召唤频段。</p>
  <div class="pair">接线噪声幅度<select id="noise"><option value="0">0 · 关闭</option><option value="0.00001">0.00001</option><option value="0.0001">0.0001 · 默认</option><option value="0.0005">0.0005</option></select></div>
  <p class="tip">新接通的空谱线只扰动一次，弱信号仍参与运算。随机散布关闭噪声后没有初始信号源。</p>
  <div class="pair">初始器件数<input id="initial" type="number" min="0" max="${initialLimit}" value="${cfg.count}"></div>
  <p class="tip">按浏览器内存估算，初始最多 ${initialLimit.toLocaleString()} 台。超大世界建议单组运行，按 6 和 F 查看全景。</p>
  <div class="pair">随机种子<input id="newSeed" type="number" min="0" max="4294967295" value="${cfg.seed}"></div>
  <p id="explain"></p>
  <button class="primary full" id="apply">开始新实验</button>
  </div>`;
  $('scenario').value=cfg.scenario;
  $('latchMode').value=cfg.latchMode;
  $('noise').value=String(cfg.noise);
  $('scenario').onchange=()=>$('explain').textContent=$('scenario').value==='demo'?'包含预接的反馈回路，便于即时观察信号。':'无预设连线。静止时可尝试调大吸引距离至 100，或手动拖动连线。';
  $('scenario').onchange();
  for(const [key] of [...inputs,...driftInputs]){
    const el=$('p_'+key);
    el.onpointerdown=()=>{dragging=el};
    el.onpointerup=el.onpointercancel=el.onlostpointercapture=()=>{dragging=null};
    el.oninput=()=>{
      $('v_'+key).textContent=el.value;
      if(key==='jitterPercent'&&+el.value>0)lastPercent=+el.value;
      edit({type:'config',key,value:+el.value});
    };
  }
  $('driftToggle').onclick=()=>{
    const percent=$('p_jitterPercent');
    percent.value=+percent.value?0:lastPercent;
    percent.oninput();
  };
  $('restore').onclick=()=>{
    for(const [k] of [...inputs,...driftInputs]){$('p_'+k).value=defaults[k];$('p_'+k).oninput()}
    notice('已恢复初始参数，重新计时');
  };
  updateParams();
  $('apply').onclick=()=>{
    for(const id of ['initial','newSeed']){
      $(id).required=true;if(!$(id).reportValidity())return;
    }
    start({...world.config,noise:+$('noise').value,latchMode:$('latchMode').value,scenario:$('scenario').value,seed:+$('newSeed').value,count:+$('initial').value});
  };
};
function eventHTML(e){
  const a=idTag(e.id);
  if(e.type==='burst')return `<button class="event" data-burst='${JSON.stringify(e)}' title="查看寿命去向"><b style="background:#d53a82"></b><span>${a} 自爆 · ${e.recipients.length?'分给 '+e.recipients.length+' 台':'无邻居'}</span><time>${clock(e.tick)}</time></button>`;
  const [text,col]={
    link:[a+' 与 '+idTag(e.other)+' 连接','#6f56dc'],
    release:[a+' 与 '+idTag(e.other)+' 静默断开','#e68126'],
    pulse:[a+' 接线噪声 · '+e.frequency+' Hz','#19ab99'],
    cut:[a+' 断开连接','#7e8ba0'],remove:[a+' 手动移除','#8991a4'],
    break:[a+' 端口 '+(e.port+1)+' 损毁','#e46067'],
    gone:[a+' 全部损毁','#e46067'],birth:[a+' 召唤 '+idTag(e.child)+' · '+e.frequency+' Hz','#16ac94'],
    add:[a+' 手动添加','#6f56dc']
  }[e.type];
  return `<button class="event" data-device="${e.child??e.id}"><b style="background:${col}"></b><span>${text}</span><time>${clock(e.tick)}</time></button>`;
}
$('more').onclick=()=>{
  show('events');
  $('events').innerHTML=`<div class="section">${back}<div class="title"><h2>事件记录</h2><select id="filter"><option value="">全部事件</option><option value="pulse">接线噪声</option><option value="link">连接</option><option value="birth">召唤</option><option value="break">端口损毁</option><option value="gone">器件消失</option></select></div>
    <p id="totals" style="margin:12px 0"></p><p class="muted">保留最新 350 条，点击定位器件</p><div id="fullLog"></div></div>`;
  $('filter').add(new Option('静默断开','release'));
  $('filter').add(new Option('器件自爆','burst'));
  $('filter').onchange=()=>{requestUpdate();lastLog=null};
};
let lastLog;
function updatePanels() {
  if(autoFrame&&world.fast){
    const [l,r,t,b]=world.fast.bounds,s=view.scale;
    if([l,r].some(x=>Math.abs((x-world.width/2)*s+view.x)+25*s>view.fitWidth/2)
      ||[t,b].some(y=>Math.abs((y-world.height/2)*s+view.y)+25*s>view.fitHeight/2))view.focusAll(world);
  }else if(autoFrame&&world.devices.length){
    // Only reframe when growth reaches a viewport edge. Keep still between
    // expansions and stop tracking immediately upon manual interaction.
    const scale=view.scale;
    for(const d of world.devices){
      if(Math.abs((d.x-world.width/2)*scale+view.x)+25*scale>view.fitWidth/2 ||
         Math.abs((d.y-world.height/2)*scale+view.y)+25*scale>view.fitHeight/2){
        view.focusAll(world);
        break;
      }
    }
  }
  $('timer').textContent=clock(world.tick);
  $('percent').textContent=view.zoom<.01?'<1%':Math.round(view.zoom*100)+'%';
  const drift=world.config.jitterPercent;
  $('driftBadge').textContent=drift?'累计漂移 '+world.jitterCount+' 次 · 每 '+world.config.jitterSeconds+' 秒 ±'+drift+'%':'累计漂移已暂停';
  if(panel==='params')return updateParams();
  if(panel==='inspection')return updateInspector();
  if(panel==='events') {
    const s=world.stats;
    $('totals').textContent=`自爆 ${s.burst} · 分配 ${num(s.shared)} MAV · 消散 ${num(s.wasted)} MAV · 噪声脉冲 ${s.pulse} · 召唤 ${s.birth} · 无空位 ${s.blocked} · 损毁 ${s.break} · 全损消失 ${s.gone} · 静默断开 ${s.release}`;
    if(lastLog!==world.events[0]||!$('fullLog').innerHTML){
      lastLog=world.events[0];
      const logs=$('filter').value==='burst'&&world.burstLog?world.burstLog:world.events;
      $('fullLog').innerHTML=logs.filter(e=>!$('filter').value||e.type===$('filter').value).map(eventHTML).join('')||'<p>暂无记录</p>';
    }
    return;
  }
  const {counts,edges,active}=world;
  $('seed').textContent='SEED '+world.config.seed;
  $('released').textContent='静默断开 '+world.stats.release;
  $('bursts').textContent='自爆 '+world.stats.burst;
  $('shared').textContent='已分配 '+num(world.stats.shared)+' MAV';
  $('memory').textContent='网格 '+(world.grid.bytes/1024).toLocaleString()+' KiB';
  const population=world.fast?.count??world.devices.length;
  $('stats').classList.toggle('large',population>=10000);
  $('count').textContent=population;
  $('links').textContent=edges;
  $('active').textContent=active;
  for(const k of kinds){
    $('n'+k).textContent=counts[k];
    $('s'+k).style.flex=counts[k];
    $('s'+k).hidden=!counts[k];
  }
  const [minus,neutral,plus]=world.memoryCounts;
  $('memoryBadge').textContent=world.config.latchMode==='off'?'锁存已关闭':('锁存 · A '+plus+'　B '+minus+'　未稳定 '+neutral);
  $('power').textContent=num(world.history.at(-1)??0);
  chart($('trace'),world.history,180);
  const h=world.events.slice(0,5).map(eventHTML).join('')||'<p>等待器件连接</p>';
  if($('log').innerHTML!==h)$('log').innerHTML=h;
}


// Show only the requested projection. Inactive overlays have no scan or
// drawing loop. The sampling window and age remain simulation-time based.
let wanted='network',legendOpen=true,pendingInspect=null;
for(const [i,[key,layer]] of Object.entries(modes).entries()){
  $('mode').add(new Option((key==='memory'?0:i+1)+'  '+layer.name,key));
}
function updateKey(){
  const layer=modes[wanted];
  $('mode').value=wanted;
  $('legend').hidden=!legendOpen;
  $('showKey').classList.toggle('chosen',legendOpen);
  $('showKey').setAttribute('aria-expanded',String(legendOpen));
  $('legend').innerHTML='<div id="legend-text"></div><div id="legend-list"></div><div id="legend-extra"></div>';
  $('legend-text').textContent=layer.hint;
  $('legend-list').className=wanted==='frequency'?'freq':'';
  for(const item of layer.items){
    const el=document.createElement('span'),swatch=document.createElement('b');
    swatch.style.background=item.color;el.append(swatch,item.label);$('legend-list').append(el);
  }
}
function switchMode(next){
  wanted=next;legendOpen=next!=='type';updateKey();requestUpdate();
  $('layeropts').hidden=true;
}
$('mode').onchange=e=>{switchMode(e.target.value);e.target.blur()};
$('showKey').onclick=()=>{legendOpen=!legendOpen;updateKey();dirty=true};
updateKey();

let worker,local,epoch=0,seq=-1,waiting=false,force=true,spare=null,ready=false;
let stamp=performance.now(),frames=0,baseTick=0,lastPanel=0,drawVersion=0;
function resetMeter(){stamp=performance.now();frames=0;baseTick=world.tick||0}
function post(msg,transfers=[]){
  msg.epoch=epoch;
  if(worker)worker.postMessage(msg,transfers);
  else local(msg);
}
function syncClock(explicit=false) {
  post({type:'clock',speed,running:running&&!document.hidden&&!document.querySelector('dialog[open]'),explicit});
  requestUpdate();
}
function edit(action){
  if(!ready)return false;
  if(action.type==='add'&&!world.clear(action.x,action.y))return false;
  if(action.type==='config')world.base[action.key]=world.config[action.key]=action.value;
  post({type:'edit',action});requestUpdate();
  return true;
}
function requestUpdate(){force=true;dirty=true}
function ask(){
  if(waiting||(!force&&(!running||document.hidden||document.querySelector('dialog[open]'))))return;
  waiting=true;
  const buffer=spare;spare=null;
  post({type:'frame',mode:wanted,tick:world.tick,force,seq,
    burstLog:panel==='events'&&$('filter')?.value==='burst',
    selected:pendingInspect?.id??selected?.id,overview:panel==='overview',log:panel==='events',buffer},buffer?[buffer]:[]);
  force=false;
}
function start(opts,record=false,example=null){
  epoch++;ready=false;waiting=false;seq=-1;drag=null;replay=record;pendingInspect=null;
  world=new Mirror();world.tick=0;world.config={...opts};world.initial={...opts};world.base={...opts};
  $('palette').querySelector('[data-kind="latch"]').disabled=opts.latchMode==='off';
  post({type:'start',config:opts,replay:record});
  show('overview',false);tool('choose');autoFrame=true;
  play(!example);
  if(example){
    switchMode('memory');
    pendingInspect={id:example.id,index:0,zoom:true,source:example.source};
    // Replay actual steps through the same runner, never load a fitted state.
    for(let i=0;i<example.at;i++)post({type:'step'});
  }
  resetMeter();ask();
}
function receive(msg){
  if(msg.epoch!==epoch)return;
  if(msg.type==='finished'){
    replay=null;play(false);notice('回放完成');return;
  }
  if(msg.type==='interrupted'){
    replay=null;play(running);notice('已结束回放，从当前状态继续');return;
  }
  if(msg.type==='rejected'){
    notice(msg.action==='wire'?'请连接空闲端口，冷却期间不能原样重连':'该位置或器件已变化');return;
  }
  waiting=false;
  if(msg.type==='skip'){spare=msg.buffer;return}
  const data=msg.data;
  spare=data.buffer;
  if(data.mode!==wanted){force=true;return}
  if(!running||data.mode!==view.mode||seq!==msg.seq)dirty=true;
  seq=msg.seq;
  if(data.mode==='network'&&data.count>=8000&&!selected&&!pendingInspect&&!drag?.wire&&!add&&
      (autoFrame||view.scale<.08)&&!data.selected)world.acceptOverview(data,overview);
  else world.accept(data);
  view.mode=wanted;
  if(!ready){ready=true;view.resize(world);fit()}
  if(pendingInspect?.zoom&&data.selected?.origin?.id!==pendingInspect.source){
    pendingInspect=null;notice('本次浮点轨迹与示例不同，定位已取消。',4500);
  }
  if(pendingInspect&&data.selected?.id===pendingInspect.id){
    const d=world.get(pendingInspect.id),p=d?.ports[pendingInspect.index];
    if(d&&pendingInspect.zoom){
      view.zoom=Math.min(5,1.55/view.base);
      view.x=(world.width/2-d.x)*view.scale;view.y=(world.height/2-d.y)*view.scale;
    }
    pendingInspect=null;
    if(d){view.prepareLayer(world);inspect(d,p)}
  }else if(pendingInspect&&!world.get(pendingInspect.id))pendingInspect=null;
  if(selected&&!world.get(selected.id)){show('overview',false);notice('选中的器件已消失')}
}
worker=new Worker('./sim-worker.cjs',{name:'signal-world-native'});
worker.onmessage=({data})=>receive(data);
worker.onerror=e=>{
  running=false;notice('C++ 仿真线程异常: '+(e.message||'未知错误'),0);
};
$('engineState').textContent='C++17 多线程内核';
$('memoryBadge').onclick=()=>{switchMode('memory');if(small())show('overview',false)};
$('memoryStudy').onclick=()=>{
  modal('四方向实验 · 随机散布',`<p>从相同的 42 台器件出发。接通、占位与信号更新均按正常规则重算。重新开始会替换当前实验。</p>
    <button class="outline full" id="sampleHeld">种子 1018 · 第 215 步查看 #247</button>
    <button class="outline full" id="sampleChild">种子 1018 · 第 222 步查看 #340</button>
    <p>这条同号谱系为 #190 → #247 → #340。离线对照中第一段通过反转与移除检验，第二段未通过。按钮重放自然轨迹。</p>
    <button class="primary full" id="noiseRun">种子 173 · 开启接线噪声</button>
    <button class="outline full" id="silentRun">种子 173 · 关闭噪声对照</button>
    <p>以相同种子重开会恢复相同布局。关闭噪声仍有吸引和接线，但不会自动注入信号。按 6 查看连接结构，0 查看记忆。</p>`);
  for(const [name,id,source,at] of [['sampleHeld',247,190,215],['sampleChild',340,247,222]])
    $(name).onclick=()=>{$('modal').close();start({...defaults,scenario:'random',seed:1018},false,{id,source,at})};
  for(const [name,noise] of [['noiseRun',defaults.noise],['silentRun',0]])
    $(name).onclick=()=>{$('modal').close();start({...defaults,scenario:'random',noise})};
};
$('driftBadge').onclick=()=>$('settings').click();
$('emergence').onclick=()=>{
  const dialog=$('labDialog'), frame=dialog.querySelector('iframe');
  const channel=new MessageChannel();
  let lab=null;
  channel.port1.onmessage=({data})=>{
    if(!lab) {
      lab=new Worker('./lab-worker.cjs',{name:'涌现实验'});
      lab.onmessage=e=>channel.port1.postMessage(e.data);
      lab.onerror=()=>channel.port1.postMessage({error:'原生实验启动失败，请重新编译内核。'});
    }
    lab.postMessage(data);
  };
  frame.onload=()=>frame.contentWindow.postMessage('signal-world-lab','*',[channel.port2]);
  frame.src='../experiments/index.html';
  dialog.showModal();
  syncClock();
  $('labClose').onclick=()=>dialog.close();
  dialog.onclose=()=>{
    channel.port1.close();
    lab?.terminate();
    frame.onload=null;
    frame.removeAttribute('src');
    syncClock();
  };
};
$('batch').onclick=()=>{
  if(!ready)return;
  const dialog=openBatch(world.config);
  syncClock();
  dialog.addEventListener('close',()=>syncClock(),{once:true});
};
new MutationObserver(()=>syncClock()).observe($('modal'),{attributes:true,attributeFilter:['open']});
document.addEventListener('visibilitychange',()=>{syncClock();resetMeter()});
function loop(now){
  if(ready){
    const changed=world.version!==drawVersion;
    if(dirty||changed)view.prepareLayer(world);
    if(dirty||now-lastPanel>=135){
      updatePanels();lastPanel=now;
      if(wanted==='network'&&view.mode===wanted){
        const {count,largest}=view.layer.network;
        $('legend-extra').textContent=`${count} 个结构（含单体）· 最大 ${largest} 台`+(world.fast&&view.gpu?' · GPU':'');
      }
      if(wanted==='field'&&view.mode===wanted){
        $('legend-extra').textContent='接收端口 '+view.layer.receivers+' · V/D²'+(focus?.sourceId?' · 来源 '+idTag(focus.sourceId):'');
      }
    }
    if(dirty||changed){
      view.draw(world,selected,focus,drag,add);
      frames++;drawVersion=world.version;
    }
    if(now-stamp>=(running&&(world.fast?.count??world.devices.length)>=8000?3000:750)){
      const secs=(now-stamp)/1000;
      const showRate=x=>x<10?x.toFixed(1):Math.round(x).toLocaleString();
      $('fps').textContent=showRate(frames/secs)+' FPS';
      $('steps').textContent=showRate((world.tick-baseTick)/secs)+' 步/秒';
      const heap=performance.memory;
      if(running&&heap?.usedJSHeapSize>heapLimit*.85) {
        play(false);notice('接近浏览器内存上限，已暂停以保留现场',0);
      }
      resetMeter();
    }
    dirty=false;
  }
  ask();requestAnimationFrame(loop);
}
new ResizeObserver(()=>{if(ready){view.resize(world);dirty=true}}).observe(canvas);
start({...defaults,scenario:'random'});
requestAnimationFrame(loop);



