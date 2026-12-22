# Signal World · 信号世界

[中文介绍](#中文) · [MIT License](LICENSE) · [Offline replay](output/实验回放.html) · [Illustrated report (Chinese)](实验总结.md) · [PDF](output/pdf/实验总结.pdf)

**Can a circuit make a copy of itself if each part can only react to nearby signals?** In one experiment, eight parts formed an I-shaped circuit. Four ticks later there were two copies. When we removed either copy, the one left behind could make another pair.

Signal World is a 2D simulator. Imagine a sheet of graph paper covered with tiny electronic parts. Every tick, they exchange signals through wires. Signals can make parts turn or move, and moving changes who can connect next. Each connection ends at a port that can burn out under excessive load.

The experiments change the rules in two specific ways. In one setup, parts use recent signals to predict the next input. In another, local signals determine where parts appear or disappear. **The copying example uses the second setup.** No part has a blueprint for the whole circuit.

<img src="docs/parts.png" width="55%" alt="Individual parts connected by thin wires"> <img src="docs/overview.png" width="40%" alt="A large cluster of parts viewed from afar">

*Two views from development. On the left, follow a wire from a purple arrow to an orange multiplier or a green adder. On the right, thousands of parts form a single visible shape. These are separate snapshots.*

## Watch one circuit become two

Download [实验回放.html](output/实验回放.html) with GitHub’s **Download raw file** button and open the saved file in a browser. The recording works offline without installing anything. The controls and reports are in Chinese.

1. Select **结构复制** (replication), then **亲本** (parent). At tick 6, count the eight dots and seven wires. The + and − signs show the two signal phases.
2. Select **子代** (offspring). At tick 10, compare the positions, signs and wires in both copies. All the original parts are gone.
3. Select **隔离一个子代** (isolate one copy), then **下一周期** (next cycle). The remaining copy produces two on its own.

![Two copies at tick 10 in the desktop experiment. The offline replay hides the controls for running new trials.](docs/replication.png)

## What we observed

| Question | Observation | Limits |
|---|---|---|
| How often did copies appear? | The [seven-wire pattern](experiments/results/additional-holdout.csv) appeared in 64 of 4,096 new random starts. With different settings, a ring made four copies. All six offspring across the two examples replicated in isolation. | Copies can cancel each other on contact. The 256 eight-bit patterns in a separate test were supplied by hand. |
| Can parts prepare for overload? | We periodically lowered the load that ports could withstand. Output fell before the next drop. Across [256 paired trials](experiments/results/main.csv), the seventh shock destroyed 7.85% of surviving ports on average, versus 9.08% with irregular training and 18.45% after clearing learned weights. | The periodic group had already lost 47.97% of its original ports. All [512 long runs](experiments/results/lifetime.csv) without replenishment ended in extinction. |
| Can a pattern travel or recover? | One pattern moved two grid squares in 20 ticks while the parts stayed put. Another rejoined its undamaged trajectory two ticks after one part was removed. | Recovery depended on timing. None of [738 three-part deletions](experiments/results/recovery-interventions.csv) recovered. |
| Did learning help preserve a copy? | In [2,048 paired trials](experiments/results/joint.csv), the signal pattern matched the undamaged reference at every frame in 81 runs with learning retained and 50 with weights cleared. | This used a selected input on existing hardware. A faster pattern had zero complete runs in both groups. |

These results apply to the experimental rules. They do not establish that the default world produces all these behaviors, that reproduction can continue indefinitely, or that life or open-ended evolution has emerged.

## Run the desktop simulator

Development is paused, but you can continue. Use the desktop app to change seeds, remove parts or reverse their phase. Open **世界概览 → 涌现实验 · 降阈与自复制**. For viewing results alone, the offline replay is enough.

<details>
<summary>Desktop screenshot · connected groups shown in different colors</summary>

![The default world and its network statistics](docs/world.png)

</details>

**Dependency warning.** The archive keeps Electron 35.7.5 for reproducibility. `npm audit` flagged high-severity issues in Electron and extract-zip. The desktop app enables Node.js in the renderer and disables context isolation. Run only trusted local project files. The offline replay does not use Electron.

Tested on Windows x64 with Node.js 24 and MinGW-w64 GCC 9.3. The build defaults to the compiler bundled with Vivado 2023.2. For another location, set `$env:CXX` to the full path to `g++.exe`. The first install may download Electron separately. Build on the target CPU.

```powershell
npm.cmd ci
npm.cmd run build:core
npm.cmd test
npm.cmd run test:ui
npm.cmd start
```

For batch runs, follow the [reproduction guide](experiments/README.md) in a separate copy. A full run overwrites results, figures and the [checksum manifest](experiments/results/sha256.txt). See the [protocol](experiments/protocol.md), [earlier experiments](历史实验记录.md) and [technical reference](docs/reference.zh.md) for details in Chinese.

---

## 中文

[MIT 许可证](LICENSE) · [离线回放](output/实验回放.html) · [图文实验总结](实验总结.md) · [打印版 PDF](output/pdf/实验总结.pdf) · [复核手册](experiments/README.md)

**如果每个零件只能感受到附近的信号，一段电路能复制自己吗？** 在一次实验里，八个器件连成了一个“工”字。四拍之后，场上出现了两个一模一样的“工”字。拿走其中任意一个，剩下的那个还能再变成两个。

信号世界是一个二维模拟器。可以把它想成一张铺满电子零件的方格纸。时间每前进一拍，器件就沿着连线交换信号。信号能让器件转向、移动，位置变了，下一拍能接上的邻居也会变。信号太强，接口还会烧坏。

为了看看这些局部互动能产生什么行为，我们另外做了两类实验。一类让器件根据最近几拍的信号预测下一拍的输入，另一类让附近的信号决定哪些格子会装上器件、哪些器件会解体。**开头的复制现象出现在第二类实验中。** 每个器件都没有整张电路的图纸。

<img src="docs/parts.png" width="55%" alt="局部放大，可以看清器件端口和连线"> <img src="docs/overview.png" width="40%" alt="远处看，大量器件聚成一整片">

*两张开发时的独立截图。左图可以沿着细线找到紫色的线性器件、橙色的乘法器和绿色的加法器。右图拉远看，成千上万个器件聚成了一整片。*

### 亲眼看一次复制

打开 [实验回放.html](output/实验回放.html)，点击 GitHub 的 **Download raw file** 下载文件，再用浏览器打开。只需这一个文件，可以断网观看。

1. 选 **结构复制 → 亲本**。第 6 拍，数一数“工”字里的八个点和七条线。点上的正负号代表两种信号相位。
2. 点 **子代**。第 10 拍，上下两份的相对位置、正负号和连线都和原来一样。点开器件查看编号，会发现原来的八个器件已经全部消失。
3. 点 **隔离一个子代 → 下一周期**。单独留下来的那一份又变成了两份。

![桌面版的第 10 拍，两个副本上下分开。离线回放隐藏了右下角的重算区。](docs/replication.png)

### 我们观察到了什么

| 问题 | 观察结果 | 条件与局限 |
|---|---|---|
| 随机开局有多大机会出现复制？ | 4,096 个新开局中，64 个出现了[七线结构](experiments/results/additional-holdout.csv)。换一组参数，八格环能分成四份。两个案例合计六个子代，逐个隔离后都能再复制。 | 副本相遇时可能互相抵消。另一项实验里的 256 种八位编码由人工输入。 |
| 器件能提前应对过载吗？ | 周期性降低端口能承受的负载后，器件会在下一次降阈前调低输出。[256 个配对开局](experiments/results/main.csv)中，第七轮冲击持续五拍，周期组平均损毁率为 7.85%，乱序训练组为 9.08%，训练后清零权重组为 18.45%。 | 分母是测试前仍存活的端口。周期组此前已损失 47.97% 的初始端口。[无补给长期实验](experiments/results/lifetime.csv)的 512 局最终全部灭绝。 |
| 图样能移动或恢复吗？ | 一种图样在 20 拍内移动了两格，器件留在原格。另一种图样被拿掉一个器件后，过了两拍又与未受损的那一组完全重合。 | 能否恢复取决于在哪一拍动手。[同时删除三个器件](experiments/results/recovery-interventions.csv)的 738 次测试均未恢复。 |
| 提前降载能保护复制吗？ | 在[七线输入的 2,048 对试验](experiments/results/joint.csv)中，保留学习有 81 局每一帧都与无损参照一致，清零权重后有 50 局。 | 这里追踪的是已有器件上的信号图样，输入经过挑选。换成快行图样，两组都没有完整通过的案例。 |

[早期实验](历史实验记录.md)还发现，高危端口先被淘汰，也能让后续损毁率下降。为分清这和学习的作用，我们让同一批存活端口接受同一次冲击，分别保留和清零学到的权重，再比较损失。

这些结果只适用于各自的实验条件。它们没有证明默认世界会自发出现上述全部行为，也没有证明出现了生命、开放式进化或无限繁殖。

### 运行桌面版

项目已暂停开发，但你可以继续。想换随机种子、删除器件或翻转相位，可以启动桌面版，打开 **世界概览 → 涌现实验 · 降阈与自复制**。关闭实验后会恢复主世界。

<details>
<summary>查看桌面全景截图，颜色表示连通的器件组</summary>

![主世界的连接结构视图，右侧显示器件数、连接数和信号变化](docs/world.png)

</details>

**依赖风险提示**　为保留复现环境，项目锁定了 Electron 35.7.5。`npm audit` 对 Electron 和 extract-zip 报告了高危问题。桌面版向渲染进程开放了 Node.js，并关闭了上下文隔离，请只运行可信的本地项目文件。只看结果可直接使用离线回放，无需 Electron。

已验证环境为 Windows x64、Node.js 24 和 MinGW-w64 GCC 9.3。默认使用 Vivado 2023.2 自带的编译器。若安装在其他位置，请先把 `$env:CXX` 设为 `g++.exe` 的完整路径。首次安装可能需要单独联网下载 Electron 运行时。原生扩展针对本机 CPU 编译。

```powershell
npm.cmd ci
npm.cmd run build:core
npm.cmd test
npm.cmd run test:ui
npm.cmd start
```

### 复核与深入阅读

- [复核手册](experiments/README.md)列出了批量复跑步骤和[Python 依赖](requirements.txt)。完整复跑会覆盖数据、图表和[校验清单](experiments/results/sha256.txt)，请在副本中运行。
- [实验方案与变更](experiments/protocol.md)区分了事前判据和追加检验。[历史实验记录](历史实验记录.md)保留了早期尝试和未能验证的解释。
- [技术参考](docs/reference.zh.md)介绍项目结构、默认世界规则、性能实测和快捷键。可用 `node core/bench.mjs` 在本机运行基准测试。
