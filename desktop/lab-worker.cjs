'use strict';
const {hazard,phase,arms,initialWord}=require('./lab-model.cjs');
self.onmessage=({data})=>{
  try {
    const {seed,period,steps,rule,edit,profile}=data;
    if (!Number.isInteger(seed) || seed<0 || seed>4294967295) throw new Error('种子超出范围');
    if (data.mode==='hazard') {
      if (![19,25,31,37,55].includes(period)) throw new Error('未知间隔');
      if (!Object.hasOwn(arms,profile)) throw new Error('未知降阈方案');
      const runs=Object.fromEntries(arms[profile].map(arm=>[arm,hazard(seed,period,arm,profile)]));
      postMessage({seed,period,profile,runs});
    } else {
      if (!Number.isInteger(steps) || steps<1 || steps>82) throw new Error('回放长度超出范围');
      const cells=data.word==null?undefined:initialWord(data.word);
      postMessage({seed,word:data.word,frames:phase(seed,rule,steps,edit,cells)});
    }
  } catch (error) { postMessage({error:error.message}); }
};
