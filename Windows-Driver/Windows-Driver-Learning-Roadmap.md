# Windows 驱动开发系统课程：从零入门到按需下载启动

> 学习路线 v1.0｜2026-12-23  
> 适合已有 C/C++、Windows 应用开发、网络通信及 UEFI 基础，但尚未建立 Windows 内核 I/O 整体知识体系的开发者。  
> 最终方向：理解并验证“系统镜像尚未全部下载时，通过按需获取磁盘数据继续运行 Windows”的技术可行性。

**2026-12-24 更新：** [进入 16 周完整课程正文](Lessons/README.md) · [配套实验及源码](Labs/README.md)。本页原课程规划保留；详细教材已经独立编写，以课程目录为准。

## 目录

- [1. 学习目标与路线](#1-学习目标与路线)
- [2. 实验环境与安全约束](#2-实验环境与安全约束)
- [3. 必须建立的整体知识框架](#3-必须建立的整体知识框架)
- [4. 十六周课程安排](#4-十六周课程安排)
- [5. 综合项目设计](#5-综合项目设计)
- [6. 学习进度与验收](#6-学习进度与验收)
- [7. 官方资料与源码](#7-官方资料与源码)

## 1. 学习目标与路线

建议 16 周，每周 8–10 小时，共约 128–160 小时；48 节课、16 个配套实验。这个周期用于掌握基础并完成验证型原型，不是生产级启动盘驱动的交付承诺。每周安排三节理论与源码课，加一个可验证的编码/调试实验。如果前一阶段不能独立解释和调试，不急于进入下一阶段。

| 阶段 | 周次 | 内容 | 阶段成果 |
|---|---:|---|---|
| A 内核入门 | 1–3 | 执行环境、驱动生命周期、应用与驱动通信 | HelloDriver + IOCTL 客户端 |
| B Windows I/O 核心 | 4–6 | IRP、设备栈、异步请求、完成和取消 | 自己的双层转发实验 |
| C 内核工程与调试 | 7–10 | 内存、IRQL、同步、PnP、KMDF、WinDbg | 可稳定卸载并通过基础压力测试的驱动 |
| D 存储系统 | 11–13 | 磁盘结构、存储栈、块映射、只读过滤 | 非系统测试盘 I/O 观察与本地块读取模拟 |
| E 目标项目 | 14–16 | 网络块读取、缓存、一致性、启动衔接 | 非启动盘按需读取原型 + 启动可行性评审 |

**学习优先级：IRP 与回调机制 > 内存/IRQL/同步 > 驱动栈及生命周期 > 存储 I/O > 网络与启动。**

初期用简洁的 WDM 风格代码观察原理，再学习 KMDF 如何管理设备、队列、对象生命周期。新项目选择驱动模型时应优先考虑适合设备类型的受支持框架，不能把练习用的传统非 PnP 驱动作为所有驱动的生产模板。

## 2. 实验环境与安全约束

- 开发机：Windows 11 或受支持的 Windows 开发环境，Visual Studio + 与之匹配的 WDK/SDK。已有 VS2019 工具链可继续做兼容实验，但应按目标 OS 核对 WDK、SDK、KMDF 版本及每个 DDI 的最低支持版本；不要直接套用最新版示例编译面向 Windows 7 的驱动。
- 调试机与被调试机：VMware 双虚拟机；建议主要在可恢复的 Windows 10/11 测试虚拟机完成实验，Windows 7 作为隔离的历史兼容性分支。旧系统不要暴露于不可信网络。
- 调试工具：WinDbg、PDB、DebugView（辅助观察）、设备管理器、事件日志、Driver Verifier。
- 准备独立测试虚拟磁盘（例如 60 GiB，容量可按需要调整），绝不使用宿主机磁盘或当前系统启动盘进行初学实验。确认磁盘编号、容量与标识，先做只读查询，快照和备份后再进行实验性写入。
- 驱动测试签名、启动配置修改及 Verifier 仅用于隔离实验环境；保持日常系统安全设置。验证前保留快照，记录恢复方式；Verifier 只针对自己的测试驱动，必要时通过安全模式或恢复路径关闭。
- Git 仓库只提交通用学习代码、脱敏日志、文档与测试报告；不要上传真实磁盘镜像、私有服务地址、凭据、产品源代码、完整内存转储或签名私钥。

已有教程（本仓库）：
- [同一台电脑双虚拟机调试配置](WinDbg/同一台电脑双虚拟机调试配置.md)
- [跨物理电脑虚拟机调试配置](WinDbg/跨物理电脑虚拟机调试配置.md)
- [实体电脑内核驱动调试配置](WinDbg/实体电脑内核驱动调试配置.md)

对 Win7 的调试传输方式单独做兼容性确认，不假设较新 Windows 的 KDNET 配置对 Win7 同样适用。

## 3. 必须建立的整体知识框架

### 3.1 谁调用驱动？

驱动没有普通控制台程序那样的 main 循环。操作系统加载驱动后调用 DriverEntry；驱动注册分发函数、设备对象或框架回调。后续请求、设备事件、定时器等触发相应回调。以 WDM 设备 I/O 为例：

```mermaid
flowchart TD
    A["应用程序：CreateFile / ReadFile / DeviceIoControl"] --> B["Windows I/O 管理器"]
    B --> C["上层设备对象的分发函数"]
    C -->|"IoCallDriver：继续处理"| D["下层设备对象的分发函数"]
    C -->|"本层已处理"| E["完成请求"]
    D -->|"完成 IRP"| E
    E --> F["完成例程 / I/O 管理器"]
    F --> G["应用获得结果、错误或异步完成通知"]
```

此图是典型 IRP 路径，而不是每一次 Windows I/O 的固定调用链；例如文件系统缓存可能直接满足读取。

### 3.2 六个核心对象与概念

| 名称 | 含义 | 必须理解的问题 |
|---|---|---|
| DRIVER_OBJECT | 已加载驱动的对象 | 分发函数、卸载回调为什么挂在这个对象上？ |
| DEVICE_OBJECT | 某个设备实例或驱动创建的逻辑设备 | 一个驱动为什么可以拥有多个设备对象？ |
| IRP | I/O 请求包 | 请求内容、状态、缓冲区、完成与取消如何传递？ |
| IO_STACK_LOCATION | 某一层驱动的请求参数 | 为什么同一个 IRP 会有多层参数位置？ |
| PDO / FDO / Filter DO | 总线枚举设备、功能设备对象、过滤设备对象 | 它们如何组成某个设备的设备栈？ |
| IRQL | 当前处理器的中断请求优先级 | 为什么某些代码不能等待、访问分页内存或执行阻塞网络操作？ |

**上层、下层不是某个 .sys 永久固定的身份，而是针对具体设备栈和请求路径的相对位置。** PnP 总线驱动通常为其枚举出的子设备创建 PDO，功能驱动在 AddDevice 等流程中建立 FDO 并接入设备栈；过滤驱动根据配置参与请求。并非每个驱动都必须有 FDO/PDO，独立软件驱动也可以提供控制设备。

### 3.3 关键函数闭环

| 功能 | WDM 中常见接口 |
|---|---|
| 初始化 | DriverEntry、IoCreateDevice、DriverUnload |
| 用户访问 | IoCreateSymbolicLink（教学控制设备）；PnP 设备优先学习 IoRegisterDeviceInterface |
| 接收请求 | MajorFunction、IoGetCurrentIrpStackLocation |
| 向下转发 | IoSkipCurrentIrpStackLocation、IoCopyCurrentIrpStackLocationToNext、IoCallDriver |
| 完成请求 | IoSetCompletionRoutine / IoSetCompletionRoutineEx、IoCompleteRequest |
| 异步与取消 | IoMarkIrpPending、STATUS_PENDING、IoCsqXxx |
| 生命周期 | AddDevice、IRP_MJ_PNP、remove lock、引用计数、清理与卸载 |
| 调试 | DbgPrintEx、KdPrintEx、WinDbg、Driver Verifier |

重点：转发不是完成。IRP 一旦完成，不能继续使用它；转发给下层之后也不能假定它还有效。是否同步完成、是否持有请求、谁负责最终完成，要在每条路径中明确。

## 4. 十六周课程安排

### 第 1 周：Windows 内核与驱动模型（01–03）

- 01｜Ring 0 / Ring 3：用户地址空间与内核地址空间、系统调用、进程和线程；理解为什么普通 EXE 崩溃与内核驱动崩溃的影响不同。
- 02｜驱动是什么：WDM、KMDF、UMDF、软件驱动、功能驱动、过滤驱动、总线驱动，以及框架与类别的区别。
- 03｜Windows 驱动的入口：.sys、PE、DriverEntry、NTSTATUS、DRIVER_OBJECT、PUNICODE_STRING，加载器为何传入两个参数。

实验 L01【HelloDriver】：创建最小非 PnP 教学驱动，DriverEntry/DriverUnload 分别打印日志；在测试 VM 中编译、加载、停止、卸载。
- 操作：记录产物 .sys/.pdb；用 WinDbg 观察模块加载、入口与卸载回调；在测试环境中检查服务配置。
- 验收：日志顺序正确，能够解释 .sys 文件复制、服务注册与真正加载的区别；使用快照恢复环境。
- 读物：[Introduction to WDM](https://learn.microsoft.com/windows-hardware/drivers/kernel/introduction-to-wdm)、[Choose a driver model](https://learn.microsoft.com/windows-hardware/drivers/gettingstarted/choosing-a-driver-model)。

### 第 2 周：设备对象与驱动生命周期（04–06）

- 04｜DriverObject、DeviceObject、DeviceExtension；用结构图说明一个驱动管理多个设备的场景。
- 05｜创建设备对象、设备命名、符号链接与设备接口；理解访问权限，不向任意进程开放高权限操作。
- 06｜分发函数：IRP_MJ_CREATE、IRP_MJ_CLEANUP、IRP_MJ_CLOSE；清理句柄相关资源与设备卸载的区别；初始化失败时逆序清理。

实验 L02【ControlDevice】：在 L01 上增加一个控制设备和受限访问的用户接口；写 C++ 客户端，执行 CreateFile 与 CloseHandle。
- 验收：正确观察 CREATE 与 CLEANUP/CLOSE；设备不存在时客户端返回明确错误；重复打开关闭和卸载不会泄漏设备或符号链接。

### 第 3 周：应用程序与驱动通信（07–09）

- 07｜DeviceIoControl 与 IRP_MJ_DEVICE_CONTROL；CTL_CODE、DeviceType、Function、Access、Method 的意义。
- 08｜四种 IOCTL 传输方式：METHOD_BUFFERED、METHOD_IN_DIRECT、METHOD_OUT_DIRECT、METHOD_NEITHER；系统缓冲区、MDL、用户指针及适用场景。初学只实现 BUFFERED。
- 09｜NTSTATUS、IoStatus.Status、IoStatus.Information、IoCompleteRequest；输入输出长度校验、协议结构体对齐、固定宽度类型及版本字段。

实验 L03【IoctlEcho】：C++ 客户端向驱动发送两个整数，驱动返回计算结果，同时提供查询版本号的 IOCTL。
- 验收：正常、长度不足、未知 IOCTL、空缓冲、重复调用均有可预测结果；不信任应用传来的指针或长度，不泄漏内核数据。
- 扩展：记录 ReadFile / WriteFile 与设备设置的缓冲模式之间的关系；不要假定 IOCTL 的四种方法直接控制所有读写 IRP。

### 第 4 周：IRP 深入（10–12）

- 10｜IRP 的构成：MajorFunction、MinorFunction、IoStatus、AssociatedIrp、MdlAddress、RequestorMode。
- 11｜IO_STACK_LOCATION：当前层、下层、Parameters 联合体及 IoGetCurrentIrpStackLocation；理解参数随主功能码变化。
- 12｜IRP_MJ_READ、WRITE、DEVICE_CONTROL、PNP、POWER、FLUSH_BUFFERS 的语义与触发条件；区分系统调用、IRP 与设备协议。

实验 L04【MemoryDevice】：实现有界的内存测试设备读写（例如 64 KiB），不用真实磁盘。读取指定偏移及长度，验证边界，记录请求类型与状态。
- 验收：读写结果一致；零长度、越界和并发访问行为有明确定义；使用 WinDbg 的 !irp 和源码断点查看请求参数。

### 第 5 周：上层驱动、下层驱动与转发（13–15）

- 13｜设备树与设备栈：PnP 管理器、PDO、FDO、Filter DO、类驱动及总线驱动；区分驱动对象和设备对象。
- 14｜IoCallDriver、IoSkipCurrentIrpStackLocation、IoCopyCurrentIrpStackLocationToNext；何时透传，何时需要独立的下一层参数。
- 15｜完成例程：IoSetCompletionRoutine / IoSetCompletionRoutineEx，观察成功、失败、取消与挂起后的返回；请求向下传递，完成处理通常向上展开。

实验 L05【TwoLayerLab】：基于受控教学设备构建一个上层透传示例，不接入系统盘或真实硬件栈。分别实现不设完成例程的透传和设置完成例程的观察路径。
- 验收：用 !devstack 对照两层关系；用断点观察上层 → 下层 → 完成回调；解释为何转发后不应随意访问 IRP，以及为何不能重复完成。
- 阅读：[Passing IRPs down the driver stack](https://learn.microsoft.com/windows-hardware/drivers/kernel/passing-irps-down-the-driver-stack)、[IoCopyCurrentIrpStackLocationToNext](https://learn.microsoft.com/windows-hardware/drivers/ddi/wdm/nf-wdm-iocopycurrentirpstacklocationtonext)。

### 第 6 周：异步 I/O、请求队列与取消（16–18）

- 16｜同步与异步请求：STATUS_PENDING、IoMarkIrpPending、应用重叠 I/O 与完成事件；不能把 IoCallDriver 的返回值简单等同于最终结果。
- 17｜请求排队：工作线程、工作项、事件、取消安全队列（IoCsq）与框架队列；确定请求所有者。
- 18｜取消、超时、竞态：CancelIoEx（用户态）、取消与完成的竞争、卸载前停止接收请求和排空队列。

实验 L06【AsyncRead】：模拟耗时读取，入队后异步处理；支持主动取消、失败及超时路径。
- 验收：正常完成、取消、超时、重复请求与停止驱动五类情景；每个请求最终只完成一次；未完成请求和队列资源可控。
- 阅读：[Cancel-safe IRP queues](https://learn.microsoft.com/windows-hardware/drivers/kernel/cancel-safe-irp-queues)。

### 第 7 周：内核内存管理（19–21）

- 19｜内核虚拟地址、物理内存、分页内存与非分页内存；用户缓冲区为何不能长期直接使用。
- 20｜池分配与释放、Pool Tag、对象所有权、溢出检查、初始化和清理；现代系统与 Win7 可用分配 API 的差异。
- 21｜MDL、锁定页、映射与释放步骤；明确由哪一层负责缓冲区，避免二次释放和越界；学习直接 I/O 的机制。

实验 L07【BufferLab】：给测试驱动加入有界缓冲区和分配失败路径；使用池标签追踪资源，循环创建、读取、关闭。
- 验收：每一种成功/失败路径都能配对释放；检测偏移加长度的溢出；退出时无已知遗留分配。

### 第 8 周：IRQL、线程与同步（22–24）

- 22｜PASSIVE_LEVEL、APC_LEVEL、DISPATCH_LEVEL、高级中断级别；阅读每个 DDI 的 IRQL 限制。
- 23｜系统线程、Work Item、DPC、ISR 的分工；区分当前进程上下文与任意线程上下文。
- 24｜自旋锁、互斥量、事件、原子操作、锁顺序；可等待和不可等待场景；严禁持有自旋锁进行阻塞 I/O。

实验 L08【ConcurrentQueue】：扩展 L06，模拟多客户端请求、有限并发、取消和退出；将可能阻塞的工作放到合适的 PASSIVE_LEVEL 执行上下文。
- 验收：压力测试至少 1000 次合成请求；无已知死锁、重复完成或卸载竞争；记录队列长度、完成数与请求耗时。
- 注意：IRQL 不是普通线程优先级，也不是禁用并发的全局锁。

### 第 9 周：PnP、电源与 KMDF（25–27）

- 25｜AddDevice、启动、停止、移除、意外拔出、设备资源分配；典型 PnP 设备的对象关系。
- 26｜电源状态、挂起恢复、I/O 停止与移除锁；设备消失时如何管理未完成请求。
- 27｜KMDF：WdfDriverCreate、EvtDriverDeviceAdd、WDFDEVICE、WDFQUEUE、WDFREQUEST、EvtIoDeviceControl；比较框架负责的工作与驱动自己的责任。

实验 L09【KmdfEcho】：参考官方 KMDF 示例，把 L03 的功能迁移到框架驱动中，以受支持的软件设备示例测试启动与移除。
- 验收：对比 WDM 与 KMDF 的入口、回调、队列和完成；重复设备移除/重新安装能够正常工作，记录框架自动清理与手动清理边界。
- 阅读：[Write a Hello World Windows driver (kernel mode)](https://learn.microsoft.com/windows-hardware/drivers/gettingstarted/writing-your-first-driver)。

### 第 10 周：WinDbg、崩溃分析与测试（28–30）

- 28｜符号与源码：.symfix、.sympath、.reload、lm、lmvm、x、bp、bu、bl、g、k；区分模块名、符号名、源码文件和 PDB。
- 29｜驱动对象与状态：!drvobj、!devobj、!devstack、!irp、!thread、!irql；!analyze -v、BugCheck 参数、调用堆栈与故障上下文。
- 30｜Driver Verifier、检查构建警告、静态分析、压力测试、一致的日志字段；理解 WPP/ETW 的工程用途。

实验 L10【DebugAndVerify】：对之前的自有实验驱动启用合适的 Verifier 检查；记录错误报告，定位并修正一个自行构造的代码缺陷（只在可回滚 VM 里）。
- 验收：能够解释出问题的函数、有效调用栈及修复前后证据；知道如何恢复 VM 和禁用 Verifier；保留脱敏测试报告而非完整转储。
- 阅读：[Driver Verifier](https://learn.microsoft.com/windows-hardware/drivers/devtest/driver-verifier)。

### 第 11 周：磁盘、分区与文件系统（31–33）

- 31｜Sector、LBA、Block、Cluster：磁盘逻辑/物理扇区、字节偏移、对齐、分块大小；明确 512e 与 4Kn 不能按同一种物理扇区假设处理。
- 32｜GPT、ESP、MSR、Windows 系统卷、NTFS、FAT32；区分分区表、卷和文件系统元数据，以及逻辑卷到磁盘的映射。
- 33｜镜像与位图：全盘/已用块镜像；DiskBitmap、OsMap、DiskData 等属于镜像实现自定义格式（不等同于 Windows 标准结构）；一致性快照、映射边界和最小磁盘容量条件。

实验 L11【DiskInspect】：在独立测试盘或普通镜像文件上进行只读分析，编写 C++ 工具查询磁盘布局、容量、逻辑扇区大小并解析 GPT/FAT32 示例。
- 验收：正确区分 LBA 与字节偏移；检查 GPT 主/备份结构和边界；能用示例计算 32 KiB 分块与偏移，且不会把位图已使用块总数直接当作可恢复的最小整盘大小。

### 第 12 周：Windows 存储驱动架构（34–36）

- 34｜存储 I/O 路径：文件系统、卷管理、磁盘类驱动、存储端口及 miniport、硬件；不同请求层次看到的地址与数据不同。
- 35｜存储过滤驱动、文件系统 minifilter、虚拟块设备：分别解决哪一类问题，哪一层能够提供一致的块设备视图；Storport/SRB 作为进阶阅读而非第一阶段开发目标。
- 36｜磁盘 I/O 语义：Read/Write、缓存、Flush、I/O 对齐、容量查询、设备控制请求、错误与媒体状态。

实验 L12【StorageTrace】：先使用 WinDbg 查看独立测试磁盘设备栈，再在隔离 VM 使用合适的教学过滤示例对明确限定的测试设备记录只读观察信息（不修改数据）。
- 验收：能够通过日志区分读取、写入和控制请求；了解请求偏移所在层的语义；过滤不改变原有的数据和请求结果，移除后设备正常。
- 阅读：[Windows Storage Driver Architecture](https://learn.microsoft.com/windows-hardware/drivers/storage/storage-driver-architecture)、[Storage Filter Drivers](https://learn.microsoft.com/windows-hardware/drivers/storage/storage-filter-drivers)、[Filter Manager Concepts](https://learn.microsoft.com/windows-hardware/drivers/ifs/filter-manager-concepts)。

### 第 13 周：镜像格式、块映射与本地缓存（37–39）

- 37｜块表设计：镜像 ID / 版本、总容量、块大小、块索引、有效长度、数据位置、校验值；定义已存在、未获取、正在获取、失败等状态。
- 38｜读取范围拆分与合并：一个 IRP 可能跨多个块；处理尾块、并发同块请求、缺失与明确零块的不同含义。
- 39｜本地缓存及可写视图：只读基础镜像 + 独立写入覆盖层（overlay）；缓存更新、持久化次序、写入优先于基础镜像、flush 语义、断电恢复与校验。

实验 L13【LocalBlockStore】：先在用户态用普通文件实现读块服务和映射表模拟，客户端按任意合法字节范围读取；基础镜像不可修改。
- 验收：跨块读取、乱序获取、重复请求、尾块、未知块、损坏块均有测试；对全部读取结果与基准镜像按字节比较；明确「缺失」绝不能自动返回零。
- 计算示例：逻辑扇区 512 字节、镜像块 32 KiB 时，1 块覆盖 64 个逻辑扇区。对于对齐的 LBA，byteOffset = LBA × 512，blockIndex = byteOffset / 32768，inBlockOffset = byteOffset % 32768。实际实现必须查询设备逻辑扇区大小，并用足够宽的整数检查乘法和加法。

### 第 14 周：网络数据块与延迟（40–42）

- 40｜TCP/UDP、连接状态、重试、超时、TCP 流分帧；按镜像版本、块索引、长度、请求 ID 返回数据，校验完整性并认证来源。
- 41｜按需下载与后台预取：合并同块请求、优先级、限流、重连、背压、缓存命中率、尾延迟。
- 42｜用户态 Winsock 服务与内核网络模型（WSK、NDIS）：WSK 是内核网络 I/O 接口，NDIS 属于网络驱动体系；不是所有驱动都应自己实现内核网络。先验证用户态链路。

实验 L14【RemoteBlockStore】：将 L13 的本地镜像读取端替换为隔离局域网的用户态块服务器，模拟延迟、丢失连接、损坏数据、乱序请求。
- 验收：先校验数据再标记有效；异常时明确返回错误或在总超时内重试；并发同块不重复下载；记录请求量、命中率、P50/P95 耗时和错误数。
- 阅读：[Introduction to Winsock Kernel](https://learn.microsoft.com/windows-hardware/drivers/network/winsock-kernel4)。

### 第 15 周：按需块设备原型（43–45）

- 43｜选择受支持的测试设备架构：先让 Windows 访问非启动、只读的虚拟块数据；若要做真正磁盘设备，需要实现该存储接口要求的容量、查询、错误和其他请求语义，不能仅处理 IRP_MJ_READ。
- 44｜Cache Hit/Cache Miss 状态机：已缓存立即完成；未获取请求进入有限队列，按需获取，由合适的异步上下文完成；处理合并、取消、超时、关闭及错误。
- 45｜I/O 依赖检查：服务端、用户态取块服务、网络协议栈、本地缓存文件、内存分配与目标设备之间的循环依赖；禁止在目标盘 I/O 路径里再次无保护读取同一目标盘。

实验 L15【OnDemandDevice】：复用 L04/L06，先让非启动教学设备对应用呈现真实数据读取行为，连接 L14 的用户态组件。在具备适合的官方设备模型和接口时，再单独验证隔离的只读虚拟盘适配层。
- 验收：随机读结果与原始镜像完全一致；断网、取消、超时、进程退出及 Windows 关闭时没有无限挂起；不依赖真实启动盘。
- 边界：通过自定义 IOCTL/ReadFile 读到数据，仅证明按需块读取链路成立；它不等于 Windows 已能将此设备挂载为系统卷或从它启动。

### 第 16 周：UEFI 到 Windows 内核的交接与毕业评审（46–48）

- 46｜UEFI 启动：固件、ESP、Windows Boot Manager、BCD、winload.efi、内核和启动关键驱动；了解常见 UEFI PXE 启动路径。UEFI Boot Services 在 ExitBootServices 后不能继续被 Windows 当作普通磁盘/网络服务使用。
- 47｜启动阶段的依赖：boot-start 驱动、网络是否可用、启动所需本地数据、系统卷可达性、驱动签名及受支持的部署模型；分析为什么只把普通驱动改成 Boot Start，或依赖尚未启动的用户态服务，并不能保证按需启动。
- 48｜架构决策：比较完整网络块设备（如适当环境下的 iSCSI 启动方案）、本地预置启动关键数据并按需读取其余块、普通非启动盘流式镜像三者。验证兼容性、失败恢复及复杂度；选择下一阶段路线。

实验 L16【BootFeasibility】：在有快照的隔离 UEFI 虚拟机中，首先建立完整本地 Windows 启动基准；记录 boot-start 驱动加载、设备就绪及网络可用事件（依所选系统和调试环境）。将 L15 结果纳入启动依赖图，进行评审。
- 验收：列出从固件到内核的每个阶段的数据来源及可用条件；识别网络未就绪而系统盘已需要读取等循环依赖；提出明确预置数据和可恢复方案。
- 交付：启动架构图、依赖表、失败模式表、安全回滚计划、原型测试报告与下一阶段任务清单。**不要求在本周替换 Windows Boot Manager 或修改生产启动盘，不把成功的非启动盘实验冒充真实按需启动。**
- 阅读：[Installing a boot-start driver](https://learn.microsoft.com/windows-hardware/drivers/install/installing-a-boot-start-driver)。

## 5. 综合项目设计

### 5.1 目标与分阶段验证

目标不是简单地让驱动下载文件，而是提供一个能满足磁盘读取语义、一致性与故障恢复要求的数据来源，使读取缺失块时能够按需取得数据，同时保持 Windows I/O 的正确性。

```mermaid
flowchart TD
    A["读请求：偏移 + 长度"] --> B["块映射 / 缓存查找"]
    B --> C{"所有相关块可用？"}
    C -->|是| D["读取本地或覆盖层"]
    C -->|否| E["合并请求 / 有界队列"]
    E --> F["网络块服务器"]
    F --> G["验证镜像版本、长度、校验"]
    G --> H{"获取成功？"}
    H -->|是| I["原子更新缓存状态"]
    I --> D
    H -->|否| J["有界重试或完成失败"]
    D --> K["组装请求范围并完成"]
```

上述图描述运行中的抽象块读取模型。Windows 引导早期需要额外解决可用性与部署问题，不能直接假设用户态取块服务、网络与本地缓存已经就绪。

| 组件 | 职责 | 最小验证 |
|---|---|---|
| ImageBuilder | 生成一致性的只读镜像、块索引、校验清单 | 镜像范围与版本正确 |
| BlockServer | 提供按块读取，认证与限制资源 | 正常和异常请求都返回明确结果 |
| BlockCache | 管理分块、并发、容量与持久化状态 | 重启后不会把不完整块当成有效块 |
| RequestScheduler | 按需高优先级、后台预取低优先级、去重 | 请求量可控、不会饿死前台读取 |
| TestDevice | 接收读取、拆分、查询、异步完成 | 非启动教学设备随机读与原始数据一致 |
| WritableOverlay（进阶） | 保留运行期间的修改，不覆盖基础镜像 | 读后写、写后读、flush、回滚结果一致 |
| BootIntegration（后续） | 建立受支持的启动数据路径 | 独立验证网络、启动驱动、签名及恢复 |

### 5.2 缓存状态必须区分

| 状态 | 意义 |
|---|---|
| Missing | 当前尚未获取，不代表数据是 0 |
| Fetching | 正在获取，关联等待中的请求 |
| Valid | 已验证、可读取的基础数据 |
| Zero | 通过可信镜像元数据明确标识为零块 |
| Dirty/Overlay | 有本地写入，需要按覆盖层规则提供最新数据 |
| Failed | 当前获取失败，需要遵循重试或报错策略 |

块位图仅表示定义好的状态或存在性；若支持独立的获取中、失败、脏块等状态，通常还需要单独的状态表。更新缓存及位图应保证顺序与崩溃一致性，不能在数据落地或验证前宣布块有效。

### 5.3 测试矩阵

| 情景 | 预期结果 |
|---|---|
| 全部缓存命中 | 与基准镜像字节一致 |
| 随机跨块读取 | 正确拆分、合并，无截断 |
| 同一块多个客户端 | 合并下载，分别正确完成请求 |
| 服务不可达 / 网络中断 | 有界等待并给出可解释状态 |
| 损坏或版本不符的块 | 拒绝使用，不能标记有效 |
| 取消或 VM 关闭 | 请求依约完成或取消并释放资源 |
| 缓存耗尽 | 限流或明确失败，不能无限分配 |
| 尾块与越界 | 处理有效尾部，拒绝非法范围 |
| 缓存写入期间断电（模拟） | 重启后重新校验，不使用半写数据 |
| 启动前网络不可用 | 架构评审指出可用本地范围与启动失败恢复路径 |

性能记录：随机 I/O、顺序 I/O、单块和多块、缓存命中率、P50/P95/P99 延迟、吞吐、最大队列深度、内存占用、失败数量。先保证正确性，再优化；不以压测全通过替代真正的启动兼容性验证。

### 5.4 毕业后进阶（不纳入 16 周基础承诺）

- 第一步：选定一种受支持的虚拟存储设备模型，完善设备枚举、容量、分区与挂载行为。
- 第二步：设计 boot-critical 数据集合及本地持久化、镜像一致性、可写层和回滚策略。
- 第三步：验证引导早期网络和存储的真实依赖，必要时对比支持的远程块启动基础设施；避免循环依赖。
- 第四步：在可回滚 VM 中做完整的启动可行性实验，量化启动前下载量和首次启动时长。
- 第五步：做多版本兼容、硬件、签名部署、故障恢复和长期稳定性测试；任何真实环境部署前完成独立审查。

## 6. 学习进度与验收

### 6.1 每周安排

| 时间 | 做什么 |
|---|---|
| 周一（1–1.5 h） | 第一节：学习原理并画关系图 |
| 周二（1–1.5 h） | 第二节：阅读官方文档、结构体和 API |
| 周三（1–1.5 h） | 第三节：阅读参考代码、设计实验 |
| 周四至周六（4–5 h） | 编写、构建、WinDbg 调试、异常测试 |
| 周日（1 h） | 总结本周内容、记录疑问；补做未通过的验收项 |

每周提交一份笔记，包含：目标、使用的系统/工具链、接口原型与调用场景、流程图、测试步骤、日志摘要、错误分析、恢复方法、尚未解决的问题。学完每个函数，能回答“谁调用、何时调用、参数从哪来、在哪个上下文、IRQL、谁拥有资源、失败怎么办”。

### 6.2 进度清单（可在 GitHub 编辑打勾）

- [ ] W01 / L01 HelloDriver：驱动加载、入口、卸载
- [ ] W02 / L02 ControlDevice：对象与句柄
- [ ] W03 / L03 IoctlEcho：EXE ↔ SYS 通信
- [ ] W04 / L04 MemoryDevice：IRP 与读写
- [ ] W05 / L05 TwoLayerLab：上下层转发与完成回调
- [ ] W06 / L06 AsyncRead：异步、取消、队列
- [ ] W07 / L07 BufferLab：内存与 MDL
- [ ] W08 / L08 ConcurrentQueue：IRQL 与同步
- [ ] W09 / L09 KmdfEcho：PnP 与 KMDF
- [ ] W10 / L10 DebugAndVerify：调试与验证
- [ ] W11 / L11 DiskInspect：磁盘与镜像布局
- [ ] W12 / L12 StorageTrace：存储设备栈
- [ ] W13 / L13 LocalBlockStore：块索引与本地缓存
- [ ] W14 / L14 RemoteBlockStore：网络按需读取
- [ ] W15 / L15 OnDemandDevice：非启动设备原型
- [ ] W16 / L16 BootFeasibility：启动可行性报告

### 6.3 四个阶段性考核

1. **第 3 周：** 不看教程，手写简单教学驱动和 IOCTL 客户端；解释应用调用如何到达 dispatch 函数。
2. **第 6 周：** 不看模板，画出两层设备栈与 IRP 的生命周期，包括成功、挂起、取消和完成的责任边界。
3. **第 12 周：** 用 WinDbg 识别一块测试磁盘的实际设备栈，解释磁盘 I/O 在不同层的含义；具备基本并发、内存管理和异常测试能力。
4. **第 16 周：** 演示从未完整下载的镜像按需读取数据，测试字节一致性和断网恢复；解释还未具备真实启动能力的原因，提交下一步方案。

### 6.4 建议的后续仓库结构

以下是课程规划时的建议目录；Lessons 与 Labs 已新增，Notes 和 Projects 仍可后续扩展：

```text
Windows-Driver/
├── Windows-Driver-Learning-Roadmap.md
├── WinDbg/                 # 已有调试教程（保留）
├── Lessons/                # 01–48 节课堂笔记
├── Labs/                   # L01–L16 实验源码和说明
├── Notes/                  # API、结构体、IRQL、错误码速查
└── Projects/
    └── OnDemandBlockDevice/ # 块服务、缓存和非启动设备原型
```

## 7. 官方资料与源码

- [Windows driver getting started](https://learn.microsoft.com/windows-hardware/drivers/gettingstarted/)
- [WDM introduction](https://learn.microsoft.com/windows-hardware/drivers/kernel/introduction-to-wdm)
- [KMDF Hello World](https://learn.microsoft.com/windows-hardware/drivers/gettingstarted/writing-your-first-driver)
- [Windows kernel DDI reference](https://learn.microsoft.com/windows-hardware/drivers/ddi/_kernel/)
- [IRP forwarding](https://learn.microsoft.com/windows-hardware/drivers/kernel/passing-irps-down-the-driver-stack)
- [Cancel-safe IRP queues](https://learn.microsoft.com/windows-hardware/drivers/kernel/cancel-safe-irp-queues)
- [Driver Verifier](https://learn.microsoft.com/windows-hardware/drivers/devtest/driver-verifier)
- [Windows Storage Driver Architecture](https://learn.microsoft.com/windows-hardware/drivers/storage/storage-driver-architecture)
- [Storage filter drivers](https://learn.microsoft.com/windows-hardware/drivers/storage/storage-filter-drivers)
- [File system filter manager concepts](https://learn.microsoft.com/windows-hardware/drivers/ifs/filter-manager-concepts)
- [Winsock Kernel](https://learn.microsoft.com/windows-hardware/drivers/network/winsock-kernel4)
- [Boot-start drivers](https://learn.microsoft.com/windows-hardware/drivers/install/installing-a-boot-start-driver)
- [Windows Driver Samples](https://learn.microsoft.com/windows-hardware/drivers/samples/)｜Microsoft 官方示例索引，按目标版本选择可用示例，不默认最新版支持 Windows 7。

---

**建议从第 01–03 节开始。** 先做一个能控制加载、卸载的最小驱动，随后让 EXE 向它发送一条请求。掌握这条 I/O 链路后，再进入 IRP、上下层驱动、存储与网络。别急着从复杂磁盘过滤代码入手。

本文件是完整课程规划及实验验收路线，不是 48 节课的逐课正文，也不包含已编译、已调试通过的驱动源码。实验应逐个实现并实际验证。
