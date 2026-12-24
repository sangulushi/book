# 第 3 周｜DeviceIoControl 与 IOCTL

[课程目录](README.md) · [上一周](Week-02.md) · [下一周](Week-04.md)

**课程 07–09，实验 L03 IoctlEcho。** 把驱动视作一个有明确消息格式的服务，对比网络协议，区别是这里经过内核 I/O 管理器。

## 07｜从 DeviceIoControl 到分发函数

~~~mermaid
sequenceDiagram
    participant U as C++ 应用
    participant I as I/O 管理器
    participant D as CourseCtl
    U->>I: DeviceIoControl(h, code, input, output)
    I->>D: IRP_MJ_DEVICE_CONTROL
    D->>D: 按 IoControlCode 选择功能
    D->>I: IoCompleteRequest
    I-->>U: BOOL / bytesReturned / GetLastError
~~~

CTL_CODE(DeviceType, Function, Method, Access) 组合一个 32 位编号。自定义 Function 使用 0x800–0xFFF，设备类型要与设备对象一致；METHOD 表示缓冲传输规则；Access 表示打开句柄必须拥有的访问权。IOCTL 不是任意驱动函数地址，也不是网络端口。

## 08｜四种缓冲方法

| Method | 输入 | 第二个缓冲区 | 注意 |
|---|---|---|---|
| METHOD_BUFFERED | SystemBuffer | 同一个 SystemBuffer | 输入先读出再写结果；长度分别校验 |
| METHOD_IN_DIRECT | SystemBuffer | MDL 描述可读缓冲 | 第二缓冲通常向设备提供输入 |
| METHOD_OUT_DIRECT | SystemBuffer | MDL 描述可写缓冲 | 第二缓冲通常用于设备输出 |
| METHOD_NEITHER | Type3InputBuffer | Irp->UserBuffer | 原始用户虚拟地址，上下文、探测、异常、生命周期极复杂 |

IOCTL 的 Direct 方法不是指整个 IRP 的所有参数都直接访问。对于 ReadFile/WriteFile，DO_BUFFERED_IO 与 DO_DIRECT_IO 等设备标记通常决定 I/O 缓冲策略，与 IOCTL 自身的 Method 位不同。优先用 BUFFERED 实现小型控制消息。

## 09｜请求完成与协议结构
NTSTATUS 是内核状态，不是 BOOL。NT_SUCCESS(status) 按状态值判断；STATUS_PENDING 表示尚未最终完成。IoStatus.Information 对此类请求表示实际返回字节数；不是缓冲区总容量，未初始化数据不能返回给应用。IoCompleteRequest 以后不得继续解引用 IRP。

共同头文件 CourseProtocol.h（应用和驱动均在各自系统头文件后 include）：
~~~c
#pragma once
#define IOCTL_COURSE_ADD \
    CTL_CODE(FILE_DEVICE_UNKNOWN, 0x800, METHOD_BUFFERED, \
             FILE_READ_ACCESS | FILE_WRITE_ACCESS)
#define IOCTL_COURSE_VERSION \
    CTL_CODE(FILE_DEVICE_UNKNOWN, 0x801, METHOD_BUFFERED, FILE_READ_ACCESS)

typedef struct _ADD_INPUT {
    LONG A;
    LONG B;
} ADD_INPUT;
typedef struct _ADD_OUTPUT {
    LONGLONG Sum;
} ADD_OUTPUT;
~~~
LONG 始终为 32 位有符号 Windows 类型；LONGLONG 为 64 位。不要使用裸指针、std::string、size_t 等跨用户与内核边界作为持久协议结构。复杂格式增加版本、总长度和保留字段；约定序列化和字节序，检查结构大小，不盲目 #pragma pack(1)。

## L03 驱动增量
在第 2 周 CourseCtl.c 中 include CourseProtocol.h，定义并注册新分发函数（保持其他代码及设备权限不变）。

~~~c
#include "CourseProtocol.h"
DRIVER_DISPATCH CtlDeviceControl;

NTSTATUS CtlDeviceControl(PDEVICE_OBJECT DeviceObject, PIRP Irp)
{
    PIO_STACK_LOCATION s = IoGetCurrentIrpStackLocation(Irp);
    ULONG code = s->Parameters.DeviceIoControl.IoControlCode;
    ULONG inLen = s->Parameters.DeviceIoControl.InputBufferLength;
    ULONG outLen = s->Parameters.DeviceIoControl.OutputBufferLength;
    PVOID buf = Irp->AssociatedIrp.SystemBuffer;
    ADD_INPUT input;
    ADD_OUTPUT output;
    ULONG version = 1;
    UNREFERENCED_PARAMETER(DeviceObject);

    switch (code) {
    case IOCTL_COURSE_ADD:
        if (!buf || inLen < sizeof(input) || outLen < sizeof(output))
            return Finish(Irp, STATUS_BUFFER_TOO_SMALL, 0);
        RtlCopyMemory(&input, buf, sizeof(input));
        output.Sum = (LONGLONG)input.A + (LONGLONG)input.B;
        RtlCopyMemory(buf, &output, sizeof(output));
        return Finish(Irp, STATUS_SUCCESS, sizeof(output));
    case IOCTL_COURSE_VERSION:
        if (!buf || outLen < sizeof(version))
            return Finish(Irp, STATUS_BUFFER_TOO_SMALL, 0);
        RtlCopyMemory(buf, &version, sizeof(version));
        return Finish(Irp, STATUS_SUCCESS, sizeof(version));
    default:
        return Finish(Irp, STATUS_INVALID_DEVICE_REQUEST, 0);
    }
}
~~~
在 DriverEntry 设置 MajorFunction 的位置添加：
~~~c
DriverObject->MajorFunction[IRP_MJ_DEVICE_CONTROL] = CtlDeviceControl;
~~~
必须在函数定义可见（含声明）后注册。计算前转成 LONGLONG 避免两次 LONG 相加溢出，再写回同一个缓冲区。此 IOCTL 访问位要求 GENERIC_READ | GENERIC_WRITE。

## L03 客户端
~~~cpp
#include <windows.h>
#include <winioctl.h>
#include <iostream>
#include "CourseProtocol.h"

int main() {
    HANDLE h = CreateFileW(L"\\\\.\\CourseCtl",
        GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        std::cerr << GetLastError() << "\n"; return 1;
    }
    ADD_INPUT input{100, 23};
    ADD_OUTPUT output{};
    DWORD bytes = 0;
    BOOL ok = DeviceIoControl(h, IOCTL_COURSE_ADD,
        &input, sizeof input, &output, sizeof output, &bytes, nullptr);
    int result = 1;
    if (ok && bytes == sizeof output) {
        std::cout << "Sum=" << output.Sum << ", bytes=" << bytes << "\n";
        result = 0;
    } else if (!ok) {
        std::cerr << "IOCTL failed: " << GetLastError() << "\n";
    } else {
        std::cerr << "Unexpected returned length\n";
    }
    CloseHandle(h);
    return result;
}
~~~
预期 Sum=123, bytes=8。注意成功时不依赖 GetLastError，其值只在 API 文档要求时才有意义。

### 实验步骤
1. 关闭客户端、停止旧驱动；覆盖为新签名版本后重新加载，确保 PDB 与 SYS 同一构建。
2. 在 WinDbg 输入 bu CourseCtl!CtlDeviceControl，g，运行客户端。检查 s->MajorFunction（IRP_MJ_DEVICE_CONTROL 通常为 0x0E）、code、inLen/outLen、buf。
3. 测正常输入；将输入长度改成 1、输出长度改成 1；构造未实现的自定义 IOCTL；检查失败返回。将输入改成 INT32_MAX 和 INT32_MAX，结果应为 4294967294。
4. 用仅 GENERIC_READ 的句柄尝试 ADD，验证 I/O 管理器的访问检查。用 VERSION 测只读操作。
5. 通过循环进行 100 次 ADD，确认结果一致；关闭后卸载。

## 思考与作业
- 为什么不能直接在应用 GetProcAddress 调用任意 SYS 函数？（地址空间、权限、ABI 和调用机制不同。）
- 为什么 InputBufferLength 与 OutputBufferLength 分开看？（输入/输出语义不同，即使共享一个系统缓冲区。）
- 为什么读完 input 才写 output？（防止覆盖输入。）
- [ ] 自己实现 VERSION 的客户端及一个新安全 IOCTL，例如乘积 64 位返回。
- [ ] 所有长度错误都失败且不返回未初始化数据。
- [ ] 能画出完整的用户态 → IRP → 完成链路。

参考：[IOCTL 缓冲区描述](https://learn.microsoft.com/windows-hardware/drivers/kernel/buffer-descriptions-for-i-o-control-codes) · [Direct I/O](https://learn.microsoft.com/windows-hardware/drivers/kernel/using-direct-i-o)
