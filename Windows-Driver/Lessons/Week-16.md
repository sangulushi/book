# 第 16 周｜UEFI、Windows 启动交接与综合项目评审

[课程目录](README.md) · [上一周](Week-15.md) · [总路线](../Windows-Driver-Learning-Roadmap.md)

**课程 46–48，实验 L16 BootFeasibility。** 目标是回答“下载尚未完成，系统为何能/不能继续启动”，形成可验证的下一阶段设计，而不是直接替换 Windows 启动文件。

## 46｜UEFI 启动与 Windows 接管
~~~mermaid
flowchart TD
    A["UEFI 固件初始化 / Boot Manager"] --> B["选择启动项（Boot####、BootOrder 或回退路径）"]
    B --> C["Windows Boot Manager EFI 应用：bootmgfw.efi"]
    C --> D["读取 BCD，选择 Windows Loader"]
    D --> E["系统卷 Windows\\System32\\winload.efi"]
    E --> F["加载内核、HAL、SYSTEM hive 和启动所需驱动"]
    F --> G["ExitBootServices / OS 接管"]
    G --> H["内核初始化、设备栈、系统卷和服务启动"]
    H --> I["登录与应用"]
~~~
此图是职责级简化，实际 Windows 不同版本/休眠/恢复路径会有差异。bootx64.efi 是特定架构常见 UEFI 回退文件名，不一定每次都先于 Windows Boot Manager 执行。grubx64.efi 属于 GRUB 启动链，是否先于 bootmgfw 取决于实际固件启动项及链加载选择，都不是固定必经顺序。winload.efi 通常位于 Windows 系统卷而不是必须放在 ESP。

UEFI Block I/O 与网络 Protocol 的可用范围取决于其 boot services 生命周期。UEFI loader 成功 ExitBootServices 后，OS 接管，原普通 Boot Services 不再可调用，仅指定 Runtime Services 按规范继续可用。自己编写 EFI protocol 或 UEFI 网络驱动并不自动成为 Windows 内核存储驱动。PXE 下载 EFI 启动程序也非持续提供 Windows 系统磁盘的保证。

## 47｜Boot-start driver 与循环依赖
Windows 驱动服务 Start=0 表示 boot-start 类型；它不是任意驱动变成启动盘驱动的按钮。启动关键驱动需要与所选存储设备匹配、正确安装、满足签名/完整性要求、支持必要的请求及初始化次序，且其依赖能够在此阶段获得。

| 阶段 | 需能取得 | 常见限制 |
|---|---|---|
| UEFI | 启动 EFI 文件及所需元数据 | 固件可用磁盘/网络协议、启动信任链 |
| Windows Boot Manager/Loader | BCD、系统加载器、内核及启动关键文件 | 尚不能依赖完整用户态服务 |
| 内核初期 | 启动存储栈、注册表所需数据与系统卷 | 网络栈和设备可能尚未就绪 |
| 服务阶段 | 取块服务、服务依赖 DLL、网络与认证 | 服务本身不能卡在未取得的系统块 |
| 登录后 | 应用、其余数据 | 需要可靠按需读取/写入和故障恢复 |

不能简单地说“把 ESP 和 C 盘前 100 MB 下载就够了”。文件可分散在磁盘各处；文件系统元数据、注册表、驱动、分页文件和受支持的启动模型都可能影响。应在完整系统基线采集读轨迹与依赖，结合启动版本变化、测量误差、文件映射和失败路径验证；单次轨迹不证明所有启动场景安全。

## 48｜三条架构路线比较
| 路线 | 优点 | 难点 |
|---|---|---|
| 非启动设备按需读取 | 最低风险，立即验证协议与 I/O 所有权 | 不能证明可引导 |
| 支持的远程块启动（例如适用环境的 iSCSI boot） | 专门的远程存储模型，系统可能已有支持 | 固件/网卡、Windows 版本、配置、凭据、网络可靠性需验证 |
| 本地预置关键数据 + 后续按需块设备 | 减少启动前下载、可利用缓存 | 引导交接、早期依赖、一致性、真实磁盘语义、断电和签名极复杂 |

优先寻找受支持的远程存储/虚拟磁盘模型，而非替换/钩挂系统启动组件。最终项目可能比 16 周长得多；本课程先完成概念验证及架构评审。

## L16：建立启动基准与可行性报告
### A. 只读检查完整本地启动
使用隔离 UEFI VM，先创建快照、保留独立可启动的完整本地系统。确认 msinfo32 的 BIOS Mode（或依 OS 支持情况查看固件类型）；管理员 CMD：
~~~bat
bcdedit /enum firmware
bcdedit /enum {bootmgr}
bcdedit /enum {current}
bcdedit /enum all
~~~
若 PowerShell 调用，带花括号的标识加引号。不同 Windows 版本可用查询项有差别。仅查询，不修改 BCD、BootMgr、EFI 或驱动启动类型。记录设备、路径、描述，脱敏 GUID/实际路径。

较新 Windows 可用 Get-Disk、Get-Partition 查询 GPT/ESP；Win7 使用磁盘管理等。查看驱动服务/事件：
~~~bat
sc.exe query type= driver state= all
sc.exe qc <已确认的驱动服务名>
~~~
替换服务名占位符。Boot-start 只是配置、不能据此证明何时设备就绪。若采用内核调试，使用已有安全可用的 VM 调试方案，lm 查看加载模块并记录阶段；记录系统启动事件/性能追踪（支持的 WPR/WPA 版本），分清日志所能覆盖的范围，不能推断未被记录的早期 I/O。

### B. 依赖表与故障矩阵
填写真实观察而非预填数据：
| 依赖 | 数据来源 | 最早可用阶段 | 若缺失/断网怎么办 |
|---|---|---|---|
| EFI/BCD | ESP | | |
| Windows Loader/内核/启动驱动 | 系统卷 | | |
| 存储栈 | 已安装的驱动与设备 | | |
| 网络和取块组件 | | | |
| 缓存/overlay/元数据 | 已独立访问的存储 | | |
| 认证与清单 | 可信介质/受支持组件 | | |

对每条依赖追问：是否又依赖未下载系统卷？有没有回退？认证失败是否拒绝加载？数据版本不一致后是否安全失败？缓存断电后是否仍可信？站在读写请求所有者角度标出 deadline 与取消/恢复条件。

### C. 综合演示
运行 Week-13–15 的用户态原型：基础镜像未拷贝到客户端，读随机范围、观察 cache miss→下载→校验→完成，下次读命中；停止服务器验证仅已有缓存仍能读，缺失有错误。用基准字节比较证明数据正确。不要把这当作 Windows 已成功从虚拟设备启动。
如果 L15B 内核教学设备尚未实现，通过复用 IOCTL/IRP 实验解释接口并列出后续任务；不编造成功驱动结果。镜像与测试分别记录大小、块长、初始有效块数量、所需网络块数、延迟和错误。

## 毕业报告模板
- **问题定义**：目标 OS/UEFI/设备模型，何谓“启动完成”（例如用户登录可用，而非仅进入 loader）。
- **基础证据**：W1–12 实验日志，实际磁盘栈、IRP 生命周期、取消/安全恢复。
- **块读取证据**：W13–15 合成镜像、随机/跨块、错版本、断网、并发、尾延迟。
- **候选方案与依赖**：每阶段的数据源、网络就绪、驱动签名、依赖闭环、限制。
- **风险控制**：VM 快照、完整基准系统独立可启动、失败后恢复、只读阶段、持久化方案。
- **下一阶段**：选择支持的模型实现测试虚拟存储设备，先证明容量查询/挂载/读写正确；再验证启动早期网络与本地预置，不直接碰生产磁盘；逐步完成签名、兼容与长期测试。

## 最终验收
- [ ] 能画出从 UEFI 到 Windows 内核存储接管的真实职责链。
- [ ] 能解释 ExitBootServices、boot-start 和用户态服务启动的时序。
- [ ] 有一次完整的非启动按需读取实验及故障恢复报告。
- [ ] 能明确哪些结论已验证、哪些只是设计假设。
- [ ] 下一阶段有明确的受支持设备模型、启动依赖验证计划和安全回滚方案。

参考：[Windows Startup troubleshooting](https://learn.microsoft.com/windows/client-management/advanced-troubleshooting-boot-problems) · [Installing a boot-start driver](https://learn.microsoft.com/windows-hardware/drivers/install/installing-a-boot-start-driver) · [UEFI Boot Services specification](https://uefi.org/specs/UEFI/2.10/07_Services_Boot_Services.html)
