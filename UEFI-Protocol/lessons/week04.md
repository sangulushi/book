# 第 4 周：自己编写 Protocol，驱动与应用协作
[返回目录](../README.md) | [上一周](week03.md) | [下一周](week05.md)

目标：不依赖硬件，在 UEFI Shell 中建立“驱动发布接口，另一程序调用，卸载后接口不可用”的完整闭环。

## 第 10 课：接口契约与共享头文件（60–90 分钟）
本周设计 CourseCounter Protocol，版本号 Revision=1，Read 函数接收 This 与 Value，返回计数值。
- [CourseCounter.h](../ProtocolCoursePkg/Include/Protocol/CourseCounter.h) 为生产者和消费者的共同契约。
- [ProtocolCoursePkg.dec](../ProtocolCoursePkg/ProtocolCoursePkg.dec) 声明自定义 GUID。
- 两个模块必须使用相同头文件、GUID、调用约定和数据布局。
- 发布后的接口变更应维持向后兼容或使用新 GUID，不可把已发布的布局随意改变。
课程示例只允许 Boot Services 阶段的短时、串行调用，不支持并发更新或异步回调。

练习：画出 Revision、Read 的偏移顺序；解释 EFIAPI、IN、OUT 和 EFI_STATUS 的意义。不给调用者直接修改内部计数的指针。

## 第 11 课：驱动发布接口（90 分钟）
[Provider.c](../ProtocolCoursePkg/Provider/Provider.c) 在入口函数中安装一个静态实例：
```c
gBS->InstallProtocolInterface(
  &ImageHandle, &gCourseCounterProtocolGuid,
  EFI_NATIVE_INTERFACE, &mCounter);
```
该 Handle 是已加载驱动的 ImageHandle，不代表实际磁盘。接口结构与函数位于仍驻留的驱动映像；不能发布局部栈变量的地址。入口失败必须返回错误，避免留下半安装实例。
INF：MODULE_TYPE=UEFI_DRIVER，声明 UefiDriverEntryPoint、UNLOAD_IMAGE 以及自定义 GUID（PRODUCES）。
卸载函数必须先调用 UninstallProtocolInterface，失败就拒绝卸载；不能先释放实例再卸载协议。真实驱动还需停止事件、计时器和未完成 I/O。

## 第 12 课：消费者查找并调用（90–120 分钟）
[Consumer.c](../ProtocolCoursePkg/Consumer/Consumer.c) 声明 CONSUMES，LocateProtocol 查找版本兼容的接口，再调用 Read 两次。通过独立的 EFI 应用验证，无需共享全局变量或链接驱动代码。

按 [实验说明](../labs.md) 完成矩阵：
| 顺序 | 操作 | 预期 |
|---|---|---|
| 1 | 未加载 Provider 先运行 Consumer | EFI_NOT_FOUND |
| 2 | load Provider.efi 后运行 Consumer | 第一次 1，第二次 2 |
| 3 | 再运行 Consumer | 3、4（同一实例） |
| 4 | 所有消费者已退出，卸载 Provider | 卸载成功（前提是无其他引用） |
| 5 | 再运行 Consumer | EFI_NOT_FOUND；不能使用旧接口指针 |

练习：在测试副本给接口增加 GetRevision（或使用现有 Revision 字段）并让客户端检测不兼容版本；使用新 GUID 做独立实验。不要在有客户端正在调用时强制卸载。

### 常见错误
- 安装失败：GUID/Handle/Interface 参数不当，或同一 Handle 上已存在相同 GUID。
- 找不到接口：没有 load 驱动、GUID 不一致、入口返回错误，或不在同一 UEFI 会话。
- 卸载失败：仍有受跟踪的访问或设备连接；检查状态，不强行释放。
### 验收
- [ ] 驱动与应用独立编译；顺序控制的 5 项结果可解释。
- [ ] 能说明 Protocol 的存储与代码生命周期。
- [ ] 能解释为什么查找得到指针不等于永久持有权。
参考：UEFI 2.10 [Boot Services](https://uefi.org/specs/UEFI/2.10/07_Services_Boot_Services.html) §7.3。
