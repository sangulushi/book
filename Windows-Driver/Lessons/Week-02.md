# 第 2 周｜设备对象与驱动生命周期

[课程目录](README.md) · [上一周](Week-01.md) · [下一周](Week-03.md)

**课程 04–06，实验 L02 ControlDevice。** 目标：应用程序能打开一个由驱动创建的控制设备，观察 CREATE、CLEANUP、CLOSE 的区别。

## 04｜对象模型

DRIVER_OBJECT 代表加载的驱动代码及入口；DEVICE_OBJECT 代表其提供的一个逻辑或物理设备实例；FILE_OBJECT 代表一次打开所形成的内核文件对象。句柄是进程中引用对象的编号，不是设备对象地址。

~~~mermaid
flowchart TD
    D["DRIVER_OBJECT: dispatch 表"] --> A["DEVICE_OBJECT A"]
    D --> B["DEVICE_OBJECT B"]
    A --> X["DeviceExtension A"]
    B --> Y["DeviceExtension B"]
    H["应用 HANDLE"] --> F["FILE_OBJECT"]
    F --> A
~~~

DeviceExtension 是 IoCreateDevice/IoCreateDeviceSecure 创建对象时分配的驱动自定义存储。例如设备大小、锁、下层设备对象指针、队列状态应按实例保存，而不是无条件写成全局变量。设备对象删除后其扩展不能继续访问。

## 05｜设备名称与安全访问

内核对象命名空间中的 \Device\CourseCtl 与 DOS 设备链接 \DosDevices\CourseCtl 不同。Win32 应用使用 "\\.\CourseCtl"（C/C++ 字符串中需转义）。PnP 驱动优先 IoRegisterDeviceInterface/WdfDeviceCreateDeviceInterface + SetupDi 枚举设备接口；传统教学控制设备用命名对象和符号链接。

命名控制对象必须有访问控制。这里用 IoCreateDeviceSecure，SDDL 仅允许 SYSTEM 与管理员完全访问，FILE_DEVICE_SECURE_OPEN 将设备安全检查应用到相对路径打开等情形。自定义类 GUID 专用，不能借用现有系统类 GUID。**设备接口不是授权本身**，驱动要继续检查 IOCTL 的访问位、长度和操作范围。

## 06｜CREATE、CLEANUP、CLOSE 及清理

| IRP | 时机 | 典型职责 |
|---|---|---|
| CREATE | CreateFile 打开设备/文件对象 | 验证打开条件，初始化每次打开的数据 |
| CLEANUP | 对应文件对象的最后一个句柄关闭 | 停止该打开实例关联的 I/O、取消请求 |
| CLOSE | 文件对象最后引用释放 | 释放剩余文件对象相关资源 |

CREATE/CLOSE 不等于加载/卸载。用户复制句柄或内核存在额外引用时，CLEANUP 与 CLOSE 可能不是紧接着执行。卸载前必须确认没有尚在使用的请求、工作线程及对象。

## L02 完整教学驱动：CourseCtl.c
在第 1 周工程副本中将项目/输出名称改为 CourseCtl，使用以下 C 文件替换 Hello.c。链接器输入加入 Wdmsec.lib；测试环境使用自己的签名流程。

~~~c
#include <ntddk.h>
#include <wdmsec.h>

DRIVER_INITIALIZE DriverEntry;
DRIVER_UNLOAD CtlUnload;
DRIVER_DISPATCH CtlOpenClose, CtlUnsupported;

static UNICODE_STRING gLink =
    RTL_CONSTANT_STRING(L"\\DosDevices\\CourseCtl");

/* 课程教学专用 GUID */
static const GUID gClassGuid =
    {0x54141f37,0x1d05,0x476d,
     {0x98,0x91,0xb6,0x6e,0xfb,0x5d,0x89,0x20}};

typedef struct _DEVICE_CONTEXT {
    ULONG Version;
} DEVICE_CONTEXT;

NTSTATUS Finish(PIRP Irp, NTSTATUS Status, ULONG_PTR Bytes)
{
    Irp->IoStatus.Status = Status;
    Irp->IoStatus.Information = Bytes;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return Status;  /* 从此不得访问 Irp */
}

NTSTATUS CtlUnsupported(PDEVICE_OBJECT DeviceObject, PIRP Irp)
{
    UNREFERENCED_PARAMETER(DeviceObject);
    return Finish(Irp, STATUS_INVALID_DEVICE_REQUEST, 0);
}

NTSTATUS CtlOpenClose(PDEVICE_OBJECT DeviceObject, PIRP Irp)
{
    PIO_STACK_LOCATION s = IoGetCurrentIrpStackLocation(Irp);
    UNREFERENCED_PARAMETER(DeviceObject);
    DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_ERROR_LEVEL,
               "[Ctl] Major=%02X\n", (ULONG)s->MajorFunction);
    return Finish(Irp, STATUS_SUCCESS, 0);
}

VOID CtlUnload(PDRIVER_OBJECT DriverObject)
{
    IoDeleteSymbolicLink(&gLink);
    if (DriverObject->DeviceObject)
        IoDeleteDevice(DriverObject->DeviceObject);
}

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject,
                     PUNICODE_STRING RegistryPath)
{
    UNICODE_STRING name = RTL_CONSTANT_STRING(L"\\Device\\CourseCtl");
    UNICODE_STRING sddl =
        RTL_CONSTANT_STRING(L"D:P(A;;GA;;;SY)(A;;GA;;;BA)");
    PDEVICE_OBJECT device = NULL;
    NTSTATUS status;
    ULONG i;

    UNREFERENCED_PARAMETER(RegistryPath);
    for (i=0; i<=IRP_MJ_MAXIMUM_FUNCTION; ++i)
        DriverObject->MajorFunction[i] = CtlUnsupported;
    DriverObject->MajorFunction[IRP_MJ_CREATE] = CtlOpenClose;
    DriverObject->MajorFunction[IRP_MJ_CLEANUP] = CtlOpenClose;
    DriverObject->MajorFunction[IRP_MJ_CLOSE] = CtlOpenClose;
    DriverObject->DriverUnload = CtlUnload;

    status = IoCreateDeviceSecure(DriverObject, sizeof(DEVICE_CONTEXT),
              &name, FILE_DEVICE_UNKNOWN, FILE_DEVICE_SECURE_OPEN,
              FALSE, &sddl, &gClassGuid, &device);
    if (!NT_SUCCESS(status))
        return status;

    ((DEVICE_CONTEXT*)device->DeviceExtension)->Version = 1;
    device->Flags |= DO_BUFFERED_IO;
    status = IoCreateSymbolicLink(&gLink, &name);
    if (!NT_SUCCESS(status)) {
        IoDeleteDevice(device);
        return status;
    }
    device->Flags &= ~DO_DEVICE_INITIALIZING;
    return STATUS_SUCCESS;
}
~~~

解释：IoCreateDeviceSecure 最后一个参数返回设备对象；DO_BUFFERED_IO 用于此设备 READ/WRITE 缓冲方式，不决定所有 IOCTL 方法；完成初始化后清除 DO_DEVICE_INITIALIZING。设备完成初始化之前不能对外提供未初始化状态。这里没有挂起请求或后台资源，简化卸载是有前提的。

## L02 客户端：OpenCtl.cpp
建立普通 Console Application（C++），x64，使用管理员身份在 VM 中运行。
~~~cpp
#include <windows.h>
#include <iostream>
int main()
{
    HANDLE h = CreateFileW(L"\\\\.\\CourseCtl",
        GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        std::cerr << "CreateFile failed: " << GetLastError() << "\n";
        return 1;
    }
    std::cout << "Opened. Press Enter to close.\n";
    std::cin.get();
    CloseHandle(h);
}
~~~

按第 1 周步骤以 CourseCtl 为服务名加载。调试端：
~~~text
bu CourseCtl!CtlOpenClose
g
~~~
打开后通过断点观察 s->MajorFunction，未打开时不应有该应用触发的 CREATE。按 Enter 关闭，日志通常有 00（CREATE）、12（CLEANUP）、02（CLOSE），它们是十六进制。不要把十六进制的 12 当十进制 12。打开句柄尚存在时不要尝试强制卸载。测试普通用户拒绝访问、合法管理员打开、关闭后停止及删除服务。

### WinDbg 对象实验
~~~text
!drvobj \Driver\CourseCtl 7
!devobj \Device\CourseCtl
~~~
第二条如果当前扩展版本不能通过名称解析对象，使用 !drvobj 列出的设备对象地址。DeviceExtension 地址可通过 dt 展示。

## 自测与验收
- 为什么一个 DRIVER_OBJECT 对应多个 DEVICE_OBJECT？（代码可服务多个设备实例。）
- 符号链接是把 SYS 复制到 DOS 吗？（否，建立名称解析。）
- CLEANUP 与 CLOSE 能否假定总在同一线程？（不能。）
- [ ] 管理员可打开，非授权用户拒绝；不存在时客户端报告错误。
- [ ] 能独立修改设备名，同时修改客户端路径；正确处理初始化失败。
- [ ] 跟踪 CREATE/CLEANUP/CLOSE，关闭所有句柄并成功清理。

参考：[设备对象的 SDDL](https://learn.microsoft.com/windows-hardware/drivers/kernel/sddl-for-device-objects) · [内核 DDI](https://learn.microsoft.com/windows-hardware/drivers/ddi/_kernel/)
