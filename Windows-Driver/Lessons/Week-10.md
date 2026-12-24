# 第 10 周｜WinDbg 内核调试、蓝屏分析与验证

[课程目录](README.md) · [上一周](Week-09.md) · [下一周](Week-11.md)

**课程 28–30，实验 L10 DebugAndVerify。** 学会从“打印一句日志”升级为定位对象、请求、调用栈和资源生命周期。

## 28｜符号、源码、断点不是同一件事
PDB 保存程序符号/调试信息；SYS 是执行映像；源码是人阅读的文件。文件同名不保证 PDB 匹配，重新生成后一定一起保存。微软符号服务器用于系统组件公开符号，自有驱动 PDB 需要单独提供。

已有配置文档：[双 VM](../WinDbg/同一台电脑双虚拟机调试配置.md) · [跨实体 VM](../WinDbg/跨物理电脑虚拟机调试配置.md) · [实体调试](../WinDbg/实体电脑内核驱动调试配置.md)。先确认当前操作系统、调试传输兼容；Win7 不要直接照用新版 KDNET。

在已连接的内核调试端：
~~~text
.symfix D:\Symbols
.sympath+ D:\DriverLab\Build\x64\Debug
.srcpath+ D:\DriverLab\Source
.reload
lm
lmvm CourseCtl
x CourseCtl!*Ctl*
bu CourseCtl!CtlDeviceControl
bl
g
~~~
.symfix 设置微软符号服务器及缓存，.sympath+ 增加自己的路径。模块已知加载时可 .reload /f CourseCtl.sys。lmvm 查看实际镜像和符号状态。x 显示匹配符号。bp 是地址类断点，bu 可用未解析的模块符号在加载后生效；bl 列出，bd ID 暂禁，be ID 恢复，bc ID 删除（bc * 删除所有断点）。g 继续，p/ t 单步（p 常用于步过，t 常用于步入）。源码窗口只是显示源文件，不保证已正确映射断点。

DebugView 是辅助收集调试打印，不能替代内核断点和内存分析。内核日志显示受版本、过滤掩码、构建和捕获权限影响；Debug/Release 构建中的 KdPrint 系列可能被消去，不能从缺少日志断定代码不运行。

## 29｜从对象和 IRP 定位问题
| 命令 | 意义 |
|---|---|
| k / kv | 调用堆栈 |
| !drvobj \Driver\CourseCtl 7 | 驱动对象、设备、分发地址 |
| !devobj 地址 | 设备对象 |
| !devstack 地址 | 设备栈关系 |
| !irp 地址 1 | 仍有效 IRP 的参数、栈位置 |
| !thread | 当前线程状态 |
| !irql | 辅助观察目标 IRQL |
| dt nt!_IRP 地址 | 用符号展开结构 |
| !analyze -v | 对崩溃转储尝试分析 |

分析过程：
1. 明确要调试的是应用进程还是系统内核。应用 Attach 暂停该进程；内核断入通常暂停目标整机。
2. 先看异常/bugcheck 与具体参数，再看栈和上下文；不要只看最后一条日志或“Probably caused by”。
3. 如果堆栈出现你自己的分发函数，确认 status、输入长度与所有权。若系统模块报错，也可能由之前的非法写入导致。
4. 根据 PDB 使用源码行定位。确认符号和架构匹配后，才依据变量和栈判断故障。Release 优化后变量可能优化掉。
5. 在隔离环境复现，修一处重新构建、保存对应 PDB，再做原有用例与回归。

### BugCheck 例子（教学排查方向，不等同诊断）
- 0xA / 0xD1：可能为高 IRQL 非法内存访问。检查参数、访问地址、IRQL、执行位置。
- 0x50：可能访问无效非分页地址；检查悬空指针、越界或损坏。
- 0xC4：Verifier 检测到的违规，按具体子码调查。
不能仅凭编号断定根因；不同子码、调用栈可能不同。

## 30｜Driver Verifier 与测试工程
Verifier 是专门测试驱动使用 DDI、资源、IRQL、I/O 和同步的工具，可能故意让违规驱动触发 BugCheck。只能在测试 VM 开启。不要用 /all 在日常电脑上打开所有驱动验证。这里用只针对自己课程驱动的配置。

测试 VM 管理员命令行：
~~~bat
verifier /querysettings
verifier /standard /driver CourseCtl.sys
~~~
重启（按具体配置要求），再测试；记录被验证驱动及选项。如果无法启动，用已保存的快照，或在可用的安全模式执行：
~~~bat
verifier /reset
~~~
重启确认配置清理。不要把修改过的测试环境当生产系统。

日志建议统一字段：time/requestId/operation/phase/status/bytes；不要输出敏感内容、真实映像数据、密钥或用户内存。高频路径用限速日志、WPP/ETW；不能把 DbgPrintEx 大量输出当性能测量。

## L10：完整排障实战
1. 快照测试 VM，构建 L03 驱动与 PDB，在 WinDbg 先确认断点正常。
2. 构造一个**不触发故意破坏内存**的逻辑缺陷，例如 ADD 分支把 written/Information 错误设为 0，而实际写了 8 字节。改代码后重新签名测试版本。
3. 客户端检测 bytesReturned 不等于 sizeof output；断点到完成前查看 input/output、IoStatus.Information。记录问题为何与首要功能码无关。修复为 8，重建复测。
4. 启用针对课程驱动的 Verifier，执行第 3、4、6、8 周的有效用例（CSQ/KMDF 样例要按真实模块名且只验证当前自有构建）。若有错误，保存脱敏堆栈与具体子码，定位、修复和回归；若没有，不编造蓝屏结果。
5. 用第 7 周模拟分配失败验证清理。观察模块卸载后是否仍有测试对象/资源引用。
6. 停止、删除服务或按 PnP 正常移除设备，重置 Verifier 并恢复测试快照。

### 提交报告模板
| 字段 | 记录 |
|---|---|
| 系统、WDK、架构、构建编号 | |
| 复现步骤与输入 | |
| 期望和事实输出 | |
| PDB/模块匹配证据 | |
| 断点、堆栈、BugCheck（若有） | |
| 根因、修复、回归 | |
| Verifier 配置及恢复 | |

## 自测
- PDB 找得到但断点不命中？（检查实际模块、符号匹配、函数是否执行、优化。）
- 内核断点时为何无法操作 VM？（内核调试暂停目标执行。）
- Verifier 无报错表示没有任何错误？（否，只验证运行过的路径与检查条件。）
- [ ] 独立执行符号设置、源码断点、调用栈和对象检查。
- [ ] 完成一个有证据的修复前后对照。
- [ ] 熟悉 Verifier 重置和快照恢复。

参考：[Driver Verifier](https://learn.microsoft.com/windows-hardware/drivers/devtest/driver-verifier) · [Windows debugger 文档](https://learn.microsoft.com/windows-hardware/drivers/debugger/)
