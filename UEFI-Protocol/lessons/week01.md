# 第 1 周：Protocol 的工作原理
[返回目录](../README.md) | [下一周](week02.md)

目标：理解 Protocol 是接口契约而非网络消息；理解函数指针、调用者和提供者的角色，以及 gBS 的有效阶段。

## 第 1 课：从 C 函数指针理解 Protocol（60–90 分钟）
一个协议由 GUID 标识，其接口通常是结构体，含函数指针和实例数据；并非所有接口都含函数。调用者通过指针调用实现，无需知道硬件控制细节。

```c
typedef struct _DEMO DEMO;
typedef EFI_STATUS (EFIAPI *DEMO_READ)(DEMO *This, UINT32 *Value);
struct _DEMO {
  DEMO_READ Read;
};
```
This 是当前实例，不是 C++ 的隐式 this；EFIAPI 指定调用约定。协议函数的参数、返回码、线程/TPL 和生命周期都是契约的一部分。不要把函数地址硬编码，更不要把接口指针作为跨重启的持久地址。

练习：先在普通 C 程序中写包含 Add 函数指针的结构体，再调用两份不同实现；把实现更换而不改变调用者。说明“接口”和“实例”有什么不同。

## 第 2 课：gST、gBS、gRT 的关系（60 分钟）
- gST 指向 EFI_SYSTEM_TABLE，记录控制台和服务表。
- gBS 是 EFI_BOOT_SERVICES 指针，提供内存、事件、镜像、协议数据库等服务。
- gRT 是 Runtime Services 表；部分服务可在 ExitBootServices 后按规范使用。
- 普通 UEFI 应用通常在 Boot Services 阶段工作；ExitBootServices 成功后，不能继续调用 gBS，也不能假设普通磁盘、网络接口仍有效。不要为了测试这一点而在 Shell 中主动退出 Boot Services。

调用链：
```text
消费者 EFI 程序 -> gBS->LocateProtocol(GUID) -> Handle 数据库
              <- 接口指针（驱动仍然有效时）
              -> Interface->Function(Interface, ...)
```
练习：在 Uefi.h 和 Library/UefiBootServicesTableLib.h 中寻找类型或外部声明；比较你熟悉的 Windows DriverEntry 与 UEFI ENTRY_POINT。二者都是入口，但各自的运行环境不同。

## 第 3 课：协议与静态库（60–90 分钟）
对比 UefiLib 的 Print 与 GOP 的 SetMode：前者通过 DSC 选择库实现并在构建时链接；后者需要运行时获得对应图形实例。一个库也可以在内部消费 Protocol；库与 Protocol 并不互斥。
查找 MdePkg/Include/Protocol/GraphicsOutput.h，画出 QueryMode、SetMode、Blt、Mode 的关系，写出调用者需要哪些输入。

实验：打开现有能编译的 EFI 应用 INF、DSC 和源代码，分别标记 [LibraryClasses]、[Protocols]、[Packages]。不改任何文件，先写出整个调用图。

### 验收
- [ ] 能解释句柄、GUID、接口指针三者不是同一个东西。
- [ ] 能解释库链接与协议运行时调用的区别。
- [ ] 知道 gBS 的有效阶段。
- [ ] 能从头文件定位函数指针类型。
常见错误：把 Protocol 当做一个 .efi 文件；把结构体指针当成可永久使用的全局地址；认为每个协议都有独立驱动文件。实际可由同一个驱动发布多个协议，且一个 GUID 有多个实例。
参考：UEFI 2.10 §7.3 [Protocol Handler Services](https://uefi.org/specs/UEFI/2.10/07_Services_Boot_Services.html)。
