// Launch the installed runtime normally. On some Windows workspaces even
// electron --version stops with STATUS_BREAKPOINT before application JS.
// Reuse the same files in a per-launch temporary directory in that case.
'use strict';
const fs=require('node:fs');
const path=require('node:path');
const os=require('node:os');
const {spawnSync}=require('node:child_process');
const installed=require('electron');
const project=fs.realpathSync.native(path.join(__dirname,'..'));
const args=process.argv.slice(2);
const test=['--ui-test','--print-report'].includes(args[0]);
const entry=test?path.join(project,'experiments',args[0]==='--ui-test'?'ui.test.cjs':'print.cjs'):project;
if(test)args.shift();
const parent=fs.realpathSync.native(os.tmpdir());
let runtime=installed,temp;
try {
  if (process.platform==='win32' && !process.env.ELECTRON_OVERRIDE_DIST_PATH) {
    const probe=spawnSync(installed,['--version'],{windowsHide:true,encoding:'utf8'});
    if (probe.error) throw probe.error;
    if ((probe.status>>>0)===0x80000003) {
      temp=fs.mkdtempSync(path.join(parent,'signal-world-electron-'));
      const dest=path.join(temp,'dist');
      fs.cpSync(path.dirname(installed),dest,{recursive:true});
      runtime=path.join(dest,path.basename(installed));
      console.log('当前目录的 Electron 版本探测异常，临时使用相同运行时的副本。');
    }
  }
  const result=spawnSync(runtime,[entry,...args],{stdio:'inherit',cwd:project,windowsHide:test});
  if (result.error) throw result.error;
  process.exitCode=result.status??1;
} finally {
  // Remove only the unique directory created above, never the installed app.
  if (temp && path.dirname(temp)===parent && fs.realpathSync.native(temp)===temp) {
    fs.rmSync(temp,{recursive:true,force:true,maxRetries:5,retryDelay:200});
  }
}
