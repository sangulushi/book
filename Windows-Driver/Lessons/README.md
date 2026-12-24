# Windows 驱动开发系统教材

**版本 v1.1 · 2026-12-24**｜16 周 · 48 节 · 16 个实验｜推荐每周 8–10 小时。

本教材从 C/C++ 开发者的视角讲解 Windows 内核 I/O，最终面向“边下载边启动 Windows”的研发方向。不是只有课程标题：每周包括三节原理及 API 讲解、示例、实践步骤、调试、错误/边界检查、自测与验收。建议从第 1 周顺序完成。

- [原始学习路线](../Windows-Driver-Learning-Roadmap.md)（保留）
- [配套实验源码与环境说明](../Labs/README.md)
- [原有 WinDbg 双虚拟机调试教程](../WinDbg/同一台电脑双虚拟机调试配置.md)

## 正式课程目录

| 周次 | 主题（点击进入正文） | 实验 | 提供形式 |
|---|---|---|---|
| 01 | [Windows 内核与驱动模型](Week-01.md) | HelloDriver，加载、入口、卸载 | 理论+教学源码 |
| 02 | [设备对象与生命周期](Week-02.md) | ControlDevice，CREATE/CLEANUP/CLOSE | 理论+教学源码 |
| 03 | [应用和驱动通信](Week-03.md) | IoctlEcho，输入输出验证 | 理论+教学源码 |
| 04 | [IRP 和读写](Week-04.md) | MemoryDevice，RAM 模拟读写 | 理论+教学源码 |
| 05 | [设备栈与转发](Week-05.md) | TwoLayerLab，Toaster 过滤样例 | 官方样例指导+代码片段 |
| 06 | [异步与取消](Week-06.md) | AsyncRead，取消安全队列 | 官方样例指导+客户端 |
| 07 | [内核内存管理](Week-07.md) | BufferLab，Pool、MDL、失败清理 | 增量代码+作业 |
| 08 | [IRQL 与并发](Week-08.md) | ConcurrentQueue，压力测试 | 增量设计+测试客户端 |
| 09 | [PnP、电源、KMDF](Week-09.md) | KmdfEcho，框架设备与 IOCTL | 教学源码，需配套 INF |
| 10 | [WinDbg 调试与验证](Week-10.md) | DebugAndVerify，故障定位 | 操作教程 |
| 11 | [磁盘、GPT、FAT32](Week-11.md) | DiskInspect，只读 GPT 解析 | Python 解析示例 |
| 12 | [存储栈](Week-12.md) | StorageTrace，独立磁盘观察 | 操作教程+条件性过滤实验 |
| 13 | [块映射与本地缓存](Week-13.md) | LocalBlockStore，随机跨块读取 | 可运行 Python |
| 14 | [网络块读取](Week-14.md) | RemoteBlockStore，回环 TCP | 可运行 Python |
| 15 | [按需块设备](Week-15.md) | OnDemandDevice，缓存与 broker 设计 | 可运行用户态原型+内核整合作业 |
| 16 | [UEFI 与启动](Week-16.md) | BootFeasibility，启动依赖与评审 | 验证报告与下一阶段设计 |

## 学习使用方法
1. 先读该周三节，画出对象、请求拥有者和调用流程；每个 DDI 查适用的操作系统版本和 IRQL。
2. 独立新建 VS/WDK 项目，逐个实验，关闭上周驱动的句柄并正常卸载再替换同名版本。WDM 入门配有基础 .c/.cpp；KMDF/PNP 需要目标 OS 匹配的 INF、项目及签名。官方样例按对应版本的说明安装。
3. 实验都在有快照的隔离 VM 运行。尤其 Verifier、内核加载、磁盘操作仅在测试环境；不替换系统 EFI 文件，不改生产启动盘和真实用户设备。不把测试签名策略应用于日常系统。
4. 记录自己实际的运行输出、断点、状态与资源清理，不把教材的“预期”当成实测。补做自测后进入下一周。

## 学习验收（可打勾）
- [ ] W01：HelloDriver，加载、入口、卸载
- [ ] W02：ControlDevice，CREATE/CLEANUP/CLOSE
- [ ] W03：IoctlEcho，输入输出验证
- [ ] W04：MemoryDevice，RAM 模拟读写
- [ ] W05：TwoLayerLab，Toaster 过滤样例
- [ ] W06：AsyncRead，取消安全队列
- [ ] W07：BufferLab，Pool、MDL、失败清理
- [ ] W08：ConcurrentQueue，压力测试
- [ ] W09：KmdfEcho，框架设备与 IOCTL
- [ ] W10：DebugAndVerify，故障定位
- [ ] W11：DiskInspect，只读 GPT 解析
- [ ] W12：StorageTrace，独立磁盘观察
- [ ] W13：LocalBlockStore，随机跨块读取
- [ ] W14：RemoteBlockStore，回环 TCP
- [ ] W15：OnDemandDevice，缓存与 broker 设计
- [ ] W16：BootFeasibility，启动依赖与评审

### 四个里程碑
- W03：完成 EXE → SYS → IRP → 返回结果；会检查长度、权限与错误。
- W06：理解上下层转发、完成、异步、取消与请求责任。
- W12：独立用 WinDbg 分析设备栈及磁盘 I/O，掌握内存、IRQL、同步和 PnP 的基本约束。
- W16：展示非启动的网络块读取原型，提交启动依赖与可行性报告，决定真实引导项目的下一步。

## 验证范围与限制
本仓库的教学 WDM/KMDF C/C++ 源码经过文本/逻辑审阅，**尚未在 Windows + WDK 实际编译、签名或 VM 加载测试**。部分高级章节以官方样例和引导性设计作业为准，尤其双层转发、取消、电源、存储过滤和驱动/broker 整合不提供未经证实的完整可直接安装驱动包。第 13–15 周的独立 Python 实验已经在本次编写环境运行基础测试及本机 TCP 检验；不代表 Windows 内核或真实启动盘已经验证。详见 [实验说明](../Labs/README.md)。
