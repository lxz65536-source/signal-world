'use strict';
const core = require('../core/build/signal_core.node');

function generator(seed) {
  return () => {
    seed = (seed + 0x6d2b79f5) >>> 0;
    let t = Math.imul(seed ^ (seed >>> 15), 1 | seed);
    t ^= t + Math.imul(t ^ (t >>> 7), 61 | t);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

function roster(h) {
  const frame=core.pack(h,{mode:'wear',overview:false});
  const words=new Uint32Array(frame.buffer);
  const bits=new Uint8Array(frame.initial.count/2);
  for (let i=0; i<words.length; i+=14) {
    const q=words[i]-1, live=3^((words[i+3]>>>12)&3);
    bits[q>>>1] |= live<<((q&1)*2);
  }
  return Array.from(bits,b=>b.toString(16)).join('');
}

// A schedule is an external perturbation, never a model feature. Use a
// separate PRNG from the native drive and keep both endpoint dates fixed.
function hazard(seed, period, arm, profile='main') {
  const random = generator(seed ^ 0x920c7263);
  const span = Math.floor(period / 3);
  const onset = 81 + 6 * period;
  const sustained=profile==='stairs', width=sustained?period:5;
  const stop=onset+width-1+(sustained?0:8);
  const dates = Array.from({length: 6}, (_,i) => 81 + i * period +
    (arm === 'irregular' && i && i < 5 ? Math.floor((2*span+1)*random()) - span : 0));
  if (arm !== 'omitted') dates.push(onset);
  const h = core.create({lab:'predictive', seed, learningRate:arm === 'frozen' ? 0 : .2},1);
  const frames = [], masks = [];
  const edit = action => {
    if (!core.edit(h,action)) throw new Error('未能应用实验条件');
  };
  try {
    let threshold = 30;
    for (let t=1; t<=stop; ++t) {
      if ((arm==='erase'||arm==='hold') && t===onset-period+width) {
        edit({type:'config',key:'learningRate',value:0});
        if (arm==='erase') edit({type:'erase'});
      }
      const stage=dates.findIndex(d=>t>=d&&t<d+width);
      const level=stage<0?30:sustained?15-stage*.5:profile==='descending'?13.5-stage*.25:12;
      if (threshold !== level) {
        threshold = level;
        edit({type:'config',key:'threshold',value:threshold});
      }
      core.step(h,1);
      const s=core.summary(h);
      frames.push({t,threshold,live:s.live,gain:s.gain,power:s.power});
      if (t===onset-1 || t===onset || t===onset+width-1) masks.push(roster(h));
    }
    const live = frames[onset-2].live;
    const lost = live - frames[onset+width-2].live;
    return {dates,frames,live,lost,test:live?100*lost/live:null,masks};
  } finally { core.destroy(h); }
}

function phaseFrame(h) {
  const frame=core.pack(h,{mode:'memory',overview:false});
  const words=new Uint32Array(frame.buffer);
  const cells=[];
  for (let i=0; i<words.length; i+=14) {
    cells.push([words[i+1]-2**25,words[i+2]-2**25,((words[i+3]>>>28)&3)-1,words[i],words[i+7]]);
  }
  cells.sort((a,b)=>a[0]-b[0] || a[1]-b[1]);
  return {t:frame.tick,birth:frame.stats.birth,gone:frame.stats.gone,links:frame.edges,cells};
}

function phase(seed,rule,steps,edit,cells) {
  const [diagonal,self,low,high,hysteresis]=rule;
  const h=core.create({lab:'phase',seed,diagonal,self,low,high,hysteresis,cells},1);
  const frames=[];
  try {
    for (let i=0; i<=steps; ++i) {
      if (i) core.step(h,1);
      if (i===edit?.t) {
        for (const id of edit.ids) {
          if (!core.edit(h,{type:edit.type,id})) throw new Error('干预位置没有器件');
        }
      }
      frames.push(phaseFrame(h));
    }
    return frames;
  } finally { core.destroy(h); }
}

function initialWord(word) {
  if (!/^[01]{8}$/.test(word)) throw new Error('请填入八个 0 或 1');
  const cells=[];
  for (let x=0;x<word.length*4;x++) {
    const y=Number(word[Math.floor(x/4)]),sign=(x+y)%2?-1:1;
    cells.push([x,y,sign],[x,y+1,sign]);
  }
  return cells;
}
const arms={
  main:['periodic','irregular','frozen','erase','omitted'],
  descending:['periodic','irregular','frozen','erase'],
  stairs:['periodic','frozen','erase','hold']
};
module.exports={hazard,phase,arms,initialWord};
