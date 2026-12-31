# UEFI Protocol 从原理到驱动协作：8 周实战课程

面向已有 C/C++ 基础、正在学习 EDK II、UEFI 驱动、磁盘与 PXE 网络启动的开发者。目标不是背诵接口，而是能独立查找、理解、调用、发布及调试 Protocol。

## 学习安排

- 8 周 × 3 节课（24 节），每周建议 4–6 小时；时间可按自身进度调整。
- 每周包含原理、动手实验、练习、验收标准和排错提示。
- 全程以 UEFI Boot Services 阶段为范围；不把普通 UEFI Protocol 当成 OS 启动之后仍可使用的服务。
- 建议在 VMware 或 QEMU/OVMF 的测试虚拟机中学习；磁盘示例只读，不用于生产设备。
- 代码采用 C 和 EDK II 标准头文件，便于使用旧版 VS2010 工具链的配套 EDK II 树，也便于后续移植。现代 EDK II 与旧 VS2010 并非一定兼容，以实际工具链支持为准。

## 课程目录

| 周次 | 主题（每周 3 课） | 实验成果 |
|---|---|---|
| [01](lessons/week01.md) | Protocol 原理、函数指针、Boot Services 生命周期 | 画出调用关系图 |
| [02](lessons/week02.md) | GUID、DEC/INF/DSC、AutoGen | 找到 GUID 定义与库映射 |
| [03](lessons/week03.md) | Handle 数据库、LocateProtocol、HandleProtocol/枚举 | 运行 InspectApp，读懂设备列表 |
| [04](lessons/week04.md) | 安装 Protocol、独立消费者、卸载和生命周期 | Provider.efi + Consumer.efi |
| [05](lessons/week05.md) | OpenProtocol、Driver Binding、通知与 Depex | 完成驱动资源配对及通知实验设计 |
| [06](lessons/week06.md) | Block I/O、Disk I/O、文件系统与 GPT | 只读枚举和 ReadBlocks 验证 |
| [07](lessons/week07.md) | SNP、Service Binding、DHCP/UDP/TFTP/PXE | 绘制网络调用链，完成本地网络实验计划 |
| [08](lessons/week08.md) | 综合项目、错误注入、日志与验收 | 自定义服务 + 只读磁盘探测 + 网络扩展设计 |

## 必须掌握、熟悉、查找

| 能力 | 要求 |
|---|---|
| Protocol 的工作原理 | 必须掌握 |
| Protocol 与 GUID 的关系 | 必须掌握 |
| Handle 与 Protocol 的关系 | 必须掌握 |
| Protocol 的安装与查找 | 必须掌握 |
| 常用 Protocol 的功能 | 熟悉即可 |
| Protocol 的完整名称 | 使用时查找 |
| Protocol 的函数参数 | 使用时查找 |
| Protocol 的 GUID 数值 | 不必背诵 |
| Protocol 的结构体定义 | 使用时查找 |

## 配套实验

[实验搭建与运行说明](labs.md) · [API 速查及文档索引](reference.md) · [学习进度与自测](checklist.md)

```text
UEFI-Protocol/
  README.md
  lessons/week01.md ... week08.md
  labs.md
  reference.md
  checklist.md
  ProtocolCoursePkg/
    ProtocolCoursePkg.dec
    Include/Protocol/CourseCounter.h
    InspectApp/InspectApp.c, InspectApp.inf
    Provider/Provider.c, Provider.inf
    Consumer/Consumer.c, Consumer.inf
```

配套代码是原创教学样例，包含三个模块源码与 INF、一个共享 Protocol 头文件和 DEC。为保留已有工作流，使用已能编译的 DSC，不强制替换平台文件；提供可合并的配置与逐个编译命令。第 5、7 周的高级实验及第 8 周网络扩展属于指导性练习/设计任务，不是已实现的网络驱动。本次没有在你的旧版 VS2010/EDK II 或 VMware 中实际编译、运行；请按实验验收步骤验证，不以预计输出冒充实际实测。

## 学习方法
先做本周实验再读完整规范；每次只改一个条件，记录输入、返回 EFI_STATUS、Handle、GUID、清理结果。学完整套课程应能解释为何编译通过不代表运行时 Protocol 存在，以及为何同一种 GUID 可以对应多个接口实例。

官方参考：[UEFI 2.10 规范](https://uefi.org/specs/UEFI/2.10/) · [EDK II 源码](https://github.com/tianocore/edk2) · [INF 规范](https://tianocore-docs.github.io/edk2-InfSpecification/)。
