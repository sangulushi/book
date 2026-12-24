# 第 7 周｜内核内存、Pool、MDL

[课程目录](README.md) · [上一周](Week-06.md) · [下一周](Week-08.md)

**课程 19–21，实验 L07 BufferLab。** C++ 的指针知识仍有用，但内核必须更严格地追踪地址空间、驻留状态和所有权。

## 19｜地址与分页
虚拟地址不是物理地址。用户地址依赖进程的页表；两个进程中相同数值的地址通常不是相同内存。系统空间地址可由内核访问，但分页代码或数据在高 IRQL 时可能不可驻留，引发 BugCheck。内核代码不能随意保存陌生应用指针稍后在另一线程直接解引用。

| 类型 | 特点 |
|---|---|
| Paged Pool | 可分页，访问需满足 IRQL/上下文限制 |
| Nonpaged Pool | 驻留，适用于需要在 DISPATCH_LEVEL 使用的数据 |
| SystemBuffer | I/O 管理器为 buffered I/O 准备，按请求生命周期访问 |
| MDL | 描述一段虚拟范围对应的物理页信息，本身不是数据数组 |

不要用 MmGetPhysicalAddress 将一个任意缓冲直接转换成完整可 DMA 的地址；DMA 有专用适配器与映射机制，不在本周实现。

## 20｜分配、释放与安全算术
Pool Tag 是四字节标签便于调试；非分页不等于可以随意使用大量内存。

现代 Windows 10 2004+ 的示例（不要用在 Win7 目标）：
~~~c
#define TAG_COURSE 'rBCL'
#define MAX_BUF (64 * 1024)

PVOID AllocateCourseBuffer(SIZE_T size)
{
    if (size == 0 || size > MAX_BUF) return NULL;
    return ExAllocatePool2(POOL_FLAG_NON_PAGED, size, TAG_COURSE);
}

VOID FreeCourseBuffer(PVOID p)
{
    if (p) ExFreePoolWithTag(p, TAG_COURSE);
}
~~~

老目标需选择兼容 API：历史 WDK 可用 ExAllocatePoolWithTag，检查版本支持的池类型与执行权限（Win7 与 Win8+ 的 NX 池差异）；显式清零成功获得的缓冲。不能把现代函数放进 Win7 SYS 后指望加载成功。按版本选构建配置，而非忽略链接和签名问题。

长度检查示例：
~~~c
BOOLEAN IsRangeValid(ULONGLONG offset, ULONGLONG length,
                     ULONGLONG capacity)
{
    return offset <= capacity && length <= capacity - offset;
}
~~~
如果计算 count*elementSize，先检查 elementSize 非零且 count<=最大可接受大小/elementSize。涉及 64 位偏移的乘法和加法都检查；不要拿 ULONG 保存超过 4 GiB 的容量。还应限制单请求、总缓存与同时请求数量。

资源所有权表：
| 资源 | 创建者 | 释放者 |
|---|---|---|
| 设备扩展 | 创建设备的系统 API | IoDeleteDevice / 框架生命周期 |
| 自分配 pool | 当前驱动 | 当前驱动匹配释放 |
| 系统提供的 SystemBuffer | I/O 管理器 | I/O 管理器，请求完成后不可用 |
| 系统提供的 MDL | I/O 管理器等 | 原拥有者，不自行解锁或 IoFreeMdl |
| 自建 MDL | 当前驱动 | 依创建/锁定/映射方式匹配释放 |

## 21｜Direct I/O 与 MDL
对于本驱动收到的合法直接 I/O READ，只演示获取系统提供的 MDL 映射。在实际直接 I/O 驱动中不能混用第 4 周的 DO_BUFFERED_IO 及 SystemBuffer 逻辑。
~~~c
PVOID buf;
ULONG len = stack->Parameters.Read.Length;
if (len == 0)
    return Finish(Irp, STATUS_SUCCESS, 0);
if (!Irp->MdlAddress ||
    MmGetMdlByteCount(Irp->MdlAddress) < len)
    return Finish(Irp, STATUS_INVALID_PARAMETER, 0);

buf = MmGetSystemAddressForMdlSafe(Irp->MdlAddress, NormalPagePriority);
if (!buf)
    return Finish(Irp, STATUS_INSUFFICIENT_RESOURCES, 0);
/* 根据设备的实际范围验证 offset/len 后，再向 buf 复制合法数据；
   此代码只是缓冲区选择片段，不是完整 READ 分发。 */
~~~
映射失败必须处理；不能直接对 MdlAddress memcpy 数据。若系统建立 MDL，通常由系统在完成后清理。自己建立 MDL、锁定用户页是高级操作，探测可能抛异常，映射/解锁/释放需按 API 文档和来源匹配，不能盲目释放不属于自己的 MDL。

## L07：有界内存设备的资源故障测试
1. 复制第 4 周驱动。将 Data 数组改成 PUCHAR Data；在设备初始化后、创建符号链接前分配 64 KiB，使用所选目标系统对应 API，版本现代时使用上面 helper。
2. 分配失败返回 STATUS_INSUFFICIENT_RESOURCES 并删除设备；创建链接失败先释放 Data，再删除设备；卸载时先关闭访问并确认没有请求，再删除链接、释放 Data、删除设备。所有出口都审查，不假定 DriverUnload 会替失败的 DriverEntry 收尾。
3. 修改 Read/Write 中 RtlZeroMemory 和复制逻辑使用 MEMORY_SIZE，不再用 sizeof(Data)（变成指针大小）。访问 Data 必须保持范围验证，初始化完成前不公开设备。
4. 设置教学配置在指定次数模拟分配失败（例如函数计数等于 1 返回 NULL），不能真的耗尽整个内核内存。验证初始化失败、请求失败及正常卸载的资源路径。
5. 观察 WinDbg：
~~~text
!poolused 2
!poolfind LCBr
!pool <有效分配地址>
~~~
tag 显示顺序受四字节标签表示影响，先在实际输出里确认。调试扩展版本若不支持命令，用 Verifier 的池跟踪和日志替代；不要解引用已释放地址。
6. 对比 L04 buffered 与官方 direct I/O 样例（[Windows Driver Samples](https://learn.microsoft.com/windows-hardware/drivers/samples/)）：查看 SystemBuffer/MDL 字段和完成时的返回长度；记录分配与映射失败。

### 测试表
| 条件 | 预期 |
|---|---|
| pool 分配成功 | 初始化后数据全零 |
| 模拟失败 | 不创建设备访问接口 |
| 链接创建失败 | 释放已分配 pool |
| 关闭与卸载 | 资源分配/释放次数相等 |
| offset=UINT64_MAX 或 len 超容量 | 拒绝，不溢出 |
| MDL 映射失败 | 合理错误，不访问空指针 |

## 自测
- sizeof(char*) 等于缓冲区大小吗？（否。）
- 谁释放 IRP->AssociatedIrp.SystemBuffer？（拥有者 I/O 管理器，不是分发函数。）
- Nonpaged Pool 是否意味着无限制可分配？（否，内核资源有限。）
- [ ] 所有路径写出一份“谁分配谁释放”表。
- [ ] 能理解 MDL 描述页，而不是数组首地址。
- [ ] 记录至少一种有效的资源泄漏观察方法。

参考：[MmGetSystemAddressForMdlSafe](https://learn.microsoft.com/windows-hardware/drivers/ddi/wdm/nf-wdm-mmgetsystemaddressformdlsafe) · [Using direct I/O](https://learn.microsoft.com/windows-hardware/drivers/kernel/using-direct-i-o)
