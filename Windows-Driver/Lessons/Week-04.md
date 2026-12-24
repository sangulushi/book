# 第 4 周｜IRP、IO_STACK_LOCATION 与读写请求

[课程目录](README.md) · [上一周](Week-03.md) · [下一周](Week-05.md)

**课程 10–12，实验 L04 MemoryDevice。** 目标：理解 IRP 不是普通 C++ 结构体消息，系统组织 IRP 与分层参数，并使用 RAM 模拟一个有界设备。

## 10｜IRP 的实际含义

IRP（I/O Request Packet）是内核 I/O 请求对象；不是驱动随意定义的网络包。I/O 管理器经常创建 IRP，驱动也可以通过规定 API 创建自己负责的 IRP，但生命周期规则不同。不能用 new IRP 或 memcpy 复制已有 IRP。IRP 内部有若干保留字段，使用文档支持的字段/API。

| 部分 | 用途 |
|---|---|
| IoStatus.Status / Information | 完成状态、返回长度等 |
| AssociatedIrp.SystemBuffer | 对应 buffered I/O 时的缓冲 |
| MdlAddress | direct I/O 的 MDL 链/描述（随请求语义） |
| RequestorMode | 请求来源模式；不能据此省略必要验证 |
| PendingReturned | 下层可能挂起的标记；完成例程用到 |
| Cancel | 取消状态，不能靠裸读取实现无竞态取消 |

## 11｜每层驱动有自己的 IO_STACK_LOCATION

~~~text
IRP
  ├─ IoStatus、缓冲、取消等共享信息
  ├─ Stack slot A（过滤层）：MajorFunction, Parameters, ...
  ├─ Stack slot B（功能层）：MajorFunction, Parameters, ...
  └─ Stack slot C（总线/其他层）：MajorFunction, Parameters, ...
~~~
用 IoGetCurrentIrpStackLocation(Irp) 获取当前层参数。Parameters 是 union，READ 用 Parameters.Read.Length/ByteOffset，WRITE 用 Parameters.Write，DEVICE_CONTROL 用 Parameters.DeviceIoControl，不能把 PNP 的 union 当作 Read。

为什么会有多个 slot？上层可能把一个文件偏移转换成若干磁盘偏移并建立其他请求，也可能保持同一 IRP 向下透传；目标层需要自己的参数与完成上下文。具体转发见第 5 周。

## 12｜常见 MajorFunction

| 代码 | 典型触发 |
|---|---|
| IRP_MJ_CREATE | 打开设备/文件 |
| IRP_MJ_READ / WRITE | ReadFile/WriteFile、文件系统或内核进行 I/O |
| IRP_MJ_DEVICE_CONTROL | 应用控制请求 |
| IRP_MJ_INTERNAL_DEVICE_CONTROL | 内核驱动间特定控制接口 |
| IRP_MJ_PNP | PnP 管理器发出的设备生命周期事件 |
| IRP_MJ_POWER | 电源相关请求 |
| IRP_MJ_FLUSH_BUFFERS | 请求刷新缓存（语义由目标设备定义） |

文件系统可能由缓存满足请求，普通文件读取不一定立即出现一个底层磁盘 READ。读取 IRP 的偏移必须明确是哪一层的地址：文件、卷、物理磁盘都不相同。

## L04：内存设备增量（在 L02/L03 上修改）
这里仅模拟 64 KiB RAM，单请求限制 4 KiB，DO_BUFFERED_IO 已在 Week-02 设置。非分页设备扩展存储 RAM 与锁；并发拷贝在很短的自旋锁区域内进行，实际大量 I/O 不宜这样处理。把第二周的 DEVICE_CONTEXT 替换为：
~~~c
#define MEMORY_SIZE (64 * 1024)
#define MAX_TRANSFER 4096
typedef struct _DEVICE_CONTEXT {
    ULONG Version;
    KSPIN_LOCK Lock;
    UCHAR Data[MEMORY_SIZE];
} DEVICE_CONTEXT;
~~~
在创建设备后、创建链接前初始化：
~~~c
DEVICE_CONTEXT* context = (DEVICE_CONTEXT*)device->DeviceExtension;
context->Version = 1;
KeInitializeSpinLock(&context->Lock);
RtlZeroMemory(context->Data, sizeof(context->Data));
~~~
把对应声明移动到函数开头（兼容旧 C 编译配置）。增加 CtlReadWrite，并注册 IRP_MJ_READ 与 IRP_MJ_WRITE。函数代码必须保留非分页，不能放入 PAGE 段。

~~~c
DRIVER_DISPATCH CtlReadWrite;

NTSTATUS CtlReadWrite(PDEVICE_OBJECT DeviceObject, PIRP Irp)
{
    PIO_STACK_LOCATION s = IoGetCurrentIrpStackLocation(Irp);
    DEVICE_CONTEXT* c = (DEVICE_CONTEXT*)DeviceObject->DeviceExtension;
    BOOLEAN read = (s->MajorFunction == IRP_MJ_READ);
    LONGLONG offset = read ? s->Parameters.Read.ByteOffset.QuadPart
                           : s->Parameters.Write.ByteOffset.QuadPart;
    ULONG len = read ? s->Parameters.Read.Length :
                       s->Parameters.Write.Length;
    PVOID buf = Irp->AssociatedIrp.SystemBuffer;
    KIRQL oldIrql;

    if (offset < 0 || (ULONGLONG)offset > MEMORY_SIZE ||
        len > MAX_TRANSFER ||
        (ULONGLONG)len > MEMORY_SIZE - (ULONGLONG)offset)
        return Finish(Irp, STATUS_INVALID_PARAMETER, 0);
    if (len == 0) return Finish(Irp, STATUS_SUCCESS, 0);
    if (!buf) return Finish(Irp, STATUS_INVALID_PARAMETER, 0);

    KeAcquireSpinLock(&c->Lock, &oldIrql);
    if (read) RtlCopyMemory(buf, c->Data+(SIZE_T)offset, len);
    else RtlCopyMemory(c->Data+(SIZE_T)offset, buf, len);
    KeReleaseSpinLock(&c->Lock, oldIrql);

    return Finish(Irp, STATUS_SUCCESS, len);
}
~~~
比较长度使用 len <= capacity-offset，而不是 offset+len<=capacity（后者可能溢出）。不要持锁调用可能等待的 API。所有字节来源是已初始化 RAM。

### 测试客户端
使用 L02 的 CreateFileW 打开方式，先后打开独立的写和读句柄测试偏移 0（普通非文件设备的 Win32 文件指针语义不一定受支持）。以下是成功打开后插入的片段，错误处理不能省略。
~~~cpp
const char data[] = "hello";
DWORD done = 0;
if (!WriteFile(h, data, sizeof data, &done, nullptr) ||
    done != sizeof data) {
    std::cerr << "write failed\n";
}
CloseHandle(h);
// 重新用同一 CreateFileW 调用打开，先检查句柄有效
// 用新的 h 读取
char result[sizeof data]{};
if (ReadFile(h, result, sizeof result, &done, nullptr) &&
    done == sizeof result)
    std::cout.write(result, 5);
else
    std::cerr << "read failed\n";
CloseHandle(h);
~~~
先用调试器确认实际传到设备的 ByteOffset。若 Win32 设备不支持预期的任意定位，不把 SetFilePointerEx 当成天然可用：可用第 3 周的方法添加明确 offset/length 的 buffered IOCTL 做随机读写，或在官方测试框架中构造合法 IRP。之后真正磁盘设备需要完整的存储协议，不是本 RAM 例程。

### 调试
~~~text
bu CourseCtl!CtlReadWrite
g
~~~
命中后在 Locals/源码中查看 Irp、s；复制有效 IRP 地址（不是字面量）：
~~~text
!irp <当前有效 IRP 地址> 1
dt nt!_IRP <地址>
!devstack <设备对象地址>
~~~
完成后地址可能失效。不能在 g 后继续解引用已完成 IRP。

### 用例
| 情景 | 预期 |
|---|---|
| 0 长度 | 成功、0 字节（可能被系统提前完成） |
| offset 0, 6 字节 | 读写一致 |
| offset 65535, len 1 | 合法尾部 |
| offset 65535, len 2 | 拒绝 |
| offset -1 | 拒绝特殊/非法偏移（本模型仅接受显式非负偏移） |
| 两线程 | 各请求持锁操作，不出现越界 |

## 自测、验收
- IRP 的状态和当前层调用参数分别在哪？答：IoStatus 与 IO_STACK_LOCATION。
- ReadFile 是否永远只对应一次物理读？答：否，缓存、拆分、合并等会改变路径。
- [ ] 观察 READ 与 WRITE 的参数并正确完成请求。
- [ ] 列出正常和非法范围测试结果，含实际 offset。
- [ ] 能解释设备扩展为何比全局数据适合多设备。
- [ ] 能说明这个 RAM 控制设备与可挂载磁盘之间的差距。

参考：[I/O stack locations](https://learn.microsoft.com/windows-hardware/drivers/kernel/i-o-stack-locations) · [IoGetCurrentIrpStackLocation](https://learn.microsoft.com/windows-hardware/drivers/ddi/wdm/nf-wdm-iogetcurrentirpstacklocation)
