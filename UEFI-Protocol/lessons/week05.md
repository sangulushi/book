# 第 5 周：OpenProtocol、Driver Binding、依赖和通知
[返回目录](../README.md) | [上一周](week04.md) | [下一周](week06.md)

目标：理解协议消费者的类型、设备驱动绑定关系，以及驱动与接口的生命周期管理。以下实验是进阶练习，不包含一个可直接控制物理硬件的 Driver Binding 驱动。

## 第 13 课：OpenProtocol 与 CloseProtocol（90 分钟）
```c
Status = gBS->OpenProtocol(
    Controller, &gEfiBlockIoProtocolGuid, (VOID **)&BlockIo,
    ImageHandle, NULL, EFI_OPEN_PROTOCOL_GET_PROTOCOL);
```
这是应用获取访问接口的一种方式。Controller 为目标句柄，ImageHandle 是访问者句柄；不同 Attributes 对 AgentHandle、ControllerHandle、Interface 和关闭义务有不同约束，查规范，不要照搬参数。

| Attribute | 典型用途 |
|---|---|
| GET_PROTOCOL | 获取接口 |
| TEST_PROTOCOL | 测试目标是否支持某协议，不读取返回接口 |
| BY_HANDLE_PROTOCOL | 兼容 HandleProtocol 行为 |
| BY_DRIVER | 驱动声明并跟踪自己对控制器协议的管理关系 |
| BY_CHILD_CONTROLLER | 记录父控制器和子控制器关系 |
| EXCLUSIVE | 排他访问（需谨慎，不用于课程测试真实系统盘） |

对于 BY_DRIVER / BY_CHILD_CONTROLLER 等受跟踪的打开，需要对应 CloseProtocol，并匹配原来的访问者、控制器参数；不要假设所有 Attributes 具有同一套资源规则。OpenProtocolInformation 可查看返回的打开记录，成功的结果缓冲区最后释放。

练习：把 Inspector 的某一次 HandleProtocol 在测试副本改为 GET_PROTOCOL，比较状态；阅读 OpenProtocolInformation，检查和解释记录。不要在已有设备上尝试 EXCLUSIVE 或 BY_DRIVER 抢占。

## 第 14 课：Driver Binding 与设备栈（90 分钟）
标准 UEFI 驱动模型：
```text
Driver Entry -> 安装 Driver Binding Protocol
ConnectController -> Supported -> Start
DisconnectController -> Stop
```
Supported 判断是否支持控制器，不进行持久硬件改动，必须回收临时打开；Start 打开下层接口、初始化资源、发布上层协议；Stop 撤销上层接口并关闭/释放 Start 创建的资源。带子句柄时另有子控制器管理要求。
例如磁盘控制器驱动提供 Block I/O，分区驱动消费该接口并发布分区相关协议，文件系统驱动利用分区接口发布 Simple File System。不存在通用的“所有驱动只有固定两层”模型。
练习：从 EDK II 的 MdeModulePkg/Bus 或 Universal/Disk 下选择一个与本机源码版匹配的驱动，搜索 Supported / Start / Stop，对照每次 Open/Close、Install/Uninstall、Allocate/Free，列成表。

## 第 15 课：协议通知、Depex 与生命周期（90 分钟）
当目标协议尚未发布，可注册事件和 RegisterProtocolNotify；事件触发后，通常通过 LocateHandle(ByRegisterNotify, ..., Registration, ...) 消费新增句柄，循环到 EFI_NOT_FOUND。根据回调 TPL、状态生命周期约束处理事件；关闭 Event 结束注册后再释放上下文。
练习设计：监听本课程 CourseCounter GUID，创建低风险的通知实验；由 Provider 安装接口，记录通知是否出现；使用消费者/监听器保持驻留期间触发（不要让栈上上下文随应用返回而失效）。这个练习需自行实现并验证，不作为随包现成模块。
DXE [Depex] 决定固件调度器何时才调度 FV 中的 DXE 模块；Shell LoadImage/StartImage 的手工加载不等于 DXE 调度路径，本课程 UEFI_DRIVER 不依靠 Depex。

### 验收
- [ ] 能区分普通查找与 Driver Binding 的受管理访问。
- [ ] 能画出 Supported/Start/Stop 的资源闭环。
- [ ] 知道 CloseProtocol 不能替代 UninstallProtocolInterface。
- [ ] 能解释 Depex、通知、运行时重查的不同用途。
参考：[UEFI Driver Model](https://uefi.org/specs/UEFI/2.10/11_Protocols_UEFI_Driver_Model.html)；[Boot Services](https://uefi.org/specs/UEFI/2.10/07_Services_Boot_Services.html)。
