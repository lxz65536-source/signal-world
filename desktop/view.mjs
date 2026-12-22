import { drawOverview } from './overview.mjs';
import { Layer, glyphInk, fieldColor } from './layers.mjs';

export const types = {
  linear:{name:'线性',eq:'y = ax',color:'#7554e8',dark:'#6039d4',tint:'#ede7ff',path:'M5 18 18 5 M10 5h8v8'},
  sum:{name:'叠加',eq:'y = ax₁ + bx₂',color:'#13af9a',dark:'#008d7e',tint:'#d6f8ef',path:'M4 12h16 M12 4v16'},
  mix:{name:'乘积',eq:'y = ax₁x₂',color:'#f38c39',dark:'#e96e1a',tint:'#ffecd5',path:'M5.8 5.8 18.2 18.2 M18.2 5.8 5.8 18.2'},
  latch:{name:'三稳态锁存',eq:'m ∈ [−1, 1]',color:'#2577cc',dark:'#165293',tint:'#e2f1ff',path:'M3 17h5V7h8v10h5'}
};
for(const t of Object.values(types)) t.glyph=new Path2D(t.path);
const turn=2*Math.PI;

function disk(c,x,y,r,fill,stroke,width=1) {
  c.beginPath(); c.arc(x,y,r,0,turn);
  if(fill){c.fillStyle=fill;c.fill()}
  if(stroke){c.strokeStyle=stroke;c.lineWidth=width;c.stroke()}
}
function segment(c,x,y,a,b,color,width) {
  c.beginPath(); c.moveTo(x,y); c.lineTo(a,b);
  c.strokeStyle=color;c.lineWidth=width;c.stroke();
}
// All intact ports use the same ring. Only damage has a distinct mark.
function sprite(side,res,paint) {
  const n=document.createElement('canvas');
  n.width=n.height=side*res;
  const g=n.getContext('2d');
  g.setTransform(res,0,0,res,n.width/2,n.height/2);
  g.lineCap=g.lineJoin='round';
  paint(g);
  return n;
}
function makeSprites(res) {
  const cache={res};
  for(const [kind,t] of Object.entries(types)){
    const body=[false,true].map(live=>sprite(68,res,g=>{
      if(live) {
        disk(g,0,0,28,t.color+'13');
        disk(g,0,0,32,t.color+'09');
      }
      disk(g,0,2.5,23,'#25245a15');
      disk(g,0,0,22,'#fff',t.color,live?2.4:1.8);
      const grad=g.createLinearGradient(0,-22,0,22);
      grad.addColorStop(0,'#ffffff');
      grad.addColorStop(1,t.tint);
      disk(g,0,0,19.3,live?t.tint:grad);
      g.translate(-12,-12);g.lineWidth=3.4;g.strokeStyle=t.dark;g.stroke(t.glyph);
    }));
    const port=sprite(15,res,g=>disk(g,0,0,5.25,'#fff',t.color,1.65));
    // The same glyph pair can be reused across all analysis palettes.
    const mark=['#ffffff','#24314b'].map(ink=>sprite(26,res,g=>{
      g.translate(-12,-12);g.lineWidth=3.3;g.strokeStyle=ink;g.stroke(t.glyph);
    }));
    cache[kind]={body,port,mark};
  }
  cache.neutral=sprite(15,res,g=>disk(g,0,0,5.25,'#fff','#58647c',1.4));
  cache.broken=sprite(15,res,g=>{
    disk(g,0,0,5.25,'#fff','#abb0c2',1.65);
    segment(g,-2,-2,2,2,'#d84457',1.6);
    segment(g,-2,2,2,-2,'#d84457',1.6);
  });
  return cache;
}

function drawNode(v,d,selected,hover,focus) {
  const {c,scale,cache}=v, t=types[d.kind], active=selected||hover;
  const x=d.x-v.cx,y=d.y-v.cy;
  const analysis=v.mode!=='type',founder=v.mode==='lineage'&&d.id===d.rootId;
  const field=v.mode==='field';
  const color=analysis?v.layer.color(d):t.color;
  const border=analysis?'#272e47':t.dark;
  let live=false;
  if(!analysis)for(const p of d.ports)if(p.spectrum.size){live=true;break}
  // At map scale individual glyphs are subpixel. Show occupied cells and
  // preserve a visible selection, even at the minimum world-fit zoom.
  if(scale<.35){
    const r=Math.max(field&&!d.reception?13:20,.5/scale);
    if(founder){
      const w=r+Math.min(3,1.25/scale);
      c.fillStyle=border;c.fillRect(x-w,y-w,2*w,2*w);
    }
    c.fillStyle=analysis?color:live?t.dark:t.color+'7d';
    c.fillRect(x-r,y-r,2*r,2*r);
    if(scale>.17&&!analysis){
      const a=d.angle;
      segment(c,x+7*Math.cos(a),y+7*Math.sin(a),x+15*Math.cos(a),y+15*Math.sin(a),'#ffffff',1.45/scale);
    }
    if(active)disk(c,x,y,r+4/scale,null,border,1.5/scale);
    return;
  }
  if(active)disk(c,x,y,32,color+'0c',analysis?border:color,selected?2:1);
  const sprites=cache[d.kind];
  if(analysis){
    disk(c,x,y,21.5,color,founder?border:'#ffffff',founder?3:1.3);
    if(v.mode==='memory'&&d.kind==='latch'){
      c.font='bold 21px Consolas,monospace';c.textAlign='center';
      c.fillStyle=d.level?'#fff':'#284060';c.fillText(d.level>0?'A':d.level<0?'B':'·',x,y+7);
    }else c.drawImage(sprites.mark[glyphInk(color)==='#ffffff'?0:1],x-13,y-13,26,26);
  }else c.drawImage(sprites.body[live?1:0],x-34,y-34,68,68);
  if(scale<.40&&!active)return;
  if(d.forward||d.turn){
    c.save();c.translate(x,y);c.rotate(d.angle);
    if(d.forward){
      segment(c,28,-4,32,0,border,2.4);
      segment(c,28,4,32,0,border,2.4);
    }
    if(d.turn){
      c.strokeStyle=border;c.lineWidth=2.2;
      c.beginPath();c.arc(0,0,30,-1.94,-.89);c.stroke();
      segment(c,18.8,-23.3,18,-29,border,2.2);
    }
    c.restore();
  }
  if(d.pinned)disk(c,x,y-14,2.6,'#313650');
  for(const p of d.ports){
    const px=p.x-v.cx,py=p.y-v.cy;
    if(focus===p)disk(c,px,py,9,'#fff','#2b2d49',1.7);
    if(field&&p.fieldValue>0){
      disk(c,px,py,5.25,fieldColor(p.fieldValue),'#fff',1.6);
      continue;
    }
    c.drawImage(p.broken?cache.broken:analysis?cache.neutral:sprites.port,px-7.5,py-7.5,15,15);
  }
  if(v.options.labels||active){
    c.font='bold 13px Consolas,monospace';c.textAlign='center';
    c.lineWidth=4;c.strokeStyle='#f6f7fb';c.strokeText('#'+d.id,x,y+43);
    c.fillStyle='#545b77';c.fillText('#'+d.id,x,y+43);
  }
}

function cable(v,p,phase) {
  const {c,cx,cy}=v,q=p.peer;
  const net=v.mode==='network';
  const col=v.mode==='type'?'#7668ce':net?v.layer.color(p.owner):'#586480';
  const x=p.x-cx,y=p.y-cy,a=q.x-cx,b=q.y-cy;
  const live=(p.spectrum.size>0||q.spectrum.size>0)&&v.options.flow&&v.mode!=='field';
  if(v.scale<.4){
    segment(c,x,y,a,b,net||live?col:'#a5adc2',(net?1.5:1)/v.scale);
    return;
  }
  const k=Math.min(37,Math.hypot(a-x,b-y)*.42);
  const x1=x+k*Math.cos(p.angle+p.owner.angle),y1=y+k*Math.sin(p.angle+p.owner.angle);
  const x2=a+k*Math.cos(q.angle+q.owner.angle),y2=b+k*Math.sin(q.angle+q.owner.angle);
  c.beginPath();c.moveTo(x,y);c.bezierCurveTo(x1,y1,x2,y2,a,b);
  c.strokeStyle=live?col+'30':'#ffffff';c.lineWidth=live?7:4;c.stroke();
  c.strokeStyle=net||live?col:'#a5adc2';c.lineWidth=net||live?2.6:1.8;c.stroke();
  if(!live)return;
  // A midpoint pulse has no arbitrary flow direction.
  disk(c,(x+3*x1+3*x2+a)/8,(y+3*y1+3*y2+b)/8,
       3.6+.85*Math.cos(phase*turn),'white',col,1.7);
}

// Use the recorded cell centers, even if a recipient has since moved.
// 24 ticks = 0.8 simulation seconds. At map scale only the flash is legible.
function drawBurst(v,e,t) {
  const {c,scale}=v,x=e.x-v.cx,y=e.y-v.cy;
  c.globalAlpha=1-t;
  const r=5+24*t;
  if(scale<.12){
    disk(c,x,y,r,null,'#e83461',1/scale);
    return;
  }
  const width=Math.max(2,1.3/scale);
  disk(c,x,y,r,'#ff537734','#eb315d',width);
  if(scale>=.38){
    const a=r*.8,b=a+6*(1-t);
    c.beginPath();
    for(const i of [-1,1])for(const j of [-1,1]){
      c.moveTo(x+i*a,y+j*a);
      c.lineTo(x+i*b,y+j*b);
    }
    c.strokeStyle='#bd1d4c';c.stroke();
  }
  if(!e.shared||!e.recipients?.length)return;
  const progress=Math.min(1,t*1.45),trail=Math.max(0,progress-.36);
  for(const target of e.recipients){
    const dx=target.x-e.x,dy=target.y-e.y;
    const tx=x+dx*progress,ty=y+dy*progress;
    c.globalAlpha=Math.min(1,(1-t)*2.5);
    segment(c,x+dx*trail,y+dy*trail,tx,ty,'#087e72',width);
    disk(c,tx,ty,Math.max(4,1.5/scale),'#1ad9ad','#fff',width*.62);
    if(progress===1)disk(c,tx,ty,6+(t-.69)*52,null,'#00aa84',width);
  }
}

// Draw just the grid lines that intersect the viewport. At distant zoom
// levels each visible square represents a power-of-two block of cells.
function gridBackground(v,w) {
  const {c,width,height,cx,cy,scale,centerY}=v;
  const ox=width/2-cx*scale,oy=centerY-cy*scale;
  const left=Math.max(0,ox),right=Math.min(width,ox+w.width*scale);
  const top=Math.max(0,oy),bottom=Math.min(height,oy+w.height*scale);
  const edge=left>0||top>0||right<width||bottom<height;
  if(edge){
    c.fillStyle='#e5e7f0';c.fillRect(0,0,width,height);
    if(left>=right||top>=bottom)return;
  }
  c.fillStyle='#f6f7fb';c.fillRect(left,top,right-left,bottom-top);
  if(!v.options.grid)return;
  let step=(w.grid?.step??48)*scale;
  while(step<16)step*=2;
  const firstX=ox+Math.ceil((left-ox)/step)*step;
  const firstY=oy+Math.ceil((top-oy)/step)*step;
  c.beginPath();
  for(let i=firstX;i<=right;i+=step){
    const x=Math.floor(i)+.5;c.moveTo(x,top);c.lineTo(x,bottom);
  }
  for(let i=firstY;i<=bottom;i+=step){
    const y=Math.floor(i)+.5;c.moveTo(left,y);c.lineTo(right,y);
  }
  c.strokeStyle='#e8eaf3';c.lineWidth=1;c.stroke();
  if(step<32)return;
  c.beginPath();
  for(let x=firstX;x<=right;x+=step)for(let y=firstY;y<=bottom;y+=step){
    c.rect(Math.floor(x)-.5,Math.floor(y)-.5,2,2);
  }
  c.fillStyle='#d7dbea';c.fill();
}

// Field links use telemetry from the physics tick. Only draw sampled pairs;
// a nearest search or a field raster on the UI thread would duplicate work.
// Faint dashed arrows are observations. The solid curves are physical wires.
function fieldSamples(v,w,visible,focus){
  const {c,cx,cy,scale}=v;
  if(scale<.36)return;
  const span=1/scale;
  c.save();
  c.beginPath();
  for(const d of visible)for(const p of d.ports){
    if(!p.fieldValue||p===focus)continue;
    const s=w.get(p.sourceId);
    if(!s)continue;
    const dx=p.x-s.x,dy=p.y-s.y;
    const length=Math.hypot(dx,dy);
    if(length<=s.r+8)continue;
    const x=p.x-cx,y=p.y-cy;
    const nx=dx/length,ny=dy/length;
    c.moveTo(s.x-cx+nx*s.r,s.y-cy+ny*s.r);
    c.lineTo(x,y);
    if(scale<.58||length<s.r+20)continue;
    const size=4*span;
    const endX=x-10*nx,endY=y-10*ny;
    c.moveTo(endX-size*(nx+ny*.6),endY-size*(ny-nx*.6));
    c.lineTo(endX,endY);
    c.lineTo(endX-size*(nx-ny*.6),endY-size*(ny+nx*.6));
  }
  c.strokeStyle='#6484bd86';
  c.lineWidth=1.18*span;
  c.setLineDash([5*span,2*span]);c.stroke();
  c.restore();
}

// Screen-space guide stays legible even when zoomed out. Closely spaced
// pairs use a bent arrow so it clears the device and receiver outlines.
function fieldGuide(v,w,p){
  if(!p||p.peer||p.broken||!p.sourceId)return;
  const {c,scale,width,height}=v;
  const targetX=width/2+(p.x-v.cx)*scale,targetY=v.centerY+(p.y-v.cy)*scale;
  if(targetX<0||targetY<0||targetX>width||targetY>height)return;
  const s=w.get(p.sourceId);
  const ink='#285dd0';
  let label='#'+p.sourceId+' 已离场';
  c.save();c.setTransform(v.ratio,0,0,v.ratio,0,0);
  let flagX=targetX,flagY=targetY;
  if(s){
    const dx=p.x-s.x,dy=p.y-s.y,dist=Math.hypot(dx,dy);
    const nx=dist?dx/dist:1,ny=dist?dy/dist:0;
    const sourceX=targetX-dx*scale,sourceY=targetY-dy*scale;
    const radius=Math.max(s.r*scale+4,6);
    disk(c,sourceX,sourceY,radius,'#285dd00e','#ffffff',4.7);
    disk(c,sourceX,sourceY,radius,null,ink,2.4);
    const bend=Math.max(0,radius+44-dist*scale);
    const sign=nx>=0?1:-1;
    const ax=(sourceX+targetX)/2+ny*bend*sign;
    const ay=(sourceY+targetY)/2-nx*bend*sign;
    const a=Math.atan2(ay-sourceY,ax-sourceX);
    const b=Math.atan2(targetY-ay,targetX-ax);
    const tx=targetX-Math.cos(b)*Math.max(5,6*scale);
    const ty=targetY-Math.sin(b)*Math.max(5,6*scale);
    c.beginPath();
    c.moveTo(sourceX+radius*Math.cos(a),sourceY+radius*Math.sin(a));
    c.quadraticCurveTo(ax,ay,tx,ty);
    c.moveTo(tx-7*Math.cos(b+.52),ty-7*Math.sin(b+.52));
    c.lineTo(tx,ty);
    c.lineTo(tx-7*Math.cos(b-.52),ty-7*Math.sin(b-.52));
    c.lineWidth=4.5;c.strokeStyle='white';c.stroke();
    c.lineWidth=2.25;c.strokeStyle=ink;c.stroke();
    flagX=(sourceX+targetX+2*ax)/4+ny*18*sign;
    flagY=(sourceY+targetY+2*ay)/4-nx*18*sign;
    const distance=p.fieldDistance??dist/(w.grid?.step??48);
    label='#'+p.sourceId+' · '+distance.toFixed(2)+' 格';
  }
  c.font='600 12px "Segoe UI","Microsoft YaHei UI",sans-serif';
  const box=c.measureText(label).width+20;
  const x=Math.max(4,Math.min(flagX-box/2,width-box-4));
  const y=Math.max(4,Math.min(flagY-(s?11:36),height-26));
  c.fillStyle='#ffffffef';c.strokeStyle='#c9d7f5';c.lineWidth=1;
  c.beginPath();c.roundRect(x,y,box,22,6);c.fill();c.stroke();
  c.fillStyle=ink;c.textAlign='center';c.textBaseline='middle';c.fillText(label,x+box/2,y+11);
  c.restore();
}

export class View {
  constructor(node) {
    this.node=node;this.c=node.getContext('2d',{alpha:false});
    this.zoom=1;this.x=0;this.y=0;this.ratio=1;
    this.options={grid:true,flow:true,labels:false};
    this.mode='type';
    this.layer=new Layer();
    this.pos={x:-1e3,y:-1e3};
    this.visible=[];
  }
  prepareLayer(w){this.layer.prepare(this.mode,w)}
  resize(w) {
    const n=this.node,oldScale=this.scale;
    this.ratio=Math.min(window.devicePixelRatio,2);
    this.width=n.clientWidth;this.height=n.clientHeight;
    n.width=Math.round(this.width*this.ratio);n.height=Math.round(this.height*this.ratio);
    this.centerY=this.height/2-29;
    this.fitWidth=Math.max(1,this.width-18);
    this.fitHeight=Math.max(1,this.height-100);
    this.base=Math.min(this.fitWidth/(w.frameWidth||1200),this.fitHeight/(w.frameHeight||820));
    this.minZoom=Math.min(1,this.fitWidth/w.width/this.base,this.fitHeight/w.height/this.base);
    if(oldScale){this.x*=this.scale/oldScale;this.y*=this.scale/oldScale}
  }
  get scale(){return this.zoom*this.base}
  screenToWorld(x,y,w) {
    return {x:(x-this.width/2-this.x)/this.scale+w.width/2,y:(y-this.centerY-this.y)/this.scale+w.height/2};
  }
  changeZoom(f,x=this.width/2,y=this.centerY) {
    const next=Math.min(5,Math.max(this.minZoom,this.zoom*f));
    this.x+=(x-this.width/2-this.x)*(1-next/this.zoom);
    this.y+=(y-this.centerY-this.y)*(1-next/this.zoom);
    this.zoom=next;
  }
  focusAll(w) {
    let l=Infinity,r=-Infinity,t=Infinity,b=-Infinity;
    if(w.fast)[l,r,t,b]=w.fast.bounds;
    else for(const d of w.devices){
      l=Math.min(l,d.x);r=Math.max(r,d.x);
      t=Math.min(t,d.y);b=Math.max(b,d.y);
    }
    if(!w.fast&&!w.devices.length){this.x=this.y=0;this.zoom=1;return}
    const padding=2*(w.grid?.step??48);
    this.zoom=Math.max(this.minZoom,Math.min(1,this.fitWidth/(r-l+padding)/this.base,this.fitHeight/(b-t+padding)/this.base));
    this.x=(w.width-l-r)*this.scale/2;
    this.y=(w.height-t-b)*this.scale/2;
  }
  hit(pos,w) {
    let d=null,p=null,best=32**2;
    const check=item=>{
      if(!item)return;
      const dist=(item.x-pos.x)**2+(item.y-pos.y)**2;
      if(dist<best){best=dist;d=item}
    };
    // The outer edge of a port may protrude into a neighboring cell.
    if(w.grid){
      const step=w.grid.step;
      for(let i=-1;i<=1;i++)for(let j=-1;j<=1;j++){
        const x=pos.x+i*step,y=pos.y+j*step;
        if(x>=0&&y>=0&&x<w.width&&y<w.height)check(w.grid.at(x,y));
      }
    }else for(const item of w.devices)check(item);
    if(d){
      const radius=Math.min(13,Math.max(7,8/this.scale));
      let dist=radius*radius;
      for(const port of d.ports){
        const v=(port.x-pos.x)**2+(port.y-pos.y)**2;
        if(v<dist){p=port;dist=v}
      }
    }
    return {d,p};
  }
  draw(w,chosen,focus,drag,add) {
    const {c,width,height,ratio,scale,options,visible}=this;
    if(width<=0||height<=0)return;
    if(w.fast&&(this.mode!=='network'||scale>=.08||chosen||drag?.wire||add))w.expand();
    this.prepareLayer(w);
    const res=Math.min(6,Math.max(2,Math.ceil(scale*ratio)));
    if(!this.cache||this.cache.res<res)this.cache=makeSprites(res);
    // Canvas paths may internally use float32. Subtract the camera in JS
    // before constructing paths to retain subpixel detail even past 2^30.
    const cx=this.cx=w.width/2-this.x/scale,cy=this.cy=w.height/2-this.y/scale;
    c.setTransform(ratio,0,0,ratio,0,0);
    gridBackground(this,w);
    if(w.fast){
      drawOverview(this,w.fast);
      if(options.flow&&scale>=.04){
        c.save();c.translate(width/2,this.centerY);c.scale(scale,scale);
        for(const e of w.bursts){
          const age=w.tick-e.tick;
          if(age>=24)break;
          drawBurst(this,e,age/24);
        }
        c.restore();
      }
      return;
    }
    c.translate(width/2,this.centerY);c.scale(scale,scale);c.lineCap=c.lineJoin='round';
    const margin=64;
    const x0=cx-width/2/scale-margin,x1=cx+width/2/scale+margin;
    const y0=cy-this.centerY/scale-margin,y1=cy+(height-this.centerY)/scale+margin;
    const inside=d=>d.x>=x0&&d.y>=y0&&d.x<=x1&&d.y<=y1;
    visible.length=0;
    for(const d of w.devices)if(inside(d))visible.push(d);
    const hover=this.hit(this.pos,w).d;
    if(options.flow&&scale>=.15&&this.mode!=='heat'&&this.mode!=='field')for(const e of w.events){
      const t=(w.tick-e.tick)/26;
      if(t>=1)break;
      if(!inside(e))continue;
      const x=e.x-cx,y=e.y-cy;
      c.globalAlpha=(1-t)*.65;
      if(e.type==='release'){
        const angle=Math.atan2(e.dy||0,e.dx||1),r=10+t*36;
        c.beginPath();
        c.arc(x,y,r,angle-.95,angle+.95);
        c.moveTo(x-r*Math.cos(angle-.95),y-r*Math.sin(angle-.95));
        c.arc(x,y,r,angle+Math.PI-.95,angle+Math.PI+.95);
        c.lineWidth=2.8;c.strokeStyle='#ed9447';c.stroke();
      }else if(e.type==='birth'||e.type==='pulse'||e.type==='break'){
        disk(c,x,y,12+40*t,null,e.type==='break'?'#e77d67':'#4dbfa4',1.5);
      }
    }
    c.globalAlpha=1;
    if(this.mode==='field')fieldSamples(this,w,visible,focus);
    const network=this.mode==='network';
    const cableScale=network ? .08 : this.mode==='type' ? .17 : .35;
    if(scale>=cableScale){
      const phase=(w.tick%30)/30;
      // Manually wired edges can cross the viewport with both ends outside.
      for(const d of w.devices)for(const p of d.ports){
        if(!p.peer||d.id>=p.peer.device||(!network&&scale<.35&&!p.spectrum.size&&!p.peer.spectrum.size))continue;
        const q=p.peer;
        if(p.x<x0&&q.x<x0||p.x>x1&&q.x>x1||p.y<y0&&q.y<y0||p.y>y1&&q.y>y1)continue;
        cable(this,p,phase);
      }
    }
    if(this.mode==='heat'){
      // An empty launch site retains its historical colour until the event
      // leaves the time window. A square distinguishes it from a current
      // occupant in close-up. The count never follows a moving device.
      const cells=this.layer.vacant,r=Math.max(20,.5/scale);
      for(let i=0;i<cells.length;i+=3){
        const x=cells[i],y=cells[i+1];
        if(x<x0||x>x1||y<y0||y>y1)continue;
        const n=cells[i+2],color=this.layer.heatColor(n);
        c.fillStyle=color;c.fillRect(x-cx-r,y-cy-r,2*r,2*r);
        if(scale>=.60){
          c.font='bold 15px Consolas, monospace';c.textAlign='center';
          c.fillStyle=glyphInk(color);c.fillText(n,x-cx,y-cy+5);
        }
      }
    }
    if(drag?.wire){
      c.setLineDash([5,5]);segment(c,drag.p.x-cx,drag.p.y-cy,this.pos.x-cx,this.pos.y-cy,'#7554e8',2);c.setLineDash([]);
    }
    for(const d of visible)if(d!==chosen)drawNode(this,d,false,!add&&d===hover,null);
    if(chosen&&inside(chosen))drawNode(this,chosen,true,false,focus);
    if(this.mode==='memory'&&chosen?.kind==='latch'&&chosen.origin){
      const parent=w.get(chosen.origin.id);
      if(parent&&inside(parent))disk(c,parent.x-cx,parent.y-cy,27,null,'#2577cc',2/scale);
    }
    if(options.flow&&scale>=.04){
      // Dedicated recent events survive heavy traffic in the general log.
      for(const e of w.bursts??w.events){
        const age=w.tick-e.tick;
        if(age>=24)break;
        if(e.type==='burst'&&inside(e))drawBurst(this,e,age/24);
      }
      c.globalAlpha=1;
    }
    if(this.mode==='field')fieldGuide(this,w,focus);
    if(add&&inside(this.pos)){
      const x=w.grid?w.grid.snap(this.pos.x):this.pos.x;
      const y=w.grid?w.grid.snap(this.pos.y):this.pos.y;
      const t=types[add];
      disk(c,x-cx,y-cy,22,t.tint,w.clear(x,y)?t.color:'#e96363',2.5);
    }
  }
}
export function chart(n,history,capacity,signed=false,color='#7554e8') {
  const c=n.getContext('2d'),r=Math.min(2,devicePixelRatio),w=n.clientWidth,h=n.clientHeight;
  if(w<1||h<1)return;
  if(n.width!==Math.round(w*r)||n.height!==Math.round(h*r)) {n.width=Math.round(w*r);n.height=Math.round(h*r)}
  c.setTransform(r,0,0,r,0,0);c.clearRect(0,0,w,h);
  c.setLineDash([3,4]);
  for(const y of [4,h/2,h-4])segment(c,0,y,w,y,'#e5e6f1',1);
  c.setLineDash([]);
  if(!history.length)return;
  const max=Math.max(1,...history.map(Math.abs)),start=signed?h/2:h-4;
  const inc=(w-5)/(capacity-1),left=(capacity-history.length)*inc;
  let x=0,y=0;
  c.beginPath();c.lineJoin='round';
  history.forEach((v,i)=>{
    x=left+i*inc;y=start-v/max*(start-5);
    if(i===0)c.moveTo(x,y);else c.lineTo(x,y);
  });
  c.strokeStyle=color;c.lineWidth=1.65;c.stroke();
  const g=c.createLinearGradient(0,0,0,h);
  g.addColorStop(0,color+'46');g.addColorStop(1,color+'03');
  c.lineTo(x,start);c.lineTo(left,start);c.closePath();c.fillStyle=g;c.fill();
  disk(c,x,y,3.2,color,'white',1);
}


