// All units follow the 30 Hz simulation clock, independent of display FPS.
// Discrete display breaks, not thresholds in the physics/signal model.
const gray='#cdd3e0';
const entries=(colors,labels)=>colors.map((color,i)=>({color,label:labels[i]}));
const freq=[gray,'#475569','#3c49bf','#2375d3','#008aa2','#008566',
  '#8a4adf','#ca3483','#674ebd','#914e79','#d5573c','#d6841f','#ab401c',
  '#b67704','#59862e','#38654b'];
const amp=[gray,'#b6c8f6','#80abe7','#4291ce','#4d58c6','#9341c6','#cb326f','#9e1138'];
const wear=['#a7dacc','#67bcab','#2c9788','#eeaf32','#ed743a','#d33e48','#801832'];
const age=['#ffbd4a','#f38042','#dd496c','#aa4da0','#67499e','#413978'];
const heat=[gray,'#ffbf4b','#ff8a3d','#ed5244','#cc2653','#85174b'];
const field=[gray,'#285dd0','#ffe19a','#ffaa37','#f36227','#bf1c4c'];
export function fieldColor(a){
  return field[!(a>0)?0:a<.01?2:a<.1?3:a<1?4:5];
}

export const modes={
  type:{name:'器件类型',hint:'按运算类型着色，深色表示有信号',items:entries(['#7554e8','#13af9a','#f38c39','#2577cc'],['线性','叠加','乘积','锁存'])},
  frequency:{name:'主导频率',hint:'取各端口中振幅最大的分量，单位 Hz',items:entries(freq,['无','直流',...Array.from({length:14},(_,i)=>String(i+1))])},
  amplitude:{name:'信号振幅',hint:'各端口单个频率分量的最大振幅',items:entries(amp,['0','<0.01','0.01–0.2','0.2–1','1–2','2–10','10–100','≥100'])},
  wear:{name:'MAV 损耗',hint:'取损耗比例最高的端口，损毁端口计 100%',items:entries(wear,['0','<20%','20–40%','40–60%','60–80%','80–100%','≥100%'])},
  age:{name:'器件年龄',hint:'自生成起经过的模拟秒数',items:entries(age,['<5','5–15','15–30','30–60','60–120','≥120'])},
  network:{name:'连接结构',hint:'物理连通的器件同色，点选查看结构编号和规模',items:entries([gray],['未连接'])},
  lineage:{name:'召唤谱系',hint:'同一初代祖先同色，点选查看祖先编号和代数',items:entries(['#272e47'],['初代外框'])},
  heat:{name:'召唤热力图',hint:'最近 10 模拟秒每格成功生成的器件数，保留已腾空位置',items:entries(heat,['0','1','2','3','4','≥5'])},
  field:{name:'空间信号场',hint:'暖色表示空闲端口按 V/D² 接收的峰值。点选空闲端口追踪来源。',items:entries(field,['零或未接收','所选来源','<0.01','0.01–0.1','0.1–1','≥1'])},
  memory:{name:'锁存记忆',hint:'四端口锁存器 · A ≥ 0.75，B ≤ −0.75。颜色表示当拍记忆。',items:entries([gray,'#ce426d','#c0cede','#07836e'],['其他器件','B','未成熟','A'])}
};

// A hash of the founder/device id makes a group's hue independent of view
// order. Colours can repeat; use exact ids in the inspector for identity.
const groupColors=Array.from({length:256},(_,i)=>{
  const hue=(i*137.508)%360;
  const light=[.42,.51,.59][i%3],a=.68*Math.min(light,1-light);
  const channel=n=>{
    const k=(n+hue/30)%12;
    return Math.round(255*(light-a*Math.max(-1,Math.min(k-3,9-k,1)))).toString(16).padStart(2,'0');
  };
  return '#'+channel(0)+channel(8)+channel(4);
});
export function groupColor(id){
  const k=id>>>0;
  return groupColors[(k^(k>>>8)^(k>>>16)^(k>>>24))&255];
}
// Precompute foreground contrast; no colour conversions while drawing.
const inks=new Map();
for(const color of [...freq,...amp,...wear,...age,...heat,...field,...groupColors]){
  const rgb=parseInt(color.slice(1),16);
  const l=(rgb>>16)*.2126+((rgb>>8)&255)*.7152+(rgb&255)*.0722;
  inks.set(color,l<145?'#ffffff':'#24314b');
}
export function glyphInk(color){return inks.get(color)||'#24314b'}

// Traverse the actual wires present in a displayed snapshot after release
// and breakage. Contact or sharing a frequency does not connect devices.
// Both endpoints store their peer, so the traversal is undirected.
export function assignComponents(devices,queue=[]){
  let count=0,largest=0;
  for(const d of devices)d.component=undefined;
  for(const d of devices){
    if(d.component!==undefined)continue;
    count++;
    let min=d.id;
    d.component=min;
    queue[0]=d;
    for(let i=0;i<queue.length;i++){
      const a=queue[i];
      if(a.id<min)min=a.id;
      for(const p of a.ports){
        if(!p.peer||p.broken||p.peer.broken)continue;
        const b=p.peer.owner;
        if(b.component!==undefined)continue;
        b.component=min;
        queue.push(b);
      }
    }
    const n=queue.length;
    for(let i=0;i<n;i++){queue[i].component=min;queue[i].groupSize=n}
    if(n>largest)largest=n;
    queue.length=0;
  }
  return {count,largest};
}

// Request one analysis at a time. A snapshot's version changes on edits as
// well as on new ticks, so panning or zooming while paused is inexpensive.
export class Layer {
  constructor(){
    this.mode='type';
    this.queue=[];
    this.vacant=[];
    this.current=null;
  }
  prepare(mode,w){
    mode=modes[mode]?mode:'type';
    if(mode===this.mode&&this.current===w&&w.version!==undefined&&this.version===w.version)return;
    this.mode=mode;
    this.current=w;
    this.version=w.version;
    this.tick=w.tick;
    this.vacant.length=0;
    if(mode==='field'){
      // Use the actual source ID from the simulation. Recomputing nearest
      // here could pick a different source after a same-tick birth or burst.
      let offset=0,receivers=0;
      for(const d of w.devices){
        let receive=0;
        for(const p of d.ports){
          const slot=offset+p.index;
          p.sourceId=p.peer||p.broken?0:w.nearest?.[slot]||0;
          p.fieldValue=p.sourceId?w.field?.[slot]||0:0;
          if(p.fieldValue>0){
            receive=Math.max(receive,p.fieldValue);
            receivers++;
          }
        }
        d.reception=receive;
        offset+=4;
      }
      this.receivers=receivers;
    }
    if(mode==='network')this.network=w.fast?.network??assignComponents(w.devices,this.queue);
    if(mode==='heat'){
      // Record values on the disposable display mirror, never on the
      // worker's simulation. A heat cell describes a location, not a body.
      for(const d of w.devices)d.birthCount=0;
      const data=w.heat;
      for(let i=0;data&&i<data.length;i+=3){
        const d=w.grid.at(data[i],data[i+1]);
        if(d)d.birthCount=data[i+2];
        else this.vacant.push(data[i],data[i+1],data[i+2]);
      }
    }
  }
  color(d){
    switch(this.mode){
      case 'memory':return modes.memory.items[d.kind==='latch'?d.level+2:0].color;
      case 'frequency':return freq[d.hz+1]??gray;
      case 'amplitude':{
        const a=d.amp;
        // Snapshot amplitude is float32. A valid peak frequency identifies
        // a tiny nonzero value even when it underflows in transit.
        return amp[!(a>0)?(d.hz>=0?1:0):a<.01?1:a<.2?2:a<1?3:a<2?4:a<10?5:a<100?6:7];
      }
      case 'wear':{
        const a=d.wear;
        return wear[!(a>0)?0:a<.2?1:a<.4?2:a<.6?3:a<.8?4:a<1?5:6];
      }
      case 'age':{
        const n=this.tick-d.born;
        return age[n<150?0:n<450?1:n<900?2:n<1800?3:n<3600?4:5];
      }
      case 'lineage':return groupColor(d.rootId??d.id);
      case 'network':return d.groupSize>1?groupColor(d.component):gray;
      case 'heat':return this.heatColor(d.birthCount||0);
      case 'field':return fieldColor(d.reception);
      default:return modes.type.items[d.kind==='linear'?0:d.kind==='sum'?1:d.kind==='mix'?2:3].color;
    }
  }
  heatColor(count){return heat[Math.min(5,count)]}
}


