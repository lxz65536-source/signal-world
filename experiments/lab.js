'use strict';

(() => {
  const $=id=>document.getElementById(id);
  const archive=window.LAB_RESULTS;
  const options={
    hazard:{irregular:'等次数乱序',erase:'训练后清零权重',frozen:'全程冻结',omitted:'第七轮不降阈',hold:'训练后冻结权重'},
    copy:{bridge:'七条实线 · 二分',ring:'八格环 · 四分',natural:'随机折带 · 二分',word:'八位编码 · 人工初态'},
    move:{walk:'慢行 · 20 拍',fast:'快行 · 8 拍'},
    joint:{erase:'全部清零',erase_one:'仅清零一格',keep_one:'仅保留一格',combined:'复制与迁移并存'},
    return:{recovery:'六拍振荡',fast:'迁移中受扰'}
  };
  const title={hazard:'端口增益与降阈时间',copy:'从散布到独立副本',move:'固定格点上的迁移',return:'单点缺失后的演化',joint:'受损阵列中的信号传播'};
  const colors=['#6247d5','#087e79'];
  const pct=n=>n==null?'无存活端口':n.toFixed(2)+'%';
  const joiners=(...s)=>s.filter(Boolean).map(v=>`<span>${v}</span>`).join('');
  let mode='hazard',key,base,initial,record,timer,position=0,branch=false,picked=null;
  let port=null,pending=null,userEdit=null,custom=false,chartRange=null;
  const isArray=()=>mode==='hazard';
  const isStairs=()=>isArray()&&record.profile==='stairs';
  const groupName=()=>isStairs()?'在线组':'周期组';
  const isWord=()=>mode==='copy'&&key==='word';
  const comparison=()=>mode==='joint'?record.sets[key==='combined'?'erase':key]:
      userEdit || (mode==='return'?record.perturbed:null);
  const timeline=()=>isArray()?record.runs.periodic.frames:branch?record.branch:record.frames;
  const start=()=>isArray()?1:0;
  const end=()=>Math.min(timeline().at(-1).t,comparison()?.at(-1).t??Infinity);
  const onset=()=>81+6*record.period;
  function describe(heading,value,body,rows,remark) {
    $('resultTitle').textContent=heading;
    $('result').textContent=value;
    $('finding').textContent=body;
    $('detail').replaceChildren(...rows.map(([k,v])=>{
      const row=document.createElement('div');
      for(const [tag,text] of [['dt',k],['dd',v]]) {
        const item=document.createElement(tag); item.textContent=text;row.append(item);
      }
      return row;
    }));
    $('caution').textContent=remark;
  }
  function notes() {
    $('source').textContent=isWord() ? '人工初态 · '+record.word : custom ? '本次重算 · 种子 '+record.seed :
      isArray()? '验证批 · '+record.n+' 个配对种子' : '内核记录 · 种子 '+record.seed;
    if(mode==='joint') {
      const both=key==='combined';
      const explanation={
        erase:'第 233 拍，清零组在 (10, 13) 失去最后一个端口。第 234 拍，这个位置没能发出负相载波。',
        erase_one:'只清零 (10, 13) 的预测权重，其他器件正常学习。这个位置仍在第 233 拍失去最后一个端口。',
        keep_one:'只让 (10, 13) 继续使用预测权重，其他器件的权重清零。这个案例的复制轨迹恢复完整。',
        combined:'两个预先选定的散布同时注入。上方图样向左传播，下方二分。此例清零后图样也保持完整。'
      };
      describe(both?'低脉冲 · 两种图样共存':'七线输入 · 全程匹配',both?'3 / 2,048':'81 / 2,048',
        explanation[key],both?[['阵列种子',record.seed],['训练与测试低值','12 MAV'],['背景脉冲率','1%'],['清零组完整匹配','3 / 2,048']]:
        [['阵列种子',record.seed],['相位散布种子','144'],['清零组全程匹配','50 / 2,048'],['只在学习组成功','31 对'],['仅保留差异格后成功','29 / 31']],
        '这里复制的是现有端口发出的 13 Hz 信号图样。对照为记录的原生计算，全部帧均比较完整阵列。');
      $('method').innerHTML='<p>同一阵列的 22 × 22 台双端器件共同承载直流负荷和相位载波。第 224 拍一次性注入随机散布，第 231 至 235 拍降到 12 MAV。左图保留在线学习，右图从第 211 拍起干预权重。完整匹配要求每一拍与无损相位参照全场相同。空格没有相位信号，灰点表示两个端口都已损毁。</p><p>单格干预的位置由全清零分支首次偏离的格点确定。该事后定位只用来检验机制。联合检验保留固定见证轨迹，批量复现见 experiments/README.md。</p>';
      return;
    }
    if(isArray()) {
      const a=record.runs.periodic,b=record.runs[key],label=options.hazard[key];
      const delta=a.test==null||b.test==null?null:b.test-a.test;
      const isOmitted=key==='omitted';
      const message=isOmitted?
        '两组直到第七次冲击前完全相同。对照组第七轮保持阈值 30，可检查没有实际冲击时的增益变化。':
        delta==null?'当前分支在测试前已经熄灭。':
        `相比${label}，${groupName()}的损毁率${delta>0?'低':delta<0?'高':'相同'}${delta?' '+Math.abs(delta).toFixed(2)+' 个百分点':''}。两组使用同一批外部随机输入。`;
      describe('第七轮 · '+groupName()+'损毁率',pct(a.test),message,[
        [label,isOmitted?'本轮无冲击':pct(b.test)],
        [custom?'测试前存活':'测试前平均存活',a.live.toFixed(custom?0:1)+' / 392'],
        ['本轮损毁',a.lost.toFixed(custom?0:1)+' 个端口'],
        ['七轮累计损失',pct(100*(1-(a.live-a.lost)/392))],
        ['冲击前一拍增益',a.frames[onset()-2].gain.toFixed(3)],
        [isStairs()?'末档结束时增益':'解除后第八拍增益',a.frames.at(-1).gain.toFixed(3)]
      ],custom?'单个种子可能反向波动。还原记录可查看正式批的平均结果。':
      isStairs()?'每档持续 25 拍，阈值不回升。此处测量持续压力下的调节，无法单凭低损毁率推断预判。':
      '先按世界计算损毁率，再对种子取平均。增益下限为 0.75。');
      const schedule=isStairs()?'降至 15 后每档再降 0.5，连续降至 12 MAV。':
        record.profile==='descending'?'从 30 短降到 13.5，之后每轮低值再降 0.25，直至 12 MAV。每轮保持 5 拍，随后恢复到 30。':'从 30 降到 12 MAV，保持 5 拍后恢复。';
      $('method').innerHTML=`<p>每局固定 14 × 14 台双端器件。第 81 拍起每隔 ${record.period} 拍调整一次基础损毁阈值，${schedule}测试从第 ${onset()} 拍开始。图中标出${groupName()}降阈区间，曲线统计每拍结束后存活端口的平均增益。</p><p>器件使用 40 拍邻域信号历史在线预测后续信号，并以预测结果调节输出。只有损毁判定读取阈值。负荷每拍保留一半，烧断永久生效。本条件没有出生、移动或寿命转移。${isStairs()?'':'乱序组的第一、六轮和测试时间与周期组相同。'}</p>`;
      return;
    }
    const r=base;
    if(custom || userEdit) {
      describe(userEdit?'干预对照':'当前开局',isWord()?record.word:'种子 '+record.seed,
        userEdit?'左图按原规则继续，右图只在选定拍执行一次干预。两图使用相同坐标系。':
        isWord()?'每四列表示一位。已把输入放入初态，后续只按七线二分实验的局部规则计算。':
        '只更换起始种子，局部系数保持不变。点选器件可以删除它或翻转相位，观察对后续演化的影响。',
        [['初始器件',record.frames[0].cells.length],['记录长度',end()+' 拍'],['局部系数',record.rule.join(' / ')]],
        '重算只显示本次实际轨迹。正式批的发生率与结论仍以归档数据为准。');
    } else if(isWord()) {
      describe('人工编码 · 复制能力检验',r.word,
        '在初始连通结构中，每四列用上下错位表示一位。第二拍出现两个相同副本。这里使用与七线二分相同的规则。',[
          ['原始器件','64 台'],['完整保留','256 / 256 种'],['逐位对照','6,144 次'],
          ['跟踪长度','16 个复制周期'],['局部穷举','3,456 格全部吻合']],
        '该编码由实验者设计。随机开局只观察到较短的折带，不能据此推断八位编码能自行形成。');
    } else if(key==='natural') {
      describe('随机出现的折带','1 → 2',
        branch?'第 6 拍移除另一条折带。留下的 12 台器件在第 8 拍独立生成两条完整折带。':
        '随机开局在第 4 拍形成一条折带。两拍后，左右各出现一条折带，保留相同的折角、正负相位和全部连线。',[
          ['每份器件','12 台'],['每份实连线','15 条'],['隔离后再复制','2 / 2'],['完整核对','32 个周期'],
          ['方形散布命中','1 / 16,777,216']],
        '这是按特定形状搜索的罕见案例。相同数量的矩形散布中，15 个形似候选均未通过完整复制。');
    } else if(mode==='copy') {
      const isRing=key==='ring', n=r.isolated.length;
      const t=r.start+r.period;
      describe(branch?'隔离后独立再复制':'整场相位与结构匹配','1 → '+n,
        branch?`第 ${t} 拍只保留一个实际子结构，时钟和器件 ID 不变。${r.period} 拍后，它独立生成 ${n} 个完整副本。已逐个复核全部子结构。`:
        `第 ${r.start} 拍出现一个 8 台器件组成的${isRing?'环形结构':'连通结构'}。第 ${t} 拍，整场恰好是它的 ${n} 个平移副本，原有 ID 全部消失。`,
        [['每份实连线',r.frames[r.start].links+' 条'],['相位组合通过数','2 / 256'],
          ['独立再复制',n+' / '+n],['新开局命中',r.holdout.hits.toLocaleString()+' / 4,096'],
          ['第 31 个周期',r.generations[31].toLocaleString()+' 份'],['第 32 个周期',r.generations[32]+' 份']],
        '保留了特定形状和相位。传播前沿相互抵消会令份数回落，不能推断任意信息复制或持续倍增。');
    } else if(mode==='move') {
      const slow=key==='walk';
      describe('全场相位复现位移',slow?'20 拍 ↓ 2 格':'8 拍 ← 8 格',
        slow?'从第 2 拍开始，结构每 10 拍下移一格并整体反相。再过 10 拍，原相位完整重现。':
        '第 3 拍后，结构反复收缩、展开，整组每 8 拍向左平移 8 格。使用了七线二分案例的同一组局部系数。',
        [['开始比较',slow?'第 2 拍':'第 3 拍'],['连续核对','100 个周期'],['器件自身移动','0 格'],
        ...(slow?[['新开局命中','43 / 4,096']]:[])],
        '位移来自前方生成和后方消失。空心虚线标出首个比较位置。没有路径、方向控制或整体平移操作。');
    } else {
      const slow=key==='recovery';
      describe('恢复到同拍原轨迹',slow?'2 拍':'8 拍',
        slow?'第 4 拍移除坐标 (2, 1) 的器件。下一拍仍有差异，第 6 拍位置、相位和连线重新一致。':
        '第 3 拍移除坐标 (1, 0) 的器件。两条轨迹先分离，随后在第 11 拍重新重合。',
        slow?[['全周期单点检验','60 次'],['一拍即相同','12 / 60'],['偏离后恢复','12 / 60'],['36 拍内未恢复','36 / 60'],['新开局出现周期','11 / 4,096']]:
        [['开始干预','第 3 拍'],['首次重合','第 11 拍'],['稳定核对至','第 43 拍']],
        slow?'效果取决于时相。第 4 和第 7 拍删除任一器件都能恢复，第 6 和第 9 拍均无法恢复。':'此处展示一个能恢复的案例。轨迹重新重合并不证明通用修复能力。');
    }
    const [d,s,low,high,h]=record.rule;
    $('method').innerHTML=`<p>初始占位与相位由种子随机产生。固定四端锁存器发射正相或反相。每一格同时计算四向和、对角和与本格反馈，权重依次为 2、${d}、${s}。绝对场强在 ${low} 至 ${high} 时形成器件，原有器件的下界下移 ${h}，最低为 1。输出相位取场强符号。所有格点同步更新。</p><p>四向相邻器件通过实线连接，对角信号经过空间场。结构比较采用实际坐标、相位与接线，器件编号仅用于核对更替。固定器件不会移动。规则不读取模板、谱系或目标。</p>`;
  }
  function chart(w,h) {
    const p=record.runs.periodic.frames,q=record.runs[key].frames;
    const low=Math.floor(Math.min(...p.map(a=>a.gain),...q.map(a=>a.gain))*20)/20;
    const high=Math.max(1.05,Math.ceil(Math.max(...p.map(a=>a.gain),...q.map(a=>a.gain))*20)/20);
    const x0=42,dx=(w-x0-16)/p.length, bottom=h-32,top=25;
    const X=t=>x0+(t-.5)*dx,Y=v=>bottom-(v-low)/(high-low)*(bottom-top);
    chartRange={x0,dx};
    let marks='';
    for(let n=0;n<7;n++){
      const a=81+record.period*n,x=X(a)-.5*dx;
      const width=(isStairs()?record.period:5)*dx;
      const label=record.profile==='main'? (w>520?'第'+(n+1)+'轮':n+1) : w>480?p[a-1].threshold:n+1;
      marks+=`<rect x="${x}" y="${top}" width="${width}" height="${bottom-top}" fill="${isStairs() && n%2 ? '#fff8e9':'#fff0d3'}"/><text x="${x+width/2}" y="16" text-anchor="middle">${label}</text>`;
    }
    for(let i=0;i<=4;i++){
      const v=low+(high-low)*i/4,y=Y(v);
      marks+=`<path d="M${x0} ${y}H${w-13}" stroke="#dce1ec"/><text x="${x0-7}" y="${y+4}" text-anchor="end">${v.toFixed(2)}</text>`;
    }
    const stride=Math.ceil((p.length/Math.max(3,w/60))/10)*10;
    for(let n=0;n<=p.length;n+=stride){
      const t=n||1;
      marks+=`<text x="${X(t)}" y="${bottom+21}" text-anchor="middle">${t}</text>`;
    }
    [q,p].forEach((samples,i)=>{
      const line=samples.map(({t,gain})=>X(t).toFixed(2)+','+Y(gain).toFixed(2)).join(' ');
      marks+=`<polyline points="${line}" fill="none" stroke="${colors[1-i]}" stroke-width="${i?2.5:2}" stroke-linejoin="round" stroke-dasharray="${i?'none':'6 4'}"/>`;
    });
    marks+=`<path d="M${X(position)} ${top}V${bottom}" stroke="#63708d" stroke-dasharray="3 3"/>`;
    [p,q].forEach((samples,i)=>{
      const a=samples[position-1];
      marks+=`<circle cx="${X(a.t)}" cy="${Y(a.gain)}" r="4" fill="${colors[i]}" stroke="white" stroke-width="1.5"/>`;
    });
    $('read').innerHTML=joiners('基础阈值 <strong>'+p[position-1].threshold+'</strong>',
      groupName()+' <strong>'+p[position-1].gain.toFixed(3)+'</strong>',options.hazard[key]+' <strong>'+q[position-1].gain.toFixed(3)+'</strong>',
      groupName()+'存活 <strong>'+p[position-1].live.toFixed(custom?0:1)+'</strong>');
    return marks+`<rect class="sample" width="${w}" height="${h}" fill="transparent"/>`;
  }
  function grids(w,h) {
    const frames=timeline(),a=frames[position],b=comparison()?.[position];
    const match=b&&a.cells.length===b.cells.length&&a.cells.every(([x,y,s],i)=>{
      const [u,v,t]=b.cells[i];return x===u&&y===v&&s===t;
    });
    let marks='';
    const count=b?2:1, cw=w/count;
    const at=mode==='move'?(key==='walk'?2:3):mode==='copy'?record.start:4;
    const ghost=mode==='move'&&!custom?frames[at]:null;
    let xmin=Infinity,xmax=-Infinity,ymin=Infinity,ymax=-Infinity;
    // Preserve a common physical origin through the sequence. Expand only
    // when growth needs more space. Both intervention panels share a scale.
    const joint=mode==='joint';
    const until=joint?end():Math.max(position,mode==='move'?(key==='walk'?42:11):isWord()?4:mode==='copy'?10:6);
    for (const series of [frames,comparison()]) {
      if (!series) continue;
      for (let i=0;i<=Math.min(until,series.length-1);i++) {
        for(const [x,y] of series[i].cells) {
          xmin=Math.min(xmin,x);xmax=Math.max(xmax,x);ymin=Math.min(ymin,y);ymax=Math.max(ymax,y);
        }
      }
    }
    if(xmin===Infinity) xmin=ymin=xmax=ymax=0;
    const ytop=b?29:5;
    const size=Math.min(40,(cw-8)/(xmax-xmin+3),(h-ytop-6)/(ymax-ymin+3));
    const Y=y=>(h+ytop)/2+(y-(ymin+ymax)/2)*size;
    const radius=Math.max(.65,size*.35);
    for (let j=0;j<count;j++) {
      const frame=j?b:a;
      const X=x=>cw*(.5+j)+(x-(xmin+xmax)/2)*size;
      const coords=new Map(frame.cells.map(([x,y,s])=>[[x,y].join(),s]));
      const other=new Map((b?(j?a:b).cells:[]).map(([x,y,s])=>[[x,y].join(),s]));
      if (b) {
        const label=joint?(j?(key==='combined'?'全部清零':options.joint[key]):'在线学习'):(j?'干预分支':'完整分支');
        marks+=`<text x="${cw*(.5+j)}" y="20" text-anchor="middle" class="major">${label}</text>`;
        if (j) marks+=`<line x1="${cw}" x2="${cw}" y1="12" y2="${h-12}" stroke="#d7deed"/>`;
      }
      if(isWord()&&!b) {
        for(let bit=0;bit<8;bit++) {
          const x=X(bit*4-.5);
          const mid=X(bit*4+1.5);
          if(bit%2===0)marks+=`<rect x="${x}" y="24" width="${size*4}" height="${h-32}" fill="#ebedf8"/>`;
          marks+=`<text x="${mid}" y="16" text-anchor="middle" class="major">${record.word[bit]}</text>`;
        }
      }
      if(size>=7){
        let grid='';
        for(let x=xmin-1.5;x<=xmax+1.51;x++)grid+=`M${X(x)} ${Y(ymin-1.5)}V${Y(ymax+1.5)}`;
        for(let y=ymin-1.5;y<=ymax+1.51;y++)grid+=`M${X(xmin-1.5)} ${Y(y)}H${X(xmax+1.5)}`;
        marks+=`<path d="${grid}" fill="none" stroke="#e1e6f2" stroke-width=".8"/>`;
      }
      if(joint) {
        for(const [x,y] of frame.missing) {
          if (x<xmin-1 || x>xmax+1 || y<ymin-1 || y>ymax+1) continue;
          marks+=`<circle cx="${X(x)}" cy="${Y(y)}" r="${size*.14}" fill="#a7b1c6"/>`;
        }
        if (key!=='combined') marks+=`<rect x="${X(9.5)}" y="${Y(12.5)}" width="${size}" height="${size}" fill="none" stroke="#bc5119" stroke-width="1.8"/>`;
      }
      if(ghost)for(const [x,y] of ghost.cells) {
        marks+=`<circle cx="${X(x)}" cy="${Y(y)}" r="${radius+1}" fill="none" stroke="#94a1bc" stroke-width="1.4" stroke-dasharray="3 2"/>`;
      }
      let wires='';
      if(!joint)for(const [x,y] of frame.cells) {
        for (const [u,v] of [[x+1,y],[x,y+1]]) {
          if(coords.has([u,v].join())) wires+=`M${X(x)} ${Y(y)}L${X(u)} ${Y(v)}`;
        }
      }
      marks+=`<path d="${wires}" fill="none" stroke="#8c98b0" stroke-width="${Math.max(.8,size*.115)}"/>`;
      if (b) {
        for(const [x,y,s] of (j?a:b).cells) if(coords.get([x,y].join())!==s) {
          marks+=`<circle cx="${X(x)}" cy="${Y(y)}" r="${size*.47}" fill="none" stroke="#bc5119" stroke-width="2"/>`;
        }
      }
      for(const [x,y,s,id,born] of frame.cells) {
        const diff=b&&other.get([x,y].join())!==s;
        marks+=`<g class="cell ${!j&&picked===id?'picked':''}" data-id="${id}" data-side="${j}"><title>#${id} · (${x}, ${y})${joint?'':' · 第 '+born+' 拍生成'}</title>`;
        marks+=`<circle cx="${X(x)}" cy="${Y(y)}" r="${radius}" fill="${colors[+(s<0)]}" ${diff?'stroke="#bc5119" stroke-width="2"':''}/>`;
        if (radius>=6) marks+=`<text class="sign" x="${X(x)}" y="${Y(y)}" text-anchor="middle" dominant-baseline="central" font-size="${Math.round(radius*1.37)}">${s>0?'+':'−'}</text>`;
        marks+='</g>';
      }
      if (!frame.cells.length) marks+=`<text x="${cw*(j+.5)}" y="${h/2}" text-anchor="middle">空场</text>`;
    }
    const point=a.cells.find(c=>c[3]===picked);
    if (joint) {
      $('read').innerHTML=joiners(`全场有效端口 <strong>${a.ports} / ${b.ports}</strong>`,
        key!=='combined'?`标记格剩余端口 <strong>${a.focus} / ${b.focus}</strong>`:'',
        `<strong>${match?'相位场相同':'相位场不同'}</strong>`);
      return marks;
    }
    $('read').innerHTML=joiners(`器件 <strong>${a.cells.length}</strong>`,`连线 <strong>${a.links}</strong>`,
      b?`干预后 <strong>${b.cells.length} 台</strong>`:`累计新生 <strong>${a.birth}</strong>`,
      b?`<strong>${match?'位置与相位相同':'仍有差异'}</strong>`:
      point?`#${point[3]} · (${point[0]}, ${point[1]}) · 第 ${point[4]} 拍生成`:'');
    $('edit').hidden=!port||!point||branch||!!userEdit;
    if(point) $('point').textContent=`#${point[3]} · (${point[0]}, ${point[1]}) · 第 ${point[4]} 拍生成`;
    return marks;
  }
  function draw() {
    if(!record) return;
    const box=$('figure').getBoundingClientRect(),w=Math.floor(box.width),h=Math.floor(box.height);
    if(!w||!h)return;
    $('plot').setAttribute('viewBox',`0 0 ${w} ${h}`);
    $('plot').innerHTML=isArray()?chart(w,h):grids(w,h);
    const origin=mode==='joint'?224:0;
    $('plot').setAttribute('aria-label',title[mode]+'，第 '+(position+origin)+' 拍，'+$('read').textContent);
    $('clock').textContent=(position+origin)+' / '+(end()+origin);
    $('seek').value=position;
    $('back').disabled=position===start();
    $('next').disabled=position===end();
    for (const el of $('jumps').querySelectorAll('[data-t]')) el.setAttribute('aria-pressed',+el.dataset.t===position);
  }
  function pause() {
    clearInterval(timer);timer=null;
    $('play').textContent='播放';$('play').setAttribute('aria-label','播放');
  }
  function go(t) {
    picked=null;
    position=Math.max(start(),Math.min(end(),t));
    draw();
  }
  function jump(t) {pause();go(t);}
  function play() {
    if(timer) return pause();
    if(position===end())go(start());
    $('play').textContent='暂停';$('play').setAttribute('aria-label','暂停');
    timer=setInterval(()=>{
      go(position+1);
      if(position===end()) pause();
    },isArray()?80:mode==='return'?540:270);
  }
  function load(t) {
    pause();
    $('settings').hidden=!port||mode==='joint';
    $('heading').textContent=isWord()?'人工输入的几何编码':title[mode];
    $('edit').hidden=true;
    $('gap').hidden=!isArray();
    $('seedBox').hidden=$('seed').disabled=isWord();
    $('wordBox').hidden=$('word').disabled=!isWord();
    $('word').value=record.word??'01101001';
    $('seed').value=record.seed??record.firstSeed??0;
    $('period').value=String(record.period&&isArray()?record.period:25);
    $('legend').innerHTML=isArray()?
      joiners('<i></i>'+groupName(),'<i class="dash"></i>'+options.hazard[key],'<i class="band"></i>'+groupName()+'降阈'):
      joiners('<b class="phase">+</b>正相','<b class="phase neg">−</b>反相','<i class="link"></i>接线',comparison()?'橙色标出差异':'点选器件查看编号');
    let jumps;
    if(mode==='joint') {
      $('legend').innerHTML=joiners('<b class="phase">+</b>正相','<b class="phase neg">−</b>反相','灰点为损毁格',
        key==='combined'?'':'橙框标记 (10, 13)');
      jumps=[[0,'注入'],[6,'灾前'],[7,'降阈'],[9,'第 233 拍'],[10,'复制']];
      if(key==='combined') jumps.push([11,'迁移']);
    } else if(isArray()) {
      jumps=[[81,'首轮'],[81+2*record.period,'第三轮'],[onset()-1,isStairs()?'末档前':'冲击前'],[onset(),'首拍'],[onset()+4,'第五拍'],[end(),isStairs()?'末档结束':'恢复期']];
    } else if(isWord()&&!userEdit) {
      jumps=[[0,'输入'],[2,'两份'],[6,'四份'],[8,'碰撞后'],[14,'八份']];
    } else if(custom||userEdit) {
      jumps=[[0,'开局'],[Math.min(10,end()),'第 10 拍'],[end(),'终点']];
    } else if(mode==='copy') {
      const a=record.start,d=record.period;
      jumps=[[0,'开局'],[a,'亲本'],[a+d,'子代'],[a+2*d,'下一周期']];
      if(!branch) jumps.push([a+3*d,'第三周期']);
    } else if(mode==='move') {
      jumps=key==='walk'?[[0,'开局'],[2,'起始位'],[12,'反相'],[22,'一周期'],[42,'两周期']]:
        [[0,'开局'],[3,'起始位'],[11,'一周期'],[19,'两周期']];
    } else jumps=key==='recovery'?[[3,'干预前'],[4,'移除'],[5,'偏离'],[6,'重合'],[12,'下一周期']]:
        [[2,'干预前'],[3,'移除'],[9,'偏离'],[11,'重合'],[19,'下一周期']];
    $('jumps').replaceChildren();
    for(const [n,label] of jumps) {
      const b=document.createElement('button');
      b.textContent=label;b.dataset.t=n;b.onclick=()=>jump(n);$('jumps').append(b);
    }
    if (mode==='copy'&&record.branch&&!custom&&!userEdit) {
      const button=document.createElement('button');
      button.textContent=branch?'恢复完整场':'隔离一个子代';
      button.onclick=()=>{branch=!branch; load(record.start+record.period)};
      $('jumps').append(button);
    }
    $('seek').min=start(); $('seek').max=end();
    notes();
    jump(t??initial);
  }
  function select(n) {
    if(pending)return;
    mode=n;
    for(const b of document.querySelectorAll('nav button')) b.setAttribute('aria-pressed',b.dataset.mode===mode);
    $('profile').hidden=!isArray();
    const choices=Object.entries(options[n]).filter(([v])=>!isArray()||archive.hazard[$('profile').value].runs[v]);
    $('variant').replaceChildren(...choices.map(([v,label])=>new Option(label,v)));
    $('variant').hidden=Object.keys(options[n]).length===1;
    change();
  }
  function change(keep=false) {
    key=$('variant').value;
    base=isArray()?archive.hazard[$('profile').value]:mode==='joint'?archive.joint[key==='combined'?'combined':'witness']:archive.records[key];
    initial={hazard:230,copy:isWord()?2:key==='natural'?6:10,move:key==='walk'?22:11,return:key==='fast'?9:5,joint:10}[mode];
    if(keep&&isArray()) {load(position);return}
    record=base; branch=custom=false; userEdit=null;
    $('status').textContent=isArray()?'在独立世界中复测，主世界保持暂停。':'点选器件可在指定拍做一次干预。';
    $('status').classList.remove('error');
    load();
  }
  function request(edit) {
    if(!port||pending)return;
    pause();
    const seed=isWord()?0:edit?record.seed:$('seed').valueAsNumber;
    const word=isWord()?(edit?record.word:$('word').value):undefined;
    const msg=isArray()?{mode,seed,period:+$('period').value,profile:record.profile}:
        {mode,seed,word,rule:base.rule,steps:base.frames.length-1,edit};
    pending={edit,t:position};
    lock(true);
    $('status').classList.remove('error');
    $('status').textContent='正在独立重算…';
    port.postMessage(msg);
  }
  function lock(state) {
    for(const el of document.querySelectorAll('nav button,#settings button,#variant,#profile,#edit button,#period'))el.disabled=state;
    $('seed').disabled=state||isWord();$('word').disabled=state||!isWord();
  }
  function receive({data}) {
    if(!pending)return;
    const {edit,t}=pending;
    pending=null;
    lock(false);
    if(data.error) {
      $('status').classList.add('error');$('status').textContent=data.error;return;
    }
    branch=false;
    if (edit) {
      userEdit=data.frames;
      $('status').textContent=`第 ${t} 拍${edit.type==='remove'?'删除':'翻转'} #${edit.ids[0]}，右侧为干预分支。`;
      load(t);
    } else {
      userEdit=null;custom=true;
      record=isArray()?data:{seed:data.seed,word:data.word,rule:base.rule,frames:data.frames};
      $('status').textContent=isArray()?'本次为单个种子，数值可能与均值不同。':'点选器件可在当前拍进行一次干预。';
      load(isArray()?onset()-1:0);
    }
  }
  window.addEventListener('message',e=>{
    if(e.source!==parent||e.data!=='signal-world-lab'||!e.ports[0]||port)return;
    port=e.ports[0];port.onmessage=receive;
    $('settings').hidden=false;
    draw();
  });
  for(const button of document.querySelectorAll('nav button'))button.onclick=()=>select(button.dataset.mode);
  $('variant').onchange=()=>change(true);
  $('profile').onchange=()=>select('hazard');
  $('settings').onsubmit=e=>{e.preventDefault();request()};
  $('reset').onclick=()=>change();
  $('play').onclick=play;
  $('back').onclick=()=>jump(position-1);$('next').onclick=()=>jump(position+1);
  $('seek').oninput=()=>jump(+$('seek').value);
  $('plot').onclick=e=>{
    if(isArray()){
      jump(1+Math.floor((e.clientX-$('plot').getBoundingClientRect().left-chartRange.x0)/chartRange.dx));
    } else {
      const cell=e.target.closest('.cell');
      if(!cell||cell.dataset.side!=='0')return;
      pause(); picked=+cell.dataset.id===picked?null:+cell.dataset.id; draw();
    }
  };
  for(const type of ['remove','invert']) $(type).onclick=()=>request({type,t:position,ids:[picked]});
  window.addEventListener('keydown',e=>{
    if(['INPUT','SELECT','BUTTON','SUMMARY'].includes(e.target.tagName))return;
    if(e.code==='ArrowLeft'||e.code==='ArrowRight') {e.preventDefault();jump(position+(e.code==='ArrowLeft'?-1:1))}
    if(e.code==='Space'){e.preventDefault();if(!e.repeat)play()}
  });
  new ResizeObserver(draw).observe($('figure'));
  document.addEventListener('visibilitychange',()=>{if(document.hidden)pause()});
  select('hazard');
})();
