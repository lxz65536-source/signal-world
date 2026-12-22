// Each worker runs an independent C++17 World via signal_core.node (1 thread each).

export function openBatch(config) {
  const settings={...config};
  const processors=navigator.hardwareConcurrency||2;
  // Each worker owns a complete world. Keep four as a conservative
  // default, offer more independent seeds on machines with enough cores.
  const workerLimit=Math.max(4,Math.min(8,processors-1));
  const parallel=Math.max(1,Math.min(4,processors-1));
  const root=document.createElement('dialog');
  root.id='batch-dialog';
  root.setAttribute('aria-labelledby','batch-title');
  root.innerHTML=`
    <div class="title">
      <h2 id="batch-title">并行对照实验</h2>
      <button id="batch-close" aria-label="关闭实验" title="关闭并停止实验">
        <svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"><path d="M5 5l14 14 M5 19 19 5"/></svg>
      </button>
    </div>
    <p>沿用当前值，每个种子独立开局。主世界保持暂停，关闭后结束对照实验。</p>
    <div class="batch-config">${settings.jitterPercent?'累计漂移 · 每 '+settings.jitterSeconds+' 模拟秒 ±'+settings.jitterPercent+'%':'固定参数'}</div>
    <div class="batch-config">${settings.scenario==='demo'?'示例回路':'随机散布'}　·　初始 ${settings.count.toLocaleString()} 台　·　学习率 ${settings.learningRate}　·　噪声 ${settings.noise}</div>
    <form id="batch-form">
      <fieldset>
        <label>起始种子<input id="batch-seed" type="number" required min="0" max="4294967295" value="${settings.seed}"></label>
        <label>实验组数<input id="batch-count" type="number" required min="1" max="256" value="4"></label>
        <label>每组模拟秒数<input id="batch-seconds" type="number" required min="1" max="86400" value="10"></label>
        <label>并行线程<select id="batch-workers">${Array.from({length:workerLimit},(_,i)=>i+1).map(n=>`<option value="${n}" ${n===parallel?'selected':''}>${n}</option>`).join('')}</select></label>
      </fieldset>
      <div class="batch-run">
        <div>
          <span id="batch-status" role="status">各组种子连续递增，按相同模拟时长比较</span>
          <progress aria-label="整体进度" value="0" max="1" hidden></progress>
        </div>
        <button class="outline danger" type="button" id="batch-cancel" hidden>停止实验</button>
        <button class="primary" type="submit" id="batch-start">开始实验</button>
      </div>
    </form>
    <section id="batch-results" hidden>
      <div class="batch-table">
        <table>
          <thead><tr><th>种子</th><th>模拟时间</th><th>器件总数</th>
            <th class="batch-linear">线性</th><th class="batch-sum">叠加</th><th class="batch-mix">乘积</th><th>锁存</th>
            <th>召唤</th><th>端口损毁</th><th>静默断开</th>
            <th class="batch-burst">自爆</th><th class="batch-shared">分出寿命</th></tr></thead>
          <tbody></tbody>
        </table>
      </div>
      <p>器件数按结束时统计。事件次数为累计值。分出寿命只计算邻居实际收到的额度，单位为 MAV。</p>
    </section>`;
  const find=s=>root.querySelector(s);
  const form=find('form'), start=find('#batch-start'), cancel=find('#batch-cancel');
  const seed=find('#batch-seed'), count=find('#batch-count');
  const status=find('#batch-status'), progress=find('progress'), body=find('tbody');
  let url=null;
  const active=new Set();
  function stop(message) {
    for(const w of active)w.terminate();
    active.clear();
    if(url)URL.revokeObjectURL(url);
    url=null;
    find('fieldset').disabled=false;
    cancel.hidden=true;
    start.hidden=false;
    if(message) {
      status.textContent=message;
      for(const row of body.rows)if(!row.dataset.done)row.cells[1].textContent='已停止';
    }
  }
  form.oninput=()=>count.setCustomValidity('');
  form.onsubmit=event=>{
    event.preventDefault();
    if(active.size)return;
    const first=+seed.value, amount=+count.value;
    const ticks=30*+find('#batch-seconds').value;
    const threads=Math.min(amount,+find('#batch-workers').value);
    if(first+amount>2**32){
      count.setCustomValidity('最后一组种子不能超过 4294967295');
      count.reportValidity();
      return;
    }
    let completed=0,cursor=0;
    const begun=performance.now();
    body.replaceChildren();
    const fields=find('thead tr').cells.length;
    for(let i=0;i<amount;i++){
      const row=body.insertRow();
      row.insertCell().textContent=first+i;
      row.insertCell().textContent='排队中';
      while(row.cells.length<fields)row.insertCell().textContent='—';
    }
    find('#batch-results').hidden=false;
    find('fieldset').disabled=true;
    progress.hidden=false;
    start.hidden=true;
    cancel.hidden=false;
    progress.value=0;
    progress.max=amount*ticks;
    const update=()=>{status.textContent=`${threads} 线程 · 已完成 ${completed} / ${amount} 组`};
    update();
    const fail=()=>stop('实验启动或运行失败，请减少并行线程或初始器件数后重试。');
    try {
      for(let k=0;k<threads;k++){
        const worker=new Worker('./batch-worker.cjs',{name:'信号对照 '+(k+1)});
        active.add(worker);
        let row, last=0;
        const next=()=>{
          const i=cursor++;
          last=0;
          row=body.rows[i];
          row.cells[1].textContent='0 s';
          worker.postMessage({ticks,config:{...settings,seed:first+i}});
        };
        worker.onerror=worker.onmessageerror=()=>{if(active.has(worker))fail()};
        worker.onmessage=({data})=>{
          if(!active.has(worker))return;
          progress.value+=data.tick-last;
          last=data.tick;
          row.cells[1].textContent=(last/30).toFixed(last===ticks?0:1)+' s';
          if(!data.types)return;
          const {total,types,birth,broken,release,burst,shared}=data;
          [total,types.linear,types.sum,types.mix,types.latch,birth,broken,release,burst,shared].forEach((value,i)=>{
            row.cells[i+2].textContent=value.toLocaleString();
          });
          row.dataset.done='1';
          completed++;
          update();
          if(cursor<amount)next();
          else {
            worker.terminate();
            active.delete(worker);
            if(completed===amount)stop(`${threads} 线程 · ${amount} 组已完成 · 耗时 ${((performance.now()-begun)/1000).toFixed(2)} 秒`);
          }
        };
        next();
      }
    }catch{fail()}
  };
  cancel.onclick=()=>stop(`已停止 · 保留 ${body.querySelectorAll('[data-done]').length} 组完成结果`);
  root.onkeydown=e=>e.stopPropagation();
  find('#batch-close').onclick=()=>root.close();
  root.addEventListener('close',()=>{stop();root.remove()},{once:true});
  document.body.appendChild(root);
  root.showModal();
  return root;
}

