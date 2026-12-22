"""Typeset the editable Markdown and its data figures as HTML and printable PDF."""
from pathlib import Path
import base64
import re
import subprocess

import markdown

ROOT=Path(__file__).resolve().parent.parent
HERE=ROOT/'experiments'
TARGET=ROOT/'output/pdf'
TARGET.mkdir(parents=True,exist_ok=True)
(ROOT/'tmp/pdfs').mkdir(parents=True,exist_ok=True)


def embed(match):
    path=ROOT/match.group(1)
    raw=base64.b64encode(path.read_bytes()).decode('ascii')
    return f'src="data:image/png;base64,{raw}"'


def main():
    sections=(ROOT/'实验总结.md').read_text(encoding='utf8').strip().split('\n\n---\n\n')
    names=['主要发现','周期降阈','时序对照','结构复制','信息传递','迁移与恢复','联合检验','机制与复核']
    assert len(sections)==len(names)
    styles=(HERE/'report.css').read_text(encoding='utf8')
    doc=['<!doctype html><html lang="zh-CN"><head><meta charset="utf-8">',
         '<meta name="viewport" content="width=device-width, initial-scale=1">',
         '<title>信号世界的避灾、复制与自发行为</title><style>',styles,'</style></head><body>']
    for index,(name,section) in enumerate(zip(names,sections),1):
        body=markdown.markdown(section,extensions=['tables'])
        body=re.sub(r'src="(experiments/figures/[^"]+\.png)"',embed,body)
        body=re.sub(r'<a href="([^"]+)">',r'<a href="../../\1">',body)
        body=body.replace('<p><img ','<p class="picture"><img ')
        doc.append(f'<section class="sheet p{index}"><header><b>信号世界</b><span>{name}</span>'
                   '<time>2026-12-21 UTC</time></header>'
                   f'<article>{body}</article><footer><span>信号世界  /  涌现实验</span>'
                   f'<b>{index:02d} / {len(sections):02d}</b></footer></section>')
    doc.append('</body></html>')
    (TARGET/'实验总结.html').write_text('\n'.join(doc),encoding='utf8')
    subprocess.run(['node','desktop/launch.cjs','--print-report'],cwd=ROOT,check=True)


if __name__=='__main__':
    main()
