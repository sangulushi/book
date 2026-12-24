# 第 12 周｜Windows 存储驱动架构和磁盘 I/O

[课程目录](README.md) · [上一周](Week-11.md) · [下一周](Week-13.md)

**课程 34–36，实验 L12 StorageTrace。** 先观察和理解，而不是直接改系统盘读写路径。对目标项目，必须知道读取的地址在哪一个层级。

## 34｜存储路径
~~~mermaid
flowchart TD
    A["ReadFile(C:\\data.txt)"] --> B["文件系统：文件偏移"]
    B --> C["卷相关设备：卷偏移"]
    C --> D["磁盘类驱动：磁盘范围"]
    D --> E["Port / Miniport：设备命令"]
    E --> F["控制器 / 介质"]
~~~
此图是简化逻辑层。缓存、分页 I/O、卷管理、RAID/虚拟化和过滤器会改变具体路径。文件系统可能将一次文件读映射成多次底层请求；不是所有请求都直接从最上面到物理盘。分区内 offset 0 不等于物理 LBA 0。

典型 Windows 存储类驱动把请求转换为相应的存储请求（例如 SRB），port/miniport 支持适当控制器与传输协议。Storport miniport 是特定存储模型，不是任何过滤驱动都必须实现它。

## 35｜选择哪一类驱动
| 类型 | 观测/处理范围 | 本项目用途 |
|---|---|---|
| 文件系统 minifilter（FltMgr） | 文件对象、读写、文件名、操作回调 | 文件级观测和策略，不等于完整虚拟磁盘 |
| 存储 class/设备过滤器 | 设备栈 I/O、存储控制请求 | 可做目标设备观测；修改读结果需考虑全部语义 |
| 虚拟块设备/存储模型 | 提供逻辑磁盘容量、块读写及存储命令 | 远端镜像呈现为磁盘的一种方向 |
| 用户态控制设备 | 自定义 IOCTL 与读取 | 最安全的按需机制初期验证，不是系统启动盘 |

过滤驱动不是“拦截所有 I/O”的万能钩子。必须选正确设备模型、附加范围、安装方式和回调约束。文件级拦截不能自动覆盖分页、原始磁盘、引导早期的所有数据访问。对于生产项目不能动态修改第三方驱动分发表或替换系统驱动入口。

## 36｜磁盘请求语义
- Read/Write：偏移与长度必须满足该层要求；区分向上返回的字节数与实际操作长度。对分块的逻辑磁盘，考虑不完整尾部、对齐、未分配块、错误。
- Flush：提交持久化的语义，不能简单返回成功后丢弃脏数据。具体缓存与介质能力依设备模型。
- DeviceControl：容量、几何、属性、分区及其它查询；一个磁盘不能仅 READ 就成为可用存储设备。
- PnP/Power/删除：介质可能不可达，不能无限期挂起请求。
- 错误：校验失败或远端缺失不能伪造成功、不能填零代替真实块。

第 5 周的完成例程可以用于观察请求结果。在实际有合法过滤设备、稳定下层引用和移除锁的前提下，示意在提交前获取参数并记录：
~~~c
PIO_STACK_LOCATION s = IoGetCurrentIrpStackLocation(Irp);
if (s->MajorFunction == IRP_MJ_READ) {
    DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_INFO_LEVEL,
        "read off=%I64d len=%lu\n",
        s->Parameters.Read.ByteOffset.QuadPart,
        s->Parameters.Read.Length);
}
/* 继续使用已验证的正确转发方法；不得改变参数或完成两次。
   真实过滤例程要配套 PnP/电源/引用管理，这不是独立驱动。 */
~~~
不要在高频路径打印所有扇区内容；记录统计/采样，使用短日志避免改变时序和泄露数据。

## L12A：观察系统已有存储栈（只读）

1. VM 快照；增加独立虚拟磁盘，记录容量、磁盘编号、设备管理器中的实例 ID。不做任何系统盘操作。
2. 在有测试文件的独立盘上用管理员 PowerShell 查询 Get-Disk/Get-Partition。可使用 WinDbg：
~~~text
!drvobj \Driver\disk 7
!devstack <从输出找到、并核实归属于测试盘的设备对象地址>
!devobj <该地址>
~~~
多块盘的对象不要按输出顺序盲选；通过设备实例/卷布局、对象扩展等交叉核实。找到本测试盘时记录每层实际模块。WinDbg 的地址和扩展随系统版本而异。
3. 在独立测试卷做普通文件读取，优先使用用户态文件 I/O 监测工具/ETW（例如 Windows Performance Recorder 的 Disk I/O 记录和 Windows Performance Analyzer），按测试盘/文件筛选。缓存可能使连续第二次读没有相同物理 I/O，记录而不是强行认为错误。日志不要包含真实用户文件。
4. 比较读取和明确的测试文件写入（只写自己创建的测试文件，不写磁盘原始扇区）。记录不同层的长度/偏移语义，从磁盘 I/O 中无法可靠反推出所有文件路径。

## L12B：过滤器只读观察（选做，完成 L05/L09 后）
复用官方 Toaster 受控设备的过滤样例练习日志；若进一步观察真实存储设备，必须选与测试 VM OS、存储接口匹配的官方存储/磁盘过滤示例或经过评审的自有代码，按 INF 限于**一个明确的非系统测试设备实例**。若找不到适用的逐设备安装方法或安全回滚路径，则保留 L12A 的只读观测，不试安装。绝不配置整类磁盘过滤或覆盖系统启动盘。

操作检查清单：
- 保存预安装的设备栈与读写基准；只观察参数、状态、计数，不修改数据和完成语义。
- 在设备过滤器的 READ/WRITE/DEVICE_CONTROL 分发处添加采样日志，并在需要处用合法 completion 记录最终状态。Pnp/Power 等全部遵守样例协议。
- 用相同测试文件计算前后哈希（Get-FileHash，老系统可用 certutil -hashfile），对照日志；普通文件 I/O 监测可确认功能保持。
- 移除测试实例过滤器、检查设备可继续使用；失败则回滚 VM 快照。不能把结果推广到启动系统盘。

## 自测
1. 文件偏移 0x1000 是否等于 LBA 8？（不是，必须知道映射层和扇区大小。）
2. 本地缓存未读到数据能返回全零成功吗？（只有可信元数据明确零块，且语义允许时。）
3. minifilter 能否替代完整可启动虚拟磁盘？（不能直接等同。）
4. [ ] 绘制实际测试设备栈，而非只复制课程简图。
5. [ ] 对比请求参数和状态，观察缓存对 I/O 的影响。
6. [ ] 理解虚拟存储设备还需要容量、控制请求、写入与刷新等语义。

参考：[Storage Driver Architecture](https://learn.microsoft.com/windows-hardware/drivers/storage/storage-driver-architecture) · [Storage Filter Drivers](https://learn.microsoft.com/windows-hardware/drivers/storage/storage-filter-drivers) · [Filter Manager Concepts](https://learn.microsoft.com/windows-hardware/drivers/ifs/filter-manager-concepts)
