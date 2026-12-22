// Read the same transfer snapshot as the full inspector. No graph objects
// or signal computation on this path. Used for far network maps only.
import {step} from './mirror.mjs';
import {groupColor} from './layers.mjs';
export const stride=14;
const swap=[4,5,6,13];
function find(parent,i){
  let p=i;
  while(parent[p]>=0)p=parent[p];
  while(i!==p){const j=parent[i];parent[i]=p;i=j}
  return p;
}
const gray=0xcdd3e0;
const rgb=new Map();
function color(id){
  const css=groupColor(id);
  let c=rgb.get(css);if(c===undefined){c=parseInt(css.slice(1),16);rgb.set(css,c)}
  return c;
}
export class Overview{
  constructor(){this.capacity=0;this.version=0}
  set(frame){
    const n=this.count=frame.count;
    if(this.capacity<n||this.capacity>Math.max(65536,n*4)){
      const len=this.capacity=Math.ceil(n/4096)*4096;
      this.parent=new Int32Array(len);this.min=new Uint32Array(len);
      this.data=new Uint32Array(len*stride);
      this.vertices=new Uint32Array(3*len);
      let slots=1;while(slots<2*len)slots*=2;
      this.keys=new Uint32Array(slots);
      this.values=new Uint32Array(slots);
    }
    const {data,parent,min,vertices,keys,values}=this;
    const mask=keys.length-1;keys.fill(0);
    data.set(new Uint32Array(frame.buffer,0,n*stride));
    let left=Infinity,right=-Infinity,top=Infinity,bottom=-Infinity;
    for(let i=0,at=0;i<n;i++,at+=stride){
      const id=data[at],x=data[at+1],y=data[at+2];
      let j=Math.imul(id,0x9e3779b1)&mask;
      while(keys[j])j=(j+1)&mask;
      keys[j]=id;values[j]=i;
      parent[i]=-1;min[i]=id;
      if(x<left)left=x;if(x>right)right=x;
      if(y<top)top=y;if(y>bottom)bottom=y;
      vertices[3*i]=x;vertices[3*i+1]=y;
    }
    this.bounds=[(left+.5)*step,(right+.5)*step,(top+.5)*step,(bottom+.5)*step];
    let count=n,largest=n?1:0;
    // Transfers encode each undirected edge at the lower-ID endpoint.
    for(let i=0,at=0;i<n;i++,at+=stride){
      for(let k=0;k<4;k++){
        const id=data[at+swap[k]];
        if(!id)continue;
        let j=Math.imul(id,0x9e3779b1)&mask;
        while(keys[j]&&keys[j]!==id)j=(j+1)&mask;
        if(!keys[j])throw Error('Missing wire endpoint');
        let a=find(parent,i),b=find(parent,values[j]);
        if(a===b)continue;
        if(parent[b]<parent[a]){const tmp=a;a=b;b=tmp}
        parent[a]+=parent[b];parent[b]=a;
        min[a]=Math.min(min[a],min[b]);
        largest=Math.max(largest,-parent[a]);count--;
      }
    }
    for(let i=0;i<n;i++){
      const head=find(parent,i);
      vertices[i*3+2]=parent[head]===-1?gray:color(min[head]);
    }
    this.network={count,largest};this.version++;
  }
  // The ordinary picker needs only the cell center at overview zoom.
  nearest(x,y){
    let best=32*32,index=-1;
    const v=this.vertices;
    for(let i=0;i<this.count;i++){
      const ds=((v[i*3]+.5)*step-x)**2+((v[i*3+1]+.5)*step-y)**2;
      if(ds<best){index=i;best=ds}
    }
    return index;
  }
}
// One instance per device. Subtract integer coordinates before the shader
// converts them to pixels: the grid origin is too large for Float32.
function makeGPU(){
  const canvas=document.createElement('canvas');
  const gl=canvas.getContext('webgl2',{alpha:true,antialias:true,depth:false,stencil:false});
  if(!gl)return null;
  const program=gl.createProgram();
  for(const [type,src] of [
    [gl.VERTEX_SHADER,`#version 300 es
    precision highp float;
    precision highp int;
    layout(location=0) in uvec3 info;
    uniform ivec2 origin;
    uniform vec2 shift,screen;
    uniform float pitch,radius;
    out vec3 tint;
    void main(){
      vec2 center=vec2(ivec2(info.xy)-origin)*pitch+shift;
      vec2 corner=vec2(float(gl_VertexID&1),float(gl_VertexID>>1))*2.0-1.0;
      vec2 ndc=(center+radius*corner)/screen*2.0-1.0;
      gl_Position=vec4(ndc.x,-ndc.y,0.0,1.0);
      tint=vec3((info.z>>16u)&255u,(info.z>>8u)&255u,info.z&255u)/255.0;
    }`],
    [gl.FRAGMENT_SHADER,`#version 300 es
    precision highp float;
    in vec3 tint;
    out vec4 pixel;
    void main(){pixel=vec4(tint,1.0);}`]]){
    const shader=gl.createShader(type);gl.shaderSource(shader,src);gl.compileShader(shader);
    if(!gl.getShaderParameter(shader,gl.COMPILE_STATUS))return null;
    gl.attachShader(program,shader);gl.deleteShader(shader);
  }
  gl.linkProgram(program);if(!gl.getProgramParameter(program,gl.LINK_STATUS))return null;
  const uniforms=Object.fromEntries(['origin','shift','screen','pitch','radius'].map(k=>[k,gl.getUniformLocation(program,k)]));
  gl.useProgram(program);const buffer=gl.createBuffer();
  gl.bindBuffer(gl.ARRAY_BUFFER,buffer);
  gl.enableVertexAttribArray(0);gl.vertexAttribIPointer(0,3,gl.UNSIGNED_INT,12,0);gl.vertexAttribDivisor(0,1);
  let old,version;
  return (v,data)=>{
    if(gl.isContextLost())return false;
    if(canvas.width!==v.node.width||canvas.height!==v.node.height){
      canvas.width=v.node.width;canvas.height=v.node.height;
      gl.viewport(0,0,canvas.width,canvas.height);
    }
    if(old!==data||version!==data.version){
      gl.bufferData(gl.ARRAY_BUFFER,data.vertices.subarray(0,3*data.count),gl.DYNAMIC_DRAW);
      old=data;version=data.version;
    }
    const x=Math.floor(v.cx/step),y=Math.floor(v.cy/step);
    gl.uniform2i(uniforms.origin,x,y);
    gl.uniform2f(uniforms.shift,v.width*.5+((x+.5)*step-v.cx)*v.scale,v.centerY+((y+.5)*step-v.cy)*v.scale);
    gl.uniform2f(uniforms.screen,v.width,v.height);
    gl.uniform1f(uniforms.pitch,step*v.scale);gl.uniform1f(uniforms.radius,Math.max(20*v.scale,.5));
    gl.clear(gl.COLOR_BUFFER_BIT);gl.drawArraysInstanced(gl.TRIANGLE_STRIP,0,4,data.count);
    if(gl.isContextLost())return false;
    v.c.drawImage(canvas,0,0,v.width,v.height);
    return true;
  };
}
export function drawOverview(v,data){
  if(v.gpu===undefined){try{v.gpu=makeGPU()}catch{v.gpu=null}}
  if(v.gpu&&v.gpu(v,data))return;
  const c=v.c,a=data.vertices,s=v.scale,r=Math.max(20*s,.5);
  for(let i=0;i<data.count*3;i+=3){
    const x=v.width*.5+((a[i]+.5)*step-v.cx)*s,y=v.centerY+((a[i+1]+.5)*step-v.cy)*s;
    if(x<-r||x>v.width+r||y<-r||y>v.height+r)continue;
    c.fillStyle='#'+a[i+2].toString(16).padStart(6,'0');c.fillRect(x-r,y-r,2*r,2*r);
  }
}
