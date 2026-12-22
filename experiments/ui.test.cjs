// Local UI regression. Private, hidden test window, no screen or network access.
const {app,BrowserWindow}=require('electron');
const assert=require('node:assert/strict');
const fs=require('node:fs');
const path=require('node:path');
const build=path.join(__dirname,'build');
fs.mkdirSync(build,{recursive:true});
fs.mkdirSync(path.join(build,'ui-profile'),{recursive:true});
app.commandLine.appendSwitch('force-device-scale-factor','1');
app.setPath('userData',path.join(build,'ui-profile'));
const pause=ms=>new Promise(r=>setTimeout(r,ms));
async function until(test,description) {
  for(let n=0;n<120;n++) {
    if(await test())return;
    await pause(75);
  }
  throw new Error('Timed out at '+description);
}
async function test() {
  const win=new BrowserWindow({width:1440,height:910,useContentSize:true,show:false,
    webPreferences:{nodeIntegration:true,nodeIntegrationInWorker:true,contextIsolation:false,backgroundThrottling:false}});
  const web=win.webContents;
  const errors=[];
  web.on('console-message',(_e,level,msg,line,src)=>{
    if(level>=3)errors.push({msg,line,src});
  });
  const main=js=>web.executeJavaScript(js,true);
  const shot=async name=>{
    if(!process.argv.includes('--screens'))return;
    web.invalidate();
    await pause(130);
    await web.capturePage();
    await pause(170);
    fs.writeFileSync(path.join(build,name+'.png'),(await web.capturePage()).toPNG());
  };
  try {
    await win.loadFile(path.join(__dirname,'..','desktop','index.html'));
    await until(()=>main("document.querySelector('#engineState').textContent.includes('C++')"),'main');
    await main("document.querySelector('#emergence').click()");
    await until(()=>web.mainFrame.frames.some(f=>f.url.includes('experiments/index.html')),'iframe');
    const child=web.mainFrame.frames.find(f=>f.url.includes('experiments/index.html'));
    const inner=js=>child.executeJavaScript(js,true);
    const click=sel=>inner('document.querySelector('+JSON.stringify(sel)+').click()');
    const text=sel=>inner('document.querySelector('+JSON.stringify(sel)+').textContent');
    const closed=()=>inner("!document.querySelector('#run').disabled");
    await until(()=>inner("!!document.querySelector('#settings')&&!document.querySelector('#settings').hidden"),'worker port');
    await shot('01-hazard');
    assert.equal(await text('#result'),'7.85%');
    await click('#next');
    assert.match(await text('#clock'),/^231 /);
    await inner("document.querySelector('#seed').value='40001'");
    await click('#run');
    await until(closed,'native hazard');
    assert.equal(await text('#result'),'9.57%');
    await click('#reset');
    assert.equal(await text('#result'),'7.85%');
    await inner("const profile=document.querySelector('#profile');profile.value='descending';profile.dispatchEvent(new Event('change'))");
    assert.equal(await text('#result'),'7.96%');
    await inner("profile.value='stairs';profile.dispatchEvent(new Event('change'))");
    assert.equal(await text('#result'),'22.03%');
    await shot('09-stairs');
    await click('#run');
    await until(closed,'native staircase');
    assert.match(await text('#clock'),/255$/);
    await inner("profile.value='main';profile.dispatchEvent(new Event('change'))");
    await click('[data-mode="copy"]');
    assert.equal(await text('#result'),'1 → 2');
    await shot('02-connected');
    await click('#jumps button:last-child');
    assert.equal(await inner("document.querySelectorAll('.cell').length"),8);
    await click('#jumps button:nth-child(4)');
    assert.equal(await inner("document.querySelectorAll('.cell').length"),16);
    await inner("const v=document.querySelector('#variant'); v.value='ring';v.dispatchEvent(new Event('change'))");
    assert.equal(await text('#result'),'1 → 4');
    await shot('03-ring');
    await click('#run');
    await until(closed,'native ring');
    await inner("const seek=document.querySelector('#seek');seek.value='4';seek.dispatchEvent(new Event('input'))");
    assert.equal(await inner("document.querySelectorAll('.cell').length"),8);
    await inner("document.querySelector('.cell').dispatchEvent(new MouseEvent('click',{bubbles:true}))");
    await click('#remove');
    await until(closed,'remove a real device');
    assert.equal(await inner("document.querySelectorAll('.cell[data-side=\"1\"]').length"),7);
    await shot('04-remove');
    await inner("v.value='natural';v.dispatchEvent(new Event('change'))");
    assert.equal(await inner("document.querySelectorAll('.cell').length"),24);
    await shot('07-natural');
    await inner("v.value='word';v.dispatchEvent(new Event('change'))");
    assert.equal(await inner("document.querySelectorAll('.cell').length"),128);
    await shot('08-word');
    await inner("document.querySelector('#word').value='10101011'");
    await click('#run');
    await until(closed,'custom word');
    assert.match(await text('#source'),/10101011/);
    await click('#jumps button:nth-child(2)');
    assert.equal(await inner("document.querySelectorAll('.cell').length"),128);
    await click('#jumps button:nth-child(3)');
    assert.equal(await inner("document.querySelectorAll('.cell').length"),256);
    await click('[data-mode="move"]');
    assert.match(await text('#result'),/20/);
    await shot('05-motion');
    await inner("v.value='fast';v.dispatchEvent(new Event('change'))");
    assert.match(await text('#result'),/8/);
    await click('[data-mode="return"]');
    assert.match(await text('#read'),/差异/);
    await shot('06-recover');
    await click('#next');
    assert.match(await text('#read'),/相同/);
    await click('[data-mode="joint"]');
    assert.match(await text('#read'),/相位场不同/);
    assert.match(await text('#clock'),/234 \/ 234/);
    await shot('10-joint');
    await inner("v.value='keep_one';v.dispatchEvent(new Event('change'))");
    assert.match(await text('#read'),/相位场相同/);
    await inner("v.value='combined';v.dispatchEvent(new Event('change'))");
    await click('#next');
    assert.match(await text('#read'),/相位场相同/);
    await shot('11-combined');
    await main("document.querySelector('#labClose').click()");
    await until(()=>main("!document.querySelector('#labDialog').open"),'close');
    await until(()=>main("document.querySelector('#timer').textContent!=='00:00:00'"),'resume');
    await main("document.querySelector('#emergence').click()");
    await until(()=>web.mainFrame.frames.some(f=>f.url.includes('experiments/index.html')),'reopen');
    const reopened=web.mainFrame.frames.find(f=>f.url.includes('experiments/index.html'));
    await until(()=>reopened.executeJavaScript("!!document.querySelector('#settings')&&!document.querySelector('#settings').hidden"),'reconnected worker port');
    await main("document.querySelector('#labClose').click()");
    await win.loadFile(path.join(__dirname,'index.html'));
    for (const width of [320,390,720,784,1024,1280]) {
      win.setContentSize(width,840);
      await pause(80);
      for (const mode of ['hazard','copy','move','return','joint']) {
        await main("document.querySelector('[data-mode="+mode+"]').click()");
        await pause(20);
        assert.ok(await main("document.documentElement.scrollWidth<=document.documentElement.clientWidth+1"),
                  'Horizontal overflow: '+width+' '+mode);
        assert.ok(await main("document.querySelector('#plot').childElementCount>0"),'Empty plot');
        if (width===390 || (width===784 && mode==='return')) await shot('layout-'+width+'-'+mode);
      }
    }
    const portable=path.join(__dirname,'..','output','实验回放.html');
    if (fs.existsSync(portable)) {
      // Load the single-file copy in a directory without lab.css or results.
      const target=path.join(build,'detached.html');
      fs.copyFileSync(portable,target);
      await win.loadFile(target);
      assert.equal(await main("document.getElementById('result').textContent"),'7.85%');
      await main("document.querySelector('[data-mode=copy]').click()");
      assert.equal(await main("document.querySelectorAll('.cell').length"),16);
      await main("document.querySelector('#back').click()");
      assert.equal(await main("document.querySelectorAll('.cell').length"),12);
      assert.equal(await main("document.querySelector('#settings').hidden"),true);
      fs.unlinkSync(target);
    }
    assert.deepEqual(errors,[]);
    console.log('Native trial, isolation, intervention, resume and 30 responsive layouts passed.');
  } finally {
    if(errors.length)console.error(errors);
    win.destroy();
  }
}
app.whenReady().then(test).then(()=>app.exit(0),e=>{console.error(e);app.exit(1)});
