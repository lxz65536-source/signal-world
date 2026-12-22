// The eleven remaining baselines are from the screenshots supplied for this
// experiment. The ranges are the GUI limits; finer steps allow small moves
// without accidentally setting a positive "seconds" parameter to zero.
export const parameters = [
  ['learningRate','学习率（0 冻结系数）',0,.2,.001,.1],
  ['burstSeconds','器件自爆 · 秒（0 关闭）',0,30,.01,.5],
  ['quiet','静默断开 · 秒（0 关闭）',0,30,.01,4],
  ['kick','反冲额度（140 走一格）',0,140,.1,140],
  ['cooldown','原端口对冷却 · 秒',0,10,.01,2],
  ['motion','信号驱动倍率',0,4,.01,1],
  ['cutoff','前进频率上限 · Hz',1,11,1,6],
  ['attraction','端口吸引距离',0,160,.1,88],
  ['interval','召唤间隔 · MAV',1,100,.1,10],
  ['minAmp','召唤最低振幅',0,3,.001,.2],
  ['threshold','损毁阈值 · MAV',1,300,.1,30]
];
export const preset = Object.fromEntries(parameters.map(([key,,,,,value])=>[key,value]));


// Each jump starts at the previous unrounded position, not the preset.
// Reflect at physical/UI bounds. Zero is a deliberate manual off state.
// Seconds must represent at least one simulation tick when enabled.
export function driftValue(control,previous,fraction,u){
  const [name,,min,max,unit]=control;
  if(previous===0||fraction===0)return previous;
  const floor=['burstSeconds','quiet','cooldown'].includes(name) ? 0.02 : unit;
  const lo=Math.max(min,Math.min(previous,floor));
  const candidate=previous*(1+fraction*(2*u-1));
  if(candidate>max)return 2*max-candidate;
  if(candidate<lo)return 2*lo-candidate;
  return candidate;
}
export function quantize(control,value){
  const scale=Math.round(1/control[4]);
  return Math.round(value*scale)/scale;
}
