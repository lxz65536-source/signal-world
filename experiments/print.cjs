'use strict';
const {app,BrowserWindow}=require('electron');
const fs=require('node:fs');
const path=require('node:path');
const target=path.join(__dirname,'..','output','pdf');
const profile=path.join(__dirname,'..','tmp','pdfs','print');
fs.mkdirSync(profile,{recursive:true});
app.setPath('userData',profile);
app.commandLine.appendSwitch('force-device-scale-factor','1');
app.whenReady().then(async()=>{
  const win=new BrowserWindow({show:false,width:1100,height:1200,webPreferences:{backgroundThrottling:false}});
  try {
    await win.loadFile(path.join(target,'实验总结.html'));
    const pages=await win.webContents.executeJavaScript("("+
      (async()=>{
        // Keep the downloadable PDF independent of the build machine's file URLs.
        document.querySelectorAll('a[href^="../../"]').forEach(a=>a.removeAttribute('href'));
        await document.fonts.ready;
        await Promise.all([...document.images].map(i=>i.decode()));
        return [...document.querySelectorAll('.sheet')].map(page=>{
          const a=page.querySelector('article');
          return {
            page:page.className,
            gap:Math.round(page.querySelector('footer').getBoundingClientRect().top-a.getBoundingClientRect().bottom),
            overflow:a.scrollWidth-a.clientWidth
          };
        });
      }).toString()+")()");
    console.log(pages);
    if (pages.some(p=>p.gap<8||p.overflow>1)) throw new Error('Page exceeds printable area');
    const bytes=await win.webContents.printToPDF({printBackground:true,preferCSSPageSize:true,
      pageSize:'A4',margins:{top:0,left:0,right:0,bottom:0},generateTaggedPDF:true});
    fs.writeFileSync(path.join(target,'实验总结.pdf'),bytes);
  } finally {win.destroy()}
}).then(()=>app.exit(0),e=>{console.error(e);app.exit(1)});
