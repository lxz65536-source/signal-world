# 信号世界技术参考

[返回项目介绍](../README.md#中文) · [实验复核手册](../experiments/README.md)

## 项目结构

```text
signal-world/
├── docs/                      # 界面截图和技术参考
├── requirements.txt           # Python 直接依赖
├── core/                      # C++17 多线程仿真内核 + Node-API 绑定
│   ├── engine.hpp / engine.cpp  # 网格、四方向物理、空间场、频谱、三稳态锁存、噪声与快照打包
│   ├── predictive.hpp / predictive.cpp  # 固定阵列、局部信号预测和联合载波
│   ├── phase.hpp / phase.cpp    # 单载波局部场和四向可逆装配
│   ├── addon.cpp                # 零导入库 Node-API 绑定（兼容 Node.js 与 Electron）
│   ├── build.mjs                # MinGW-w64 一键编译脚本
│   ├── core.test.mjs / lab.test.mjs # 自动化测试
│   ├── bench.mjs                # 5 万 / 10 万台性能基准
│   └── build/signal_core.node   # 编译生成的原生扩展
├── desktop/                   # Electron + JS + WebGL 2 前端
│   ├── main.cjs                 # Electron 主进程
│   ├── launch.cjs               # 运行时启动与 Windows 目录兼容处理
│   ├── lab-model.cjs / lab-worker.cjs # 使用原生内核的实验重算
│   ├── index.html               # 桌面端入口
│   ├── sim-worker.cjs           # 后台仿真 Worker（直调 signal_core.node）
│   ├── batch-worker.cjs         # 并行对照实验 Worker（多进程/多线程并发种子）
│   ├── mirror.mjs               # 渲染端轻量快照镜像
│   ├── overview.mjs / view.mjs  # WebGL 2 全景渲染与 Canvas 精细绘制
│   ├── layers.mjs / ui.mjs      # 10 种观测视图、检查器、回放与交互控制
│   └── batch.mjs / settings.mjs / style.css / batch.css
├── experiments/                # 对照实验、结果、图表和回放
├── output/                     # 单文件回放与打印版 PDF
├── 实验总结.md
├── package.json
└── 历史实验记录.md             # 已移除历史实验分支的精华结果归档
```

## 默认世界的规则

- **四方向离散运动**：机身方向为右、下、左、上，单步最多移动一个邻格，目标被占用就停下，不能对角穿越；转向一次顺时针 90°。线性器件 2 端口、叠加与乘积 3 端口（间隔 120°）、锁存器 4 端口（间隔 90°），均为无极性圆端口。
- **信号驱动与学习**：端口本轮 MAV 进度在 `[0.05, 0.20]` 内时，低频驱动前进、高频驱动顺时针转向；普通器件根据连线预测均值误差按局部归一化梯度下降同步更新系数。
- **连线、牵引与静默反冲**：近端优先接线，吸引区内未接端口与过长连线产生格点牵引（连续 8 拍尝试移动一格）；静默超时断开后累积反冲额度并进入重连冷却。
- **接线噪声激发与读出阈值**：仅当新接线两端均为空谱时注入一次随机相位微小扰动（1～12 Hz，默认幅度 0.0001）；读出阈值 0.0008，弱谱可传播放大但不计 MAV、不触发运动、不重置静默计时。
- **三稳态锁存器**：四端口各自读取其余三端上一拍的复频谱均值并由内部记忆 `m ∈ [-1, 1]` 调制相位与幅度；出生为空，由 13、14 Hz 召唤且在同端口同批候选中优先于 1～12 Hz。

## 历史性能实测（AMD Ryzen 7 8845H，8 线程）

在相同种子 176 成长拼接的压力初态下（含 `step` 推演 + 14 uint32/台二进制快照 `pack`）：

| 规模 | 单步推演 `step` | 快照打包 `pack` | 合计耗时 | 等效帧率 |
|---:|---:|---:|---:|---:|
| ~55,000 台 | ~63 ms | ~7 ms | ~70 ms | **~14.3 FPS** |
| ~111,000 台 | ~128 ms | ~13 ms | ~141 ms | **~7.1 FPS** |

## 常用快捷键

- `空格`：运行 / 暂停　·　`→`：单步推进　·　`F`：全景聚焦
- `1`～`9`：切换观测视图（`6` 连接结构，`9` 空间信号场）　·　`0`：锁存记忆视图
- `V`：选择与移动　·　`H`：平移画布　·　滚轮缩放
