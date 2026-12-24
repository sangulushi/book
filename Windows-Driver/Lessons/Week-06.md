# 第 6 周｜异步 I/O、请求队列与取消

[课程目录](README.md) · [上一周](Week-05.md) · [下一周](Week-07.md)

**课程 16–18，实验 L06 AsyncRead。** 为什么磁盘请求可以等待网络数据而不阻塞整个系统？关键是让请求挂起，由其他执行上下文完成，且取消与正常完成要严格协调。

## 16｜同步调用和异步完成
用户线程调用同步 ReadFile 时可以等待；内核设备栈仍可能将 IRP 异步挂起。Overlapped I/O 则允许应用先返回处理别的事情。不能说同步 ReadFile 一定对应同步驱动。

~~~mermaid
sequenceDiagram
    participant A as App
    participant D as Dispatch
    participant Q as Pending Queue
    participant W as Worker
    A->>D: Read
    D->>Q: 入队
    D-->>A: Pending（异步接口）
    W->>Q: 取出请求
    W->>W: 读取或等待外部数据
    W-->>A: 完成/取消/失败
~~~

IoMarkIrpPending 用于遵守 WDM 挂起约定；驱动返回 STATUS_PENDING 不代表结果为成功。排队时先标记 pending，随后发布请求给其他线程，避免请求被另一个线程立即完成后再访问它。框架可能负责某些标记动作，按对应接口规则。

## 17｜队列和执行上下文
一个真实异步请求必须明确所有者：队列负责取消尚未取走的请求；工作者取走后负责处理进行中请求；完成路径只能有一个获胜者。

IoCsq 是 WDM 提供的取消安全队列框架：
| API | 作用 |
|---|---|
| IoCsqInitialize / Ex | 注册插入、删除、遍历、加解锁、取消完成等回调 |
| IoCsqInsertIrp / Ex | 交给受管理队列（不要再直接访问发布后的 IRP） |
| IoCsqRemoveNextIrp | 原子地从队列取得匹配请求 |
| IoCsqRemoveIrp | 按预先维护的 context 取出特定请求 |
| Cleanup | 按 FileObject 清理排队请求 |
取出之后不再受 CSQ 的排队取消保护，需要为正在处理的操作另行设计取消/停止协议或采用框架支持的取消机制。不要尝试用一个全局 bool 取代队列所有权。

## 18｜取消、超时与停止

~~~mermaid
stateDiagram-v2
    [*] --> Queued
    Queued --> Running: Worker wins dequeue
    Queued --> Cancelled: Cancel wins dequeue
    Running --> Completed: 正常或错误完成
    Running --> Cancelled: 协作取消并收尾
    Completed --> [*]
    Cancelled --> [*]
~~~

异步请求有三个期限：网络单次超时、整个读取请求截止时间、服务退出的停止期限。不能无限重试。退出应先拒绝新请求，再取消/排空已排队请求，通知并等待工作线程在 PASSIVE_LEVEL 结束，确认引用和资源清理后才能卸载。系统取消是竞态，CancelIoEx 成功表示提出取消，不保证最终一定为 ERROR_OPERATION_ABORTED。

## L06：使用微软 Cancel-Safe IRP Queue 样例

参考官方 [Cancel-Safe IRP Queue Sample](https://learn.microsoft.com/en-us/samples/microsoft/windows-driver-samples/cancel-safe-irp-queue-sample/) 与 [cancel.c](https://github.com/microsoft/Windows-driver-samples/blob/main/general/cancel/sys/cancel.c)。源码包含完整队列、锁和清理流程，避免初学者照抄不完整的取消函数导致蓝屏。

1. 获取与工具链匹配的样例版本，单独建工程 Debug x64，读 README 和样例测试程序。找到设备路径、READ 分发、IoCsq 初始化、取消回调、取出 IRP 和完成位置。
2. 在每个位置增加短日志：请求编号、事件（enqueue/dequeue/cancel/complete）、长度、NTSTATUS。编号保存在可靠的请求上下文中，不能在完成后取 IRP 生成编号。保持锁内日志最少。
3. 运行样例自带多线程测试。修改样例中的模拟完成间隔（例如 200–500 ms，按该版本真实定时逻辑修改），使取消路径容易出现。
4. 用以下用户态测试模式替换设备名称为样例真实路径；每次使用独立 OVERLAPPED 与缓冲区。只测试自己控制的、预期支持异步的设备。

~~~cpp
#include <windows.h>
#include <iostream>
int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "usage: AsyncTest \\\\.\\SampleDevice\n"; return 1;
    }
    HANDLE d = CreateFileA(argv[1], GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
        FILE_FLAG_OVERLAPPED, nullptr);
    if (d == INVALID_HANDLE_VALUE) {
        std::cerr << GetLastError() << "\n"; return 1;
    }
    OVERLAPPED ov{};
    ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!ov.hEvent) { CloseHandle(d); return 1; }
    unsigned char data[64]{};
    DWORD bytes = 0;
    BOOL ok = ReadFile(d, data, sizeof data, nullptr, &ov);
    if (!ok) {
        DWORD err = GetLastError();
        if (err == ERROR_IO_PENDING) {
            DWORD w = WaitForSingleObject(ov.hEvent, 100);
            if (w != WAIT_OBJECT_0) {
                if (!CancelIoEx(d, &ov)) {
                    DWORD cancelErr = GetLastError();
                    if (cancelErr != ERROR_NOT_FOUND)
                        std::cerr << "cancel error=" << cancelErr << "\n";
                }
            }
            // 必须等最终完成，确保 ov 和 data 仍然有效。
            // 若此处迟迟不返回，是实验驱动需调试的缺陷。
            ok = GetOverlappedResult(d, &ov, &bytes, TRUE);
        } else {
            SetLastError(err);
        }
    } else {
        ok = GetOverlappedResult(d, &ov, &bytes, FALSE);
    }
    if (ok) std::cout << "completed bytes=" << bytes << "\n";
    else std::cout << "final error=" << GetLastError() << "\n";
    CloseHandle(ov.hEvent);
    CloseHandle(d);
}
~~~

Win32 取消后不能提前销毁栈上的 ov/buffer，最终等待旨在保证资源有效；不要把应用侧 100 ms 的取消时限说成内核必然已超时。内核故障可能使应用无法结束，应使用调试器与 VM 快照恢复，不强行释放被使用的内存。

5. 对取出请求后的工作过程设计在限定期限内检查停止和取消（若样例没有运行中取消机制，不宣称自带支持）。在官方 CSQ 模板上实现期限失败需要明确取出后的所有权，不直接将已出队 IRP 交给另一个完成线程。
6. WinDbg 对入队、取出、取消完成、最终完成设置断点。观察 !irp 只针对活跃请求。完成一次后移除日志关联，不再访问它。

### 期望用例
| 条件 | 合法结果 |
|---|---|
| 正常等待 | 数据或明确错误 |
| 排队取消 | ERROR_OPERATION_ABORTED（若取消获胜） |
| 完成与取消交错 | 成功或取消之一 |
| 模拟读取超时 | 超时/明确错误，无无限重试 |
| 关闭句柄 | 排队请求清理、已运行请求收尾 |
| 停止 | 拒绝新请求、排空、资源释放 |

## 自测
- STATUS_PENDING 能否用于已完成请求后假装挂起？（否；生命周期协议必须一致。）
- CancelIoEx 后为什么不能马上 delete 缓冲区？（请求可能仍在进行。）
- 为什么不在 dispatch 中 Sleep 等网络？（内核上下文和 IRQL 不一定允许，阻塞路径易产生依赖死锁。）
- [ ] 至少一百次请求，覆盖正常、取消和重叠操作。
- [ ] 每个入队请求最终只有一个完成事件，记录计数。
- [ ] 画出停止顺序，解释正在处理的取消必须额外设计。

参考：[Cancel-safe IRP queues](https://learn.microsoft.com/windows-hardware/drivers/kernel/cancel-safe-irp-queues) · [Canceling IRPs](https://learn.microsoft.com/windows-hardware/drivers/kernel/canceling-irps)
