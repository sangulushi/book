# 第 5 周｜上层驱动、下层驱动和 IRP 转发

[课程目录](README.md) · [上一周](Week-04.md) · [下一周](Week-06.md)

**课程 13–15，实验 L05 TwoLayerLab。** 这是本课程的关键转折：从一个驱动处理请求，到多个设备对象按规则协作。

## 13｜设备树与设备栈
PnP（Plug and Play）管理器处理设备枚举、配置、启动和移除。设备树表达父子关系（例如 PCI 总线上的设备）；设备栈表达同一设备的 I/O 层次。

~~~mermaid
flowchart TD
    A["I/O 管理器 / 上层调用者"] --> U["Upper Filter DO"]
    U --> F["FDO：功能驱动"]
    F --> L["Lower Filter DO"]
    L --> P["PDO：父总线枚举的设备"]
~~~

PDO 一般由总线驱动代表子设备建立；功能驱动在 AddDevice/相应框架回调创建 FDO，附加到栈；过滤器可以位于某些层。并不是所有请求都跑到底，也不是所有 Windows 驱动之间只有一个栈。文件系统栈、卷栈、磁盘栈可能交互，驱动可以创建额外 IRP。不要把物理设备对象理解成「物理设备驱动」这个固定类别。

当你看到代码中的 DeviceExtension->LowerDeviceObject，这通常是该实例保存的下一层对象地址。IoCallDriver 根据目标 DeviceObject 与请求的主功能码进入对应分发函数，而不是按照 .sys 文件名搜索函数。

## 14｜IoCallDriver 与参数复制

WDM 典型透明转发片段（不是独立可加载驱动，调用前已按目标模型管理下层对象引用和设备移除）：

~~~c
NTSTATUS ForwardOnly(PDEVICE_OBJECT Lower, PIRP Irp)
{
    IoSkipCurrentIrpStackLocation(Irp);
    return IoCallDriver(Lower, Irp);
}
~~~

IoSkipCurrentIrpStackLocation 调整栈位置，使下层使用当前 slot 的参数；不设置本层完成例程，不修改共享 Parameters，不用于已经由本层挂起、需要正确传播 pending 的情况。IoCallDriver 可能同步完成请求、也可能返回 STATUS_PENDING。**调用后不要读写 IRP，除非有明确的所有权协议。**

需要下层处理后回调，先复制参数，再注册完成函数：
~~~c
IO_COMPLETION_ROUTINE ObserveCompletion;

NTSTATUS ObserveCompletion(PDEVICE_OBJECT DeviceObject,
                           PIRP Irp, PVOID Context)
{
    UNREFERENCED_PARAMETER(DeviceObject);
    UNREFERENCED_PARAMETER(Context);
    DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_INFO_LEVEL,
               "[Upper] complete status=%08X bytes=%Iu\n",
               (ULONG)Irp->IoStatus.Status, Irp->IoStatus.Information);
    if (Irp->PendingReturned)
        IoMarkIrpPending(Irp);
    return STATUS_CONTINUE_COMPLETION;
}

NTSTATUS ForwardObserve(PDEVICE_OBJECT Self, PDEVICE_OBJECT Lower,
                        PIRP Irp)
{
    NTSTATUS status;
    IoCopyCurrentIrpStackLocationToNext(Irp);
    status = IoSetCompletionRoutineEx(Self, Irp, ObserveCompletion,
                                     NULL, TRUE, TRUE, TRUE);
    if (!NT_SUCCESS(status)) {
        Irp->IoStatus.Status = status;
        Irp->IoStatus.Information = 0;
        IoCompleteRequest(Irp, IO_NO_INCREMENT);
        return status;
    }
    return IoCallDriver(Lower, Irp);
}
~~~
这两个 helper 仅展示转发规则；真实 PnP 过滤器还要配套 remove lock、设备引用、PnP/Power 和卸载管理。IoSetCompletionRoutineEx 保证相应完成回调执行前不会卸载注册它的驱动，设置成功后必须将 IRP 送下，不能用它代替设备生命周期管理。对于需要释放 remove lock 的路径，在完成例程做配套释放（或设置失败路径释放）。完成例程及上下文必须满足可能在 DISPATCH_LEVEL 执行的约束。

## 15｜完成向上返回，不是返回值一路传递

~~~mermaid
sequenceDiagram
    participant U as Upper
    participant L as Lower
    participant I as I/O Manager
    U->>L: IoCallDriver
    L-->>U: STATUS_PENDING（也可能同步完成）
    Note over L: 稍后处理
    L->>I: IoCompleteRequest
    I->>U: ObserveCompletion
    U-->>I: STATUS_CONTINUE_COMPLETION
    I-->>I: 最终通知请求方
~~~

- 完成例程参数的 IoStatus 是下层完成的状态，可以在所有权允许且有充分理由时调整。
- STATUS_MORE_PROCESSING_REQUIRED 让完成过程停在当前层，后续必须按原请求/自建 IRP 的规则完成或释放，不能随意返回此值导致泄漏。
- 对本层创建的 IRP，释放与原始 IRP 的完成责任不同；不要把 IoAllocateIrp 创建的 IRP 当系统原始 IRP 直接套用。
- 同步返回前已执行完成例程也是合法路径，绝不能默认回调一定“以后才运行”。

## L05：受控双层设备实验
使用微软 [Toaster Sample Driver](https://learn.microsoft.com/en-us/samples/microsoft/windows-driver-samples/toaster-sample-driver/) 的假想 toaster 总线、功能驱动及过滤器作为可依赖的 PnP 基础，而不是手工挂载系统磁盘。源码目录 general/toaster/toastdrv，按选定版本 README 的安装顺序与 INF 说明。现代主分支不保证 VS2019/Win7 可构建，选匹配的归档版本。

步骤：
1. 在 VM 快照中仅安装样例的测试总线、示例子设备及匹配的功能驱动，记录实例 ID。使用样例自带枚举工具建立测试设备。
2. 按该样例过滤 INF/安装指南给这个测试设备配置过滤器。不可把过滤器注册为磁盘或所有设备的类过滤器。
3. 先不改变请求内容，只在对应 READ/DEVICE_CONTROL 入口与完成回调打印 MajorFunction、请求 ID/IRP 地址、状态和长度。对 KMDF 示例观察 WdfRequestSend 与其完成回调的对应关系；上面的 WDM helper 作为原理对照，不直接插入框架。
4. 用样例自带客户端发 I/O；再测试未知控制码或样例支持的故障路径。记录同步和挂起的区别。如果选定样例不产生 pending，下一周专门验证。
5. WinDbg 用设备对象地址执行：
~~~text
!drvobj <样例驱动名> 7
!devstack <具体设备对象地址>
!irp <仍有效的 IRP 地址> 1
~~~
在实际符号名对应的分发/完成函数设置 bu（用 x 模块!*Completion* 查找）。分别记录上层、下层、完成回调的调用栈。
6. 按 PnP 样例卸载步骤移除过滤器和子设备、总线，确认测试设备行为恢复；必要时回滚快照。

记录表（不是预设实测数据）：
| 请求 | 上层入口 | 下层入口 | 完成状态 | 完成次数 |
|---|---|---|---|---|
| 成功控制请求 | 待记录 | 待记录 | 待记录 | 1 |
| 非法控制码 | 待记录 | 待记录 | 合法错误 | 1 |
| 异步请求 | 待第 6 周 | 待记录 | 成功/取消 | 1 |

## 自测与验收
- IoCopyCurrentIrpStackLocationToNext 复制数据本身吗？（否，主要复制请求参数。）
- IoCallDriver 返回 STATUS_PENDING 是否表示错误？（否，尚未结束。）
- 哪些路径要调用 IoCompleteRequest？（拥有请求最终完成责任的路径；不能转发后又无条件完成。）
- [ ] 用 WinDbg 看见至少两层对象，区分 PDO/FDO/过滤对象。
- [ ] 画出同步完成与异步完成时序，解释 pending 传播和请求所有权。
- [ ] 能说明真实过滤驱动还需 PnP、电源与引用管理。

参考：[IRP 向下传递](https://learn.microsoft.com/windows-hardware/drivers/kernel/passing-irps-down-the-driver-stack) · [完成例程](https://learn.microsoft.com/windows-hardware/drivers/kernel/implementing-an-iocompletion-routine) · [IoSkipCurrentIrpStackLocation](https://learn.microsoft.com/windows-hardware/drivers/ddi/wdm/nf-wdm-ioskipcurrentirpstacklocation)
