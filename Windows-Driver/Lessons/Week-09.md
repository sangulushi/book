# 第 9 周｜PnP、电源管理与 KMDF

[课程目录](README.md) · [上一周](Week-08.md) · [下一周](Week-10.md)

**课程 25–27，实验 L09 KmdfEcho。** 前面传统软件驱动教学可让你看清原理，但新设备需要参与设备安装、枚举、启动、停止及电源变化。KMDF 可管理大量通用状态。

## 25｜PnP 生命周期

~~~mermaid
stateDiagram-v2
    [*] --> Enumerated
    Enumerated --> Added: AddDevice/EvtDriverDeviceAdd
    Added --> Started: 启动/资源就绪
    Started --> Stopped: 停止或电源转换
    Stopped --> Started: 恢复
    Started --> Removed: 移除/意外移除
    Stopped --> Removed: 移除
    Removed --> [*]
~~~

这是简化图；Windows 有更细的状态和请求。总线枚举子设备并创建 PDO，PnP 管理器依据硬件 ID/兼容 ID 匹配 INF 与功能驱动，再建立设备栈。驱动映像可为多个实例服务；DriverEntry 一次加载，AddDevice 可能被调用多次。IRP_MJ_PNP 的 MinorFunction 指出启动、停止、移除等操作。移除过程必须协调未完成的请求，不能只处理 READ。

## 26｜设备电源和 remove lock
系统 S 状态与设备 D 状态是不同维度。D0 通常表示设备处于工作状态；较低电源状态可能不能提供正常 I/O。设备 D0 退出时禁止继续使用即将失效资源；恢复后重新准备或继续队列。意外移除要考虑硬件已经不可达。

传统 WDM PnP 驱动通过 IoInitializeRemoveLock、IoAcquireRemoveLock、IoReleaseRemoveLock、IoReleaseRemoveLockAndWait 等管理移除前 I/O 的生命期。每次成功 acquire 必须在相应完成/错误路径 release，tag 一致。最后的 remove 流程依正确设备模型等待引用归零，不在高 IRQL 或错误线程进行等待。实际 PnP 转发、资源和电源状态机复杂，使用官方模板，不把下面 KMDF 代码当 WDM PnP 例程。

## 27｜KMDF 对照 WDM
| WDM | KMDF 对应概念 |
|---|---|
| DRIVER_OBJECT 与 DriverEntry | WDFDRIVER、WdfDriverCreate |
| DEVICE_OBJECT / 扩展 | WDFDEVICE、对象 context |
| IRP 分发 | EvtIoRead/EvtIoWrite/EvtIoDeviceControl |
| IRP | WDFREQUEST |
| 手写队列与取消 | WDFQUEUE、框架队列/取消所有权协议 |
| IoCompleteRequest | WdfRequestComplete / WithInformation |

框架不是魔法：仍需检查状态、缓冲区、访问权限，遵守 IRQL，正确归还请求。框架中 request 的缓冲区只能在合法生命周期内使用。

## L09：KMDF IOCTL 示例
选择 KMDF Empty 模板（工具链匹配目标 OS），以官方 KMDF Echo 样例的匹配测试设备 INF/安装方式为基础，为教学项目建立独有硬件 ID、类定义和 ACL。非管理员拒绝控制接口访问的安全配置必须在 INF 的设备安全设置中完成并测试，而不是直接复用系统设备 GUID。此处 C 代码演示设备创建、接口和处理 IOCTL，需配套项目、INF/签名。

将 Week-03 的 CourseProtocol.h 放入项目。示例使用独立设备接口 GUID；应用通过 SetupDi 枚举接口路径（不是 Week-02 的 DOS 链接）。
~~~c
#include <ntddk.h>
#include <wdf.h>
#include "CourseProtocol.h"

DRIVER_INITIALIZE DriverEntry;
EVT_WDF_DRIVER_DEVICE_ADD CourseAdd;
EVT_WDF_IO_QUEUE_IO_DEVICE_CONTROL CourseIoctl;

static const GUID CourseInterface =
{0x701bcf6a,0x3e70,0x4c62,{0xaf,0x13,0x46,0xd9,0x5d,0x83,0x06,0x37}};

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject,
                     PUNICODE_STRING RegistryPath)
{
    WDF_DRIVER_CONFIG config;
    WDF_DRIVER_CONFIG_INIT(&config, CourseAdd);
    return WdfDriverCreate(DriverObject, RegistryPath,
             WDF_NO_OBJECT_ATTRIBUTES, &config, WDF_NO_HANDLE);
}
NTSTATUS CourseAdd(WDFDRIVER Driver, PWDFDEVICE_INIT Init)
{
    WDFDEVICE dev;
    WDF_IO_QUEUE_CONFIG queue;
    NTSTATUS status;
    UNREFERENCED_PARAMETER(Driver);
    WdfDeviceInitSetDeviceType(Init, FILE_DEVICE_UNKNOWN);
    status = WdfDeviceCreate(&Init, WDF_NO_OBJECT_ATTRIBUTES, &dev);
    if (!NT_SUCCESS(status)) return status;
    status = WdfDeviceCreateDeviceInterface(dev, &CourseInterface, NULL);
    if (!NT_SUCCESS(status)) return status;
    WDF_IO_QUEUE_CONFIG_INIT_DEFAULT_QUEUE(&queue, WdfIoQueueDispatchSequential);
    queue.EvtIoDeviceControl = CourseIoctl;
    return WdfIoQueueCreate(dev, &queue, WDF_NO_OBJECT_ATTRIBUTES, WDF_NO_HANDLE);
}
VOID CourseIoctl(WDFQUEUE Queue, WDFREQUEST Request,
                 size_t OutLen, size_t InLen, ULONG Code)
{
    NTSTATUS status;
    PVOID in = NULL, out = NULL;
    ADD_INPUT input;
    ADD_OUTPUT result;
    ULONG_PTR written = 0;
    UNREFERENCED_PARAMETER(Queue);
    UNREFERENCED_PARAMETER(OutLen);
    UNREFERENCED_PARAMETER(InLen);
    if (Code == IOCTL_COURSE_ADD) {
        status = WdfRequestRetrieveInputBuffer(Request, sizeof(input), &in, NULL);
        if (!NT_SUCCESS(status)) goto Done;
        RtlCopyMemory(&input, in, sizeof(input));
        status = WdfRequestRetrieveOutputBuffer(Request, sizeof(result), &out, NULL);
        if (!NT_SUCCESS(status)) goto Done;
        result.Sum = (LONGLONG)input.A + (LONGLONG)input.B;
        RtlCopyMemory(out, &result, sizeof(result));
        written = sizeof(result);
    } else if (Code == IOCTL_COURSE_VERSION) {
        ULONG v = 1;
        status = WdfRequestRetrieveOutputBuffer(Request, sizeof(v), &out, NULL);
        if (!NT_SUCCESS(status)) goto Done;
        RtlCopyMemory(out, &v, sizeof(v));
        written = sizeof(v);
    } else {
        status = STATUS_INVALID_DEVICE_REQUEST;
    }
Done:
    WdfRequestCompleteWithInformation(Request, status, written);
}
~~~
上面是同步请求处理，暂不实现异步取消。将来使用 WdfRequestMarkCancelableEx 时，完成前按所有权规则 Unmark；若返回 STATUS_CANCELLED，则取消回调负责对应路径，不能双重完成。框架自动取消尚在队列中的某些请求，不等于会自动中止任意后台操作。

### 安装、应用调用与观察
1. 阅读 [KMDF Echo Sample](https://learn.microsoft.com/en-us/samples/microsoft/windows-driver-samples/kmdf-echo-sample)，先按它的手册构建原样例，确认 PnP 安装调试工作正常。
2. 以独立 root-enumerated 教学设备实例安装自己的配套驱动包。安装工具随 OS/样例而异；pnputil 的 add-driver 可增加/匹配包，不必然创建不存在的设备实例。不要使用 sc create 代替 PnP 安装。
3. 用 SetupDiGetClassDevsW + SetupDiEnumDeviceInterfaces + SetupDiGetDeviceInterfaceDetailW 枚举上面的 GUID。第一遍查询 detail buffer 所需大小，第二遍取路径；正确设置 cbSize 并销毁设备信息集。用返回的 DevicePath 替换 L03 CreateFileW 的固定路径，再发送相同 IOCTL。读取接口列表时检查设备已启用。
4. WinDbg 对 CourseAdd/CourseIoctl 设置断点，观察 AddDevice 重复执行；检查正确设备栈。
5. 在关闭用户句柄之后，使用设备管理器对特定教学设备禁用、启用、卸载/重装（按样例手册）。确认请求失败可解释，不影响其他设备。使用样例中的 EvtDeviceD0Entry/D0Exit 记录休眠/恢复事件，不宣称上述简化 IOCTL 示例已处理所有电源策略。

## 自测与验收
- DriverEntry 是否等于设备 AddDevice？（不是，一个模块可为多个设备实例服务。）
- KMDF 请求完成后指针还能用吗？（不能假定仍有效。）
- 为什么 sc start 与 PnP 安装不等价？（设备枚举、INF 匹配、设备栈和电源管理需要 PnP 过程。）
- [ ] KMDF 与 WDM 执行同一 ADD/VERSION 请求，比较代码量和责任。
- [ ] 对测试实例观察至少一次禁用/启用或移除/安装。
- [ ] ACL、输入长度和返回数据验证通过。

参考：[KMDF Hello World](https://learn.microsoft.com/windows-hardware/drivers/gettingstarted/writing-your-first-driver) · [WdfIoQueueCreate](https://learn.microsoft.com/windows-hardware/drivers/ddi/wdfio/nf-wdfio-wdfioqueuecreate) · [Completing I/O requests](https://learn.microsoft.com/windows-hardware/drivers/wdf/completing-i-o-requests)
