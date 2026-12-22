"""Scientific figures made directly from the recorded frames and paired runs."""
from pathlib import Path
import json
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.patches import Circle
import numpy as np

ROOT=Path(__file__).resolve().parent
RESULTS=ROOT/'results'
OUT=ROOT/'figures'
OUT.mkdir(exist_ok=True)
INK='#1f2741'
SECOND='#4d5d7d'
PURPLE='#6444d8'
TEAL='#007d75'
GOLD='#b04d13'
MUTED='#8995ae'
plt.rcParams.update({'font.family':'Microsoft YaHei','font.size':10,'axes.unicode_minus':False,
                   'axes.edgecolor':'#ccd3e2','axes.spines.right':False,'axes.spines.top':False,
                   'xtick.color':SECOND,'ytick.color':SECOND,'axes.labelcolor':SECOND,
                   'text.color':INK,'legend.frameon':False,'lines.linewidth':2.15})


def save(fig,name):
    fig.savefig(OUT/(name+'.png'),dpi=165,facecolor='white',bbox_inches='tight',pad_inches=.18)
    plt.close(fig)


def hazard(data,analysis):
    fig,(left,right)=plt.subplots(1,2,figsize=(12,4.1))
    fig.subplots_adjust(wspace=.29,bottom=.2,top=.78)
    for ax in (left,right):
        ax.set_axisbelow(True)
        ax.grid(axis='y',color='#e7eaf2',lw=.85)
        ax.tick_params(length=0,pad=6)
    left.set_title('第七轮前后，周期组已提前降载',loc='left',pad=16,weight='bold',fontsize=13)
    left.axvspan(-.5,4.5,color='#ffefcf',lw=0)
    for arm,label,color,style in [('periodic','周期训练',PURPLE,'-'),('irregular','乱序训练',TEAL,'--')]:
        rows=data['hazard']['main']['runs'][arm]['frames']
        x=np.asarray([f['t']-231 for f in rows])
        y=np.asarray([f['gain'] for f in rows])
        left.plot(x,y,ls=style,c=color,label=label)
        left.scatter([-1],[y[x==-1][0]],s=33,color=color,zorder=4)
    left.set(xlim=(-12,12),ylim=(.86,1.038),xticks=[-12,-8,-4,0,4,8,12],
             ylabel='平均增益',xlabel='相对第 231 拍的时间（拍）')
    left.text(2,1.005,'降阈',color='#884318',ha='center',fontsize=9)
    left.legend(loc='upper left',ncol=2,fontsize=9)
    right.set_title('没有补充材料时，所有阵列最终熄灭',loc='left',pad=16,weight='bold',fontsize=13)
    for arm,label,color,style in [('periodic','周期学习',PURPLE,'-'),('irregular','乱序学习',TEAL,'--'),
                                  ('frozen','周期冻结',MUTED,':')]:
        row=analysis['lifetime'][arm]
        right.plot(np.asarray(row['meanLive'])*100/392,ls=style,c=color,label=label)
    right.set(xlim=(0,76),ylim=(-1,102),xticks=[0,10,20,30,40,50,60,70],
              yticks=[0,20,40,60,80,100],ylabel='初始端口存活率（%）',xlabel='冲击轮数')
    right.legend(loc='upper right',fontsize=9)
    fig.text(.09,-.007,'左图为 256 个配对种子的世界均值。右图另用 128 个种子，已灭绝世界在之后各轮按零计。',color=SECOND,fontsize=9)
    save(fig,'avoidance')


def panel(ax,frame,bounds=None,other=None,minus=(),grid=False,contacts=True):
    cells={(x,y):s for x,y,s,*_ in frame['cells']}
    if bounds:
        x0,x1,y0,y1=bounds
    else:
        xx,yy=zip(*cells)
        x0,x1,y0,y1=min(xx),max(xx),min(yy),max(yy)
    ax.set_xlim(x0-1,x1+1)
    ax.set_ylim(y1+1,y0-1)
    ax.set_aspect('equal')
    ax.axis('off')
    if grid:
        for k in np.arange(x0-.5,x1+1):
            ax.plot([k,k],[y0-.5,y1+.5],lw=.5,c='#e1e6f1',zorder=-2)
        for k in np.arange(y0-.5,y1+1):
            ax.plot([x0-.5,x1+.5],[k,k],lw=.5,c='#e1e6f1',zorder=-2)
    for x,y in minus:
        ax.add_patch(Circle((x,y),.40,fill=False,ls='--',ec='#8d9ab5',lw=1.1))
    for x,y in (cells if contacts else ()):
        for u,v in ((x+1,y),(x,y+1)):
            if (u,v) in cells:
                ax.plot([x,u],[y,v],lw=1.8,color=MUTED,zorder=0)
    for (x,y),sign in cells.items():
        ax.add_patch(Circle((x,y),.355,fc=PURPLE if sign>0 else TEAL,lw=0))
        ax.plot([x-.16,x+.16],[y,y],c='white',lw=1)
        if sign==1:
            ax.plot([x,x],[y-.16,y+.16],c='white',lw=1)
    if other:
        ref={(x,y):s for x,y,s,*_ in other['cells']}
        for key in cells.keys()|ref.keys():
            if cells.get(key)!=ref.get(key):
                ax.add_patch(Circle(key,.47,fill=False,ec=GOLD,lw=1.7))


def lineage(data):
    fig,axes=plt.subplots(2,4,figsize=(12,6.8),gridspec_kw={'height_ratios':[.95,1.1]})
    fig.subplots_adjust(hspace=.61,wspace=.24)
    for row,(key,dates,labels) in enumerate([
           ('natural',(0,4,6,10),('初态','亲本','两份','四份')),
           ('ring',(0,4,9,10),('初态','亲本','重组','四份'))]):
        a=data['records'][key]
        for ax,t,text in zip(axes[row],dates,labels):
            frame=a['frames'][t]
            panel(ax,frame)
            box=ax.get_subplotspec().get_position(fig)
            fig.text((box.xmin+box.xmax)/2,box.ymax+.01,f'第 {t} 拍  ·  {text}',
                     ha='center',fontsize=10,color=SECOND)
    fig.text(.12,.97,'折带    种子 12385805',fontsize=13,weight='bold')
    fig.text(.12,.53,'八格环    种子 144',fontsize=13,weight='bold')
    fig.text(.12,.03,'各帧独立缩放，展示整场。紫色为正相，绿色为反相，灰线为四向实连线，对角场耦合未画出。',fontsize=9,color=SECOND)
    save(fig,'replication')


def behavior(data):
    fig,axes=plt.subplots(2,3,figsize=(10.7,5.8))
    fig.subplots_adjust(hspace=.18,wspace=.14)
    r=data['records']['recovery']
    for j,t in enumerate((4,5,6)):
        for row,arm in enumerate(('frames','perturbed')):
            ax=axes[row,j]
            f=r[arm][t]
            panel(ax,f,bounds=(1,5,-1,3),other=r['perturbed' if row==0 else 'frames'][t],grid=True)
            if not row:
                label=('删除一台','仍有差异','恢复一致')[j]
                ax.set_title(f'第 {t} 拍  ·  {label}',weight='bold',fontsize=11,pad=9)
    for y,label in zip((.70,.285),('原轨迹','干预后')):
        fig.text(.13,y,label,ha='right',fontsize=11,weight='bold')
    fig.text(.13,.025,'种子 205，橙圈标出不一致位置。恢复按同一时刻的全场位置、相位与接线判断，允许器件 ID 更替。',fontsize=9,color=SECOND)
    save(fig,'recovery')


def codeword(data):
    fig,axes=plt.subplots(2,1,figsize=(11,4.8),gridspec_kw={'height_ratios':[4.5,8.5]})
    fig.subplots_adjust(hspace=.16)
    e=data['records']['word']
    for ax,t in zip(axes,[0,2]):
        f=e['frames'][t]
        panel(ax,f)
        for i,b in enumerate(e['word']):
            if i%2==0:
                ax.axvspan(4*i-.5,4*i+3.5,color='#eff1fa',lw=0,zorder=-1)
            if t==0: ax.text(4*i+1.5,-1.18,b,ha='center',va='bottom',weight='bold',fontsize=12)
        ax.text(-1.4,1,f'第 {t} 拍',ha='right',va='center',weight='bold',fontsize=10)
    fig.text(.09,.001,'人工初态 01101001，每四列表示一位。同一套局部场规则推演两拍，得到上下两个完整、分离的副本。',fontsize=9,color=SECOND)
    save(fig,'words')


def combined(data):
    a=data['joint']['witness']['sets']
    fig,axes=plt.subplots(1,3,figsize=(11.1,4.2),gridspec_kw={'width_ratios':[1.15,1.15,3.2]})
    fig.subplots_adjust(left=.04,right=.98,wspace=.41,top=.84,bottom=.23)
    for ax,arm,label in zip(axes[:2],('online','erase'),('保留学习','全部清零')):
        frame=a[arm][-1]
        panel(ax,frame,bounds=(9,13,5,16),grid=True,contacts=False)
        ax.set_title(label,fontsize=11,weight='bold',pad=10)
        ax.add_patch(Circle((10,13),.49,fill=False,ec=GOLD,lw=1.8))
    ax=axes[2]
    ax.set_title('标记位置的增益与端口损毁',loc='left',fontsize=12,weight='bold',pad=10)
    ax.axvspan(230.5,234.35,color='#ffefcf',lw=0)
    ax.set_axisbelow(True)
    ax.grid(axis='y',color='#e7eaf2',lw=.8)
    for k,style,c,label in [('online','-',PURPLE,'保留学习'),('erase','--',TEAL,'全部清零')]:
        ys=[f['gain'] for f in a[k]]
        ax.plot(range(224,235),ys,marker='o',markersize=3,ls=style,c=c,label=label)
    ax.plot([233],[1.0],marker='x',color=GOLD,ms=8,mew=2)
    ax.annotate('最后一个端口烧断',xy=(233,1),xytext=(228.7,1.024),fontsize=9,color=GOLD,
                arrowprops={'arrowstyle':'-','color':GOLD,'lw':.9})
    ax.set(xlim=(223.8,234.35),ylim=(.865,1.045),xticks=[224,226,228,230,232,234],
           yticks=[.9,.95,1],xlabel='模拟拍',ylabel='增益')
    ax.legend(loc='lower left',fontsize=9)
    fig.text(.025,.03,'阵列种子 21000033。左侧为第 234 拍的载波信号，橙圈标出 (10, 13)。右图浅色区域为降阈时段。',fontsize=9,color=SECOND)
    save(fig,'joint')


def first_example(data):
    s=data['records']['bridge']
    fig,axes=plt.subplots(1,4,figsize=(11,3.2))
    fig.subplots_adjust(left=.04,right=.96,wspace=.1,bottom=.17,top=.80)
    examples=[(s['frames'][0],'随机散布'),(s['frames'][6],'七线亲本'),
              (s['frames'][10],'两个完整副本'),(s['branch'][14],'隔离其一后再复制')]
    for ax,(f,label) in zip(axes,examples):
        panel(ax,f)
        box=ax.get_subplotspec().get_position(fig)
        fig.text((box.xmin+box.xmax)/2,.87,f"第 {f['t']} 拍  ·  {label}",ha='center',weight='bold',fontsize=10)
    fig.text(.06,.03,'种子 144。每份含 8 台器件和 7 条线。紫色、绿色为相反相位。最后一帧来自第 10 拍保留一个子结构的对照分支。',fontsize=9,color=SECOND)
    save(fig,'example')


if __name__=='__main__':
    raw=(RESULTS/'replay.js').read_text(encoding='utf8')
    data=json.loads(raw.split('window.LAB_RESULTS=',1)[1].strip().rstrip(';'))
    stats=json.loads((RESULTS/'analysis.json').read_text(encoding='utf8'))
    hazard(data,stats)
    lineage(data)
    behavior(data)
    codeword(data)
    combined(data)
    first_example(data)
