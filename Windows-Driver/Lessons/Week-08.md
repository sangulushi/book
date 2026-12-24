# 第 8 周｜IRQL、内核线程与并发

[课程目录](README.md) · [上一周](Week-07.md) · [下一周](Week-09.md)

**课程 22–24，实验 L08 ConcurrentQueue。** 本周将解决驱动线程什么时候可以等待、队列该怎么保护，以及为什么简单的 while 等待不可靠。

## 22｜IRQL 基本规则

| IRQL | 常见位置（不绝对） | 注意 |
|---|---|---|
| PASSIVE_LEVEL | DriverEntry、许多普通分发、系统线程、工作项 | 许多可能阻塞的 API 要求此级别及适当上下文 |
| APC_LEVEL | 某些文件系统/同步路径 | 部分 API 受限制；按文档 |
| DISPATCH_LEVEL | DPC、持普通自旋锁区域、某些完成例程 | 不执行阻塞等待、不访问分页数据 |
| DIRQL | 硬件 ISR | 极短、设备特定中断工作 |

IRQL 是每 CPU 上的优先级和可执行约束；不是进程权限，也不是用于替代锁的全局保护。每个 DDI 的 Requirements/IRQL 要查文档。对预期只能在低 IRQL 运行的代码加 PAGED_CODE 等调试检查（它不是让任意代码自动变安全）。

~~~c
DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_INFO_LEVEL,
           "IRQL=%lu\n", (ULONG)KeGetCurrentIrql());
~~~
在 WinDbg 当前目标 CPU 断下后用 !irql 辅助检查（断点时状态需结合上下文解释）。

## 23｜ISR、DPC、工作项与系统线程
硬件中断处理程序（ISR）先确认并快速处理设备中断，常把后续工作交给 DPC。DPC 运行在 DISPATCH_LEVEL，进一步需要阻塞操作时将工作送到受支持的 PASSIVE_LEVEL 上下文，例如有限的工作项或独立系统线程。网络取块不应在自旋锁/DPC 中同步等待。

工作项可用于短而有限的操作；不要长期阻塞共享系统 worker 池。系统线程 PsCreateSystemThread 的退出需要协调停止信号与句柄/线程引用，等待结束后再释放其上下文。不要只设置一个全局停止变量就返回卸载。

## 24｜同步原语及竞态

| 原语 | 用途与限制 |
|---|---|
| KSPIN_LOCK | 短时间保护非分页共享状态；持锁不等待 |
| KMUTEX/FAST_MUTEX | 适用允许等待的线程上下文，注意 API 调整 IRQL 的规则 |
| KEVENT | 发布“某条件可能变化”的通知；唤醒后重新检查谓词 |
| InterlockedIncrement 等 | 单个计数原子更新，不自动保护复合状态 |
| Remove lock | 防止移除时资源尚被 I/O 使用；不是互斥锁 |

以下只保护计数，不做耗时操作：
~~~c
KIRQL old;
KeAcquireSpinLock(&ctx->Lock, &old);
ctx->QueuedCount++;
KeReleaseSpinLock(&ctx->Lock, old);
/* 耗时的工作在安全上下文执行，不在这个锁区域。 */
~~~
不要在锁外先判断 QueueCount 未满、再在另一个锁区域无条件插入；多个线程可能同时通过检查。应把检查与变更作为同一临界区，或采用框架的队列约束。请求完成通常移出锁区域；IoCompleteRequest 时不能持有自旋锁。

## L08：在 L06 取消安全队列上做并发实验
原型设计：总队列容量例如 128，请求超时设 2 秒（仅教学参数）。使用已验证的 CSQ/框架管理取消；将主动执行阶段的请求所有权与取消协议单独明确。设计停止顺序：
~~~text
OPEN -> STOPPING -> STOPPED
1. 锁内切换到 STOPPING，拒绝新请求
2. 取消/取走并完成排队请求（通过 CSQ 的 API）
3. 唤醒工作者，进行中的请求在期限内收尾
4. 在合法线程上下文等待工作者退出与引用释放
5. 清理队列、计数、设备对象
~~~

必要时一个带锁原子的总 in-flight 计数，所有入队成功路径与最终完成路径配对更新；在 API 可能立即完成时不要事后访问 IRP。不要自行用裸链表和 IRP->Cancel 拼凑取消机制。

### 压测客户端（用户态，复用第 6 周设备路径）
每个线程打开自己的句柄并执行最多 250 次同步读取，适用于确认支持同步读取且完成期限可控的实验驱动。先验证 L06 的超时及停止功能。新建控制台项目：
~~~cpp
#include <windows.h>
#include <thread>
#include <vector>
#include <atomic>
#include <iostream>
int main(int argc, char** argv) {
    if (argc != 2) return 1;
    const char* path = argv[1];
    std::atomic<unsigned> ok{0}, bad{0};
    std::vector<std::thread> threads;
    for (int t=0; t<4; ++t) {
        threads.emplace_back([&] {
            HANDLE h=CreateFileA(path,GENERIC_READ,
                FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
            if(h==INVALID_HANDLE_VALUE){ bad+=250; return; }
            for(int i=0; i<250; ++i) {
                char data[64]{};
                DWORD n=0;
                if(ReadFile(h,data,sizeof data,&n,nullptr) && n<=sizeof data)
                    ++ok;
                else ++bad;
            }
            CloseHandle(h);
        });
    }
    for(auto& t:threads) t.join();
    std::cout<<"ok="<<ok<<", failed="<<bad<<"\n";
}
~~~
此客户端不是强制超时工具，可能暴露驱动挂起缺陷；仅 VM 测试。线程计数与 1000 请求相符；如果样例设备是 exclusive，按样例设计调整多线程共享或使用其官方测试客户端，不能把打开失败当成传输性能。使用 L06 overlapped 模式另做取消与停止压力测试。

### 观测
记录每次的 enqueue、dequeue、完成状态、队列长度和总 in-flight 数；预期数量关系是已接受请求 = 已完成 + 仍待处理，计数不能为负或超出上限。断网或模拟延迟可放在 PASSIVE_LEVEL 执行上下文。
~~~text
!thread
!irql
k
!locks
~~~
!locks 不是自动列出所有自旋锁；结合调用栈和日志查死锁。

## 自测和验收
- 为什么 KeAcquireSpinLock 后不应该等待网络？（执行级别、锁内等待会导致阻塞与死锁。）
- 原子变量能否保护“找缓存并更新 + 入队”多步骤？（不能保证整体原子性。）
- 为什么线程 join / 等待结束很重要？（否则退出后仍可能访问已释放资源。）
- [ ] 执行至少 1000 次合成 I/O，分别记录成功、故障、取消。
- [ ] 记录队列最大深度并确认限制实际有效。
- [ ] 验证恢复快照及正常停止，能够解释锁顺序。

参考：[Managing hardware priorities](https://learn.microsoft.com/windows-hardware/drivers/kernel/managing-hardware-priorities) · [Cancel-safe queues](https://learn.microsoft.com/windows-hardware/drivers/kernel/cancel-safe-irp-queues)
