# 涌现实验复核手册

[实验总结](../实验总结.md) · [交互回放](index.html) · [事前判据和追加检验](protocol.md)

## 查看与重算

直接打开 `experiments/index.html` 即可查看随项目保存的逐拍数据，离线版只读。单独拷走 [output/实验回放.html](../output/实验回放.html) 也能查看，不需要安装软件或启动服务。桌面端可输入种子、改变冲击间隔、选择并删除器件或翻转相位，也可输入八位几何编码。进入实验对话框时主世界暂停，关闭后恢复原运行状态。实验结果只在对话框内变化。

```powershell
npm.cmd ci
npm.cmd run build:core
npm.cmd test
npm.cmd run test:ui
npm.cmd start
```

在右侧“世界概览”选择“涌现实验 · 降阈与自复制”。离线回放的“原生内核重算”区域只在桌面端显示。切换归档方案会还原该方案的记录。自定义时只运行一个种子，不能用单局数值替换批统计。选中器件后，删除与反相均从相同开局重算到指定拍，右图为单次干预的新分支。恢复原记录可开始新的独立干预。

## 批量复现

当前 Windows 环境使用 Vivado 2023.2 所带 MinGW-w64 GCC 9.3.0，Python 使用 Anaconda base 3.13.5。[依赖清单](../requirements.txt)记录了本机核对的直接依赖版本，包含分析和绘图用的 NumPy、Matplotlib 以及生成报告用的 Markdown。原生扩展需要项目已安装的 `node-api-headers`。命令在项目根目录执行。

请在可写的项目副本中用 `npm.cmd ci` 安装锁定的 Node 依赖。首次安装需要下载 Electron 运行时，详见[桌面版运行说明](../README.md#运行桌面版)。仓库不含本机的 `node_modules`、原生二进制文件或临时浏览器配置。只查看回放、Markdown、PDF 和数据不需要安装依赖。

```powershell
& 'C:\ProgramData\anaconda3\python.exe' -m pip install -r requirements.txt
& 'C:\ProgramData\anaconda3\python.exe' experiments/run.py all --threads 6
```

该命令会重建扩展并按原种子覆盖 `experiments/results` 中同名实验输出和 `experiments/figures` 中的图。运行前退出正在占用扩展的本项目桌面实例。没有联网、外部数据或定时任务。编译器可由 `CXX` 指定。分阶段调用时将 `all` 换成下表名称，先完成 `build`。只看归档无需编译。

| 阶段 | 计算 | 主要产物 |
|---|---|---|
| build | 构建 C++17 运行器和桌面原生扩展 | `build/*.exe`、`../core/build/signal_core.node` |
| search | 局部系数扫描、取消规模限制的复核、空间返回、几何与相位探索 | `field-*.csv`、`band-search.csv`、`variants.csv`、`mutations.csv`、`recovery-scan.csv` |
| hazard | 先导、正式、间隔变化、逐级加深、持续降阈、稳健性、等信号和寿命试验 | `main.csv`、`transfer.csv`、`stairs.csv`、`robust.csv`、`signal-budget.csv`、`lifetime*.csv` |
| analyze | 逐端口位图和配对统计，依赖 hazard | `analysis.json`、`paired.csv` |
| joint | 在同一阵列上加载 13 Hz 相位和背景驱动 | `joint*.csv`、`joint-summary.json` |
| field | C++ 实体装配、反相、删除、隔离、时间回归、八位编码和独立稀疏求解器核验，读取 band-search | `field.json`、`supplement.json`、`geometry.json`、`*-holdout.csv`、`*-interventions.csv` |
| replay | 通过 Node-API 重推对照、核对位置与 ID、导出逐拍数据与图 | `replay.js`、`../experiments/figures/*.png` 与单文件回放 |

完整复跑会重新生成 `results/sha256.txt`。请提前保留原清单，复跑后在相同编译条件下逐项比较。列表只覆盖实验的 CSV、JSON、JS，不含自身、图像和二进制。浮点结果可能随编译器、数学库或平台变化。不同平台不应以文件哈希代替逐项核验。

### 报告与桌面启动

更新稿件和统计结果后，使用 `& 'C:\ProgramData\anaconda3\python.exe' experiments/report.py` 从根目录的 Markdown 稿和图重新生成 `output/pdf/实验总结.html`、`output/pdf/实验总结.pdf`。使用 Python Markdown 与项目的 Electron 打印引擎。打印版 PDF 不嵌入本机文件路径，数据链接请从 Markdown 打开。

在本机，项目路径内 Electron 35.7.5 在执行应用代码前就以 `0x80000003` 退出，直接调用 `--version` 可以复现。核对安装包后，同一份运行时放到用户临时目录即可启动。排查参考了 [Electron 同类启动问题记录](https://github.com/electron/electron/issues/54614)，没有据此推断本机具体的系统根因。`desktop/launch.cjs` 只在 Windows 默认运行时的版本探测得到该错误时临时复制当前安装的运行时，正常退出后清理。此时需要约 300 MB 临时磁盘空间。未改系统 ACL，未关闭沙箱。若已有 `ELECTRON_OVERRIDE_DIST_PATH` 则尊重外部指定的运行时。

## 数据读法

- `main.csv` 等以一行一个世界分支记录。第七轮前在用端口数为 `live`，首拍与整轮实际烧断数为 `lost1`、`lost`。`hot` 只是挑战前负荷超过测试阈值的个数。每局损毁率为 `lost/live`，先按局计算再跨种子平均。`energyPerInitial` 是冲击前每初始端口每拍存活信号绝对值之和的均值，无能量守恒含义。
- `before`、`firstMask`、`end` 分别为冲击前、首拍后和整轮后的位图。最左十六进制字符记录前四个端口，字符内最低位在先。索引为 `2*(id-1)+port`。读取时须保留前导零。`analyze.py` 将字符反序后转换成位集，核对不复活及累计损失守恒。
- `*-trace.csv` 为每批第一个种子的逐拍记录，不是均值。`replay.js` 中的降阈曲线由桌面端同一接口对全部展示分支逐拍重算后平均。清零控制关闭后续学习，保留权重控制也冻结学习，便于隔离已学权重的作用。
- `paired.csv` 中差值为前一分支减后一分支。比例类差值以百分点计，`lost` 为绝对个数，`gainBefore` 是倍数。`sameTest` 和 `sameFirst` 只看两组测试前同时存活的端口。每个种子内的端口相互作用，统计抽样单位始终是种子。
- `field-*.csv` 的 `rule` 行依次为对角系数、自反馈、下界、上界、迟滞、试次、先熄灭、超规模、先回归、双相及单相复制计数。观察器只统计每局首次事件。`hit` 行的最后字段是相对于第一格的坐标与相位。`return` 行记录同形平移及原地回归。`band-search.csv` 的批次列为矩形标志、首种子、数量和终拍仍超过 144 格的未命中世界数。
- `field.json` 等实际帧中，`cells` 的每项依次为横坐标、纵坐标、正负相位、实体 ID、出生拍。只有四向直接相邻的器件接实线。对角场无实体连线。朝向固定，坐标和相位加上接线即可确定该模式的下一拍。另用每帧的 ID 和出生拍排除把同一批器件整体搬运当成复制。
- `phase_run.exe` 的五个参数依次为对角、自反馈、下界、上界、迟滞。标准输入每项任务先给种子、最后一拍、初始三元组个数（负数表示随机）、干预拍、干预个数，再给 `x y sign` 初态和 `x y action` 干预。动作 0 为删去，1 为反相。标准输出每帧先给时刻、累计出生、累计消失、连线数、器件数，随后给出每台五项状态。
- `joint.csv` 中 `probe=0` 表示两个已选输入同时出现，其他数字为相位散布种子。`seed` 是独立的阵列驱动种子。`formed` 只比较第 230 拍，`matched` 只比较终点，`exact` 要求全部帧符合无损参照。`no_shock` 仍承受前六轮训练损失。
- `compare.cpp` 是普通模式逐帧对照的取样程序，和待检查版本的 `engine.cpp` 一起编译。运行时传入输出文件名，会写入约 332 MB 未压缩记录。参考版本文件摘要与对照结果在 `protocol.md` 中。这个兼容性检查不属于每次实验复跑的必要步骤。
