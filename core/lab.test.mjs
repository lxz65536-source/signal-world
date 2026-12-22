import assert from 'node:assert/strict';
import {test} from 'node:test';
import {createRequire} from 'node:module';
import model from '../desktop/lab-model.cjs';

const core=createRequire(import.meta.url)('./build/signal_core.node');
const bridge=[-1,4,3,4,1], ring=[-1,0,3,3,1];
const signed=f=>f.cells.map(([x,y,s])=>[x,y,s]);
const shifted=(f,dx,dy,flip=1)=>signed(f).map(([x,y,s])=>[x+dx,y+dy,s*flip]);
const order=(a,b)=>a[0]-b[0]||a[1]-b[1];

test('二分及四分保留整场位置、接线和极性，全部子结构均可独立继续',()=>{
  for(const [rule,t,links,offsets] of [
    [bridge,6,7,[[0,-4],[0,4]]],
    [ring,4,4,[[0,-6],[0,6],[-6,0],[6,0]]]
  ]) {
    const a=model.phase(144,rule,10),src=a[t],out=a[10];
    assert.equal(a[0].cells.length,7);
    assert.equal(src.links,links);
    assert.equal(src.cells.length,8);
    assert.equal(out.links,links*offsets.length);
    assert.deepEqual(signed(out),offsets.flatMap(([x,y])=>shifted(src,x,y)).sort(order));
    assert.ok(out.cells.every(c=>c[4]>t));
    for(const [dx,dy] of offsets) {
      const keep=new Set(shifted(src,dx,dy).map(p=>p.join()));
      const ids=out.cells.filter(p=>!keep.has(p.slice(0,3).join())).map(p=>p[3]);
      const branch=model.phase(144,rule,20-t,{t:10,type:'remove',ids});
      for (let i=t;i<=10;i++) assert.deepEqual(signed(branch[10+i-t]),shifted(a[i],dx,dy));
    }
    const ids=src.cells.map(c=>c[3]);
    assert.equal(model.phase(144,rule,10,{t,type:'remove',ids})[10].cells.length,0);
    const flipped=model.phase(144,rule,10,{t,type:'invert',ids})[10];
    assert.deepEqual(signed(flipped),shifted(out,0,0,-1));
  }
});

test('迁移发生在新器件上，单个 ID 从不移动',()=>{
  const a=model.phase(56,[-2,-4,5,8,0],102);
  const seen=new Map();
  for(const f of a) {
    if(f.t>=22) assert.deepEqual(signed(f),shifted(a[f.t-20],0,2));
    for(const [x,y,,id] of f.cells) {
      if(seen.has(id)) assert.deepEqual(seen.get(id),[x,y]);
      seen.set(id,[x,y]);
    }
  }
});

test('单点缺失后一拍仍有差异，两拍后恢复位置、相位和接线',()=>{
  const r=[-2,1,5,8,0],a=model.phase(205,r,22);
  const id=a[4].cells.find(([x,y])=>x===2&&y===1)[3];
  const b=model.phase(205,r,22,{t:4,type:'remove',ids:[id]});
  assert.notDeepEqual(signed(a[5]),signed(b[5]));
  for(let t=6;t<=22;t++) {
    assert.deepEqual(signed(a[t]),signed(b[t]));
    assert.equal(a[t].links,b[t].links);
    assert.ok(!b[t].cells.some(c=>c[3]===id));
  }
});

test('灾前没有时刻提示，移除第七轮仍先降载，清零与周期分支的原始端口严格相同',()=>{
  const a=model.hazard(40001,25,'periodic'), b=model.hazard(40001,25,'omitted');
  const c=model.hazard(40001,25,'erase');
  assert.deepEqual(a.dates,[81,106,131,156,181,206,231]);
  assert.deepEqual(a.frames.slice(0,230),b.frames.slice(0,230));
  assert.ok(a.frames[229].gain<a.frames[222].gain-.03);
  assert.equal(a.masks[0],c.masks[0]);
  assert.equal(a.live,209);
  assert.equal(a.lost,20);
  assert.ok(a.lost<c.lost);
  assert.equal(b.lost,0);
  assert.equal(a.frames.at(-1).live,a.live-a.lost);
  assert.equal(c.frames[229].gain,1);
});

test('实验配置可核对，普通世界保留原行为，非法实验参数被拒绝',()=>{
  const h=core.create({seed:144,lab:'phase',self:4,high:4},1);
  try {
    const frame=core.pack(h,{mode:'memory'});
    assert.equal(frame.initial.count,frame.count);
    assert.equal(frame.initial.seed,144);
    assert.equal(frame.config.self,4);
    assert.equal(core.edit(h,{type:'move',id:1,x:1,y:1}),false);
    core.step(h,10);
    const events=core.pack(h,{log:true}).events.filter(e=>e.type==='birth');
    assert.ok(events.length>0&&events.every(e=>e.id===0&&e.child>0));
  } finally {core.destroy(h)}
  assert.throws(()=>core.create({lab:'phase',low:4,high:2}),/band/);
  assert.throws(()=>core.create({lab:'phase',self:Infinity}),/parameter/);
  assert.throws(()=>core.create({lab:'predictive',learningRate:-1}),/array/);
  assert.throws(()=>core.create({lab:'phase',cells:[[0,0,1],[0,0,-1]]}),/occupied/);
  assert.throws(()=>core.create({lab:'phase',cells:[[0,0,0]]}),/polarity/);
  assert.throws(()=>core.create({lab:'phase',cells:[[1]]}),/cell/);
});

test('天然折带与人工输入在同一局部场规则下独立传递几何信息',()=>{
  const band=model.phase(12385805,bridge,10);
  assert.equal(band[4].links,15);
  assert.deepEqual(signed(band[6]),[-2,2].flatMap(dx=>shifted(band[4],dx,0)).sort(order));
  for(const word of ['00000000','11111111','10110100','11001100','01010101']) {
    const input=model.initialWord(word);
    const a=model.phase(0,bridge,6,null,input);
    assert.deepEqual(signed(a[0]),input);
    assert.deepEqual(signed(a[2]),[-2,2].flatMap(dy=>shifted(a[0],0,dy)).sort(order));
    assert.deepEqual(signed(a[6]),[-6,-2,2,6].flatMap(dy=>shifted(a[0],0,dy)).sort(order));
  }
});

test('降阈未造成损失时，预测器无法读取隐含的冲击时刻',()=>{
  const a=core.create({lab:'predictive',seed:82}),b=core.create({lab:'predictive',seed:82});
  try {
    for(let t=1;t<=243;t++) {
      if(t===231) for(const h of [a,b]) core.edit(h,{type:'config',key:'threshold',value:12});
      if(t<231 && t>=81 && (t-81)%25===0)core.edit(a,{type:'config',key:'threshold',value:26});
      if(t<231 && t>=81 && (t-81)%25===5)core.edit(a,{type:'config',key:'threshold',value:30});
      core.step(a,1);
      core.step(b,1);
      assert.deepEqual(core.summary(a),core.summary(b));
    }
    assert.ok(core.summary(a).stats.break>0);
  } finally {core.destroy(a);core.destroy(b)}
});
