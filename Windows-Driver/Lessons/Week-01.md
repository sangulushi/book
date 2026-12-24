# 第 1 周｜Windows 内核与驱动模型

[课程目录](README.md) · [下一周](Week-02.md) · [总路线](../Windows-Driver-Learning-Roadmap.md)

**对应课程 01–03，实验 L01 HelloDriver。** 本周从零写出一个可加载、可卸载的驱动。建议 8–10 小时。所有驱动实验只在可回滚的测试虚拟机里完成。

## 01｜用户态、内核态和系统调用

普通 C++ 程序的 main 由 C/C++ 运行库调用。Windows 驱动也有入口，但入口由系统调用，不是驱动自己创建 main。两者的差别不只是扩展名。

| 项目 | 用户态 EXE | 内核态 SYS |
|---|---|---|
| 常见执行级别（x86/x64） | Ring 3 | Ring 0 |
| 地址空间 | 进程自己的虚拟地址空间 | 内核虚拟地址，并可在特定条件下访问当前进程地址 |
| 常用 API | Win32 / C++ CRT | WDK 提供的内核 DDI |
| 错误影响 | 多数情况下是进程失败 | 可能造成系统蓝屏、数据损坏 |
| 入口 | main / WinMain 等（经运行库） | DriverEntry（系统加载过程） |

应用执行 ReadFile 时通常经 Win32、系统调用进入内核。系统检查句柄与权限，将 I/O 请求交给相应设备栈。内核态不是一个普通进程，驱动也不拥有独立的进程地址空间；同一驱动分发函数甚至可以由不同线程同时调用。**不要默认它永远运行在调用者的进程上下文。**

~~~mermaid
flowchart TD
    A["App.exe (用户态)"] --> B["Win32 API / 系统调用"]
    B --> C["内核 I/O 管理器"]
    C --> D["设备栈 / 驱动回调"]
    D --> E["完成请求"]
    E --> A
~~~

区别：进程是资源与地址空间的容器，线程是执行调度单位；IRQL 是内核执行约束（第 8 周），不是线程优先级。

## 02｜驱动类型与驱动模型

驱动是一段按 Windows 规定接口运行的代码，可管理设备，也可为系统提供软件服务。

- 总线驱动：枚举设备，产生 PDO，例如 PCI 总线驱动。
- 功能驱动：完成设备的主要功能，通常创建 FDO。
- 过滤驱动：在目标设备栈中观察或改变特定请求。上层和下层是相对位置。
- 传统非 PnP 软件驱动：不一定对应真实硬件，适合本课程最前几周学习 I/O，但不能替代 PnP 生命周期。
- WDM 是底层模型；KMDF 是内核驱动框架，替开发者管理许多队列、请求、电源、移除细节；UMDF 是用户态框架，只适合其支持的设备和功能。三者与功能/过滤/总线不是同一个分类维度。

## 03｜DriverEntry 的执行时机

~~~c
#include <ntddk.h>

DRIVER_INITIALIZE DriverEntry;
DRIVER_UNLOAD HelloUnload;

VOID HelloUnload(PDRIVER_OBJECT DriverObject)
{
    UNREFERENCED_PARAMETER(DriverObject);
    DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_ERROR_LEVEL,
               "[Hello] Unload\n");
}

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject,
                     PUNICODE_STRING RegistryPath)
{
    UNREFERENCED_PARAMETER(RegistryPath);
    DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_ERROR_LEVEL,
               "[Hello] DriverEntry\n");
    DriverObject->DriverUnload = HelloUnload;
    return STATUS_SUCCESS;
}
~~~

这就是 L01 的完整教学 C 源文件。

逐行理解：
- ntddk.h 是 WDK 提供的头文件。DRIVER_INITIALIZE/DRIVER_UNLOAD 声明函数类型，便于编译器和检查工具识别。
- DriverObject 由 I/O 管理器建立并传入。它不是你自己 new 出来的变量。
- RegistryPath 指向本驱动对应服务项的注册表路径，例如 Services 下的某个项；需要长期保存时要复制内容，不保存临时指针。
- DbgPrintEx 带组件和级别，KdPrint/KdPrintEx 通常只在 DBG 构建中启用；日志不会出现在正常控制台窗口。
- DriverUnload 是函数指针。赋值后，满足卸载条件时系统会回调；不意味着随时都能停止所有驱动。
- STATUS_SUCCESS 表明初始化完成；失败则返回相应 NTSTATUS，而且 DriverEntry 必须清理自己已分配的资源，不能依赖 Unload。

## L01：编译、加载、卸载与断点

### A. 创建项目
1. 在 VS2019 中检查已安装与之匹配的 Windows SDK、WDK 及 VS C++ 工具集。新建 Kernel Mode Driver, Empty (WDM) 项目（具体模板名依版本），项目名 HelloDriver，目标 x64 Debug。
2. 添加 Hello.c，复制上面代码。使用 WDK 驱动项目生成，不要建立普通控制台项目或手动把后缀改为 .sys。如果使用 .cpp，必须处理 DriverEntry 的 C 链接名；本课程早期统一 .c。
3. 确认目标系统支持所用 WDK/DDI。Windows 7 使用与其兼容的历史工具链及签名机制单独验证，不假定现代 WDK 产物可直接加载。构建输出应包含 HelloDriver.sys 与对应 PDB。
4. 仅将自己的签名测试驱动复制到 VM 的 C:\DriverLab\HelloDriver.sys。先完成测试 VM 的签名配置，保留快照，不关闭主机安全机制。既有配置：[双虚拟机 WinDbg](../WinDbg/同一台电脑双虚拟机调试配置.md)。

### B. 管理服务（管理员 CMD，目标 VM）
~~~bat
sc.exe create HelloDriver type= kernel start= demand binPath= C:\DriverLab\HelloDriver.sys
sc.exe qc HelloDriver
sc.exe start HelloDriver
sc.exe query HelloDriver
sc.exe stop HelloDriver
sc.exe delete HelloDriver
~~~
等号后有空格。create 注册服务配置，不等于已经运行；start 请求加载；stop 对支持且允许卸载的驱动发出卸载请求；delete 移除服务注册（可能等句柄关闭），不删除 SYS 文件。试验结束后再清理文件。

### C. 调试端
WinDbg 内核连接后执行（PDB 目录替换为实际路径）：
~~~text
.symfix C:\Symbols
.sympath+ D:\DriverLab\Symbols
.reload
bu HelloDriver!DriverEntry
bu HelloDriver!HelloUnload
g
~~~
随后启动驱动时命中入口。用 k 查看调用栈、lmvm HelloDriver 检查模块，p 单步、g 继续。若系统暂停，测试 VM 整机暂停是内核调试的正常表现。预期日志：
~~~text
[Hello] DriverEntry
[Hello] Unload
~~~

### 常见错误
| 现象 | 排查 |
|---|---|
| ntddk.h 找不到 | WDK 模板、包含路径、SDK/WDK 配对 |
| LNK2019 DriverEntry | 源文件未参加构建、声明/定义不一致、C++ 名字修饰、项目错误 |
| 577 | 签名/代码完整性问题，检查测试 VM 的签名和事件日志，不随意绕过 |
| 193 | 检查 CPU 架构、PE 类型和目标系统 |
| 断点为空心或不命中 | 模块还未加载、PDB 不匹配、符号或源码路径不对；bu 可延迟解析 |

## 自测（先答再看提示）
1. 系统什么时候调用 DriverEntry？（加载驱动映像并初始化时，并非每次 DeviceIoControl。）
2. sc create 完成后是否一定加载？（否。）
3. 如果 DriverEntry 返回失败，是否依靠 DriverUnload 释放？（否，初始化失败路径自行清理。）
4. 为什么 printf 不适合普通内核驱动日志？（运行环境和链接库不同，用内核日志 API。）

## 验收
- [ ] 能解释 EXE、DLL、SYS、PDB 的用途。
- [ ] 独立构建 L01，记录所用 OS/SDK/WDK 版本。
- [ ] 实际命中入口和卸载断点，记录日志（以上为预期，不是已运行结果）。
- [ ] 测试结束后移除服务并恢复快照。

参考：[驱动入门](https://learn.microsoft.com/windows-hardware/drivers/gettingstarted/) · [WDM 简介](https://learn.microsoft.com/windows-hardware/drivers/kernel/introduction-to-wdm) · [驱动模型选择](https://learn.microsoft.com/windows-hardware/drivers/gettingstarted/choosing-a-driver-model)
