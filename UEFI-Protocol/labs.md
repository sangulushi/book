# 实验搭建与运行说明
[返回课程首页](README.md)

## 0. 环境和边界
- 已可正常构建的 EDK II 工作区（例如旧版 EDK II + VS2010，或现代 EDK II + 其支持的工具链）。
- UEFI Shell，VMware UEFI 虚拟机或 QEMU/OVMF 测试机。使用虚拟磁盘快照，不直通实体磁盘。
- Source Insight 4 或其他文本编辑器。用 CMD 运行原工程的环境初始化方式。
- 本课程不替换 Windows 的 bootmgfw.efi、bootx64.efi 或系统 ESP；Inspector 仅执行读操作（不含 WriteBlocks），会尝试读取每个可读整盘实例的 LBA0。虚拟机内只连接自己创建的测试盘。
- 仅提供源代码；未使用你的具体 EDK II / VS2010 或 VM 编译运行，预期输出仅用于验收。

## 1. 下载课程与加入 EDK II
```cmd
git clone https://github.com/sangulushi/book.git
```
如果已有该仓库，先检查现有工作区状态，再按平时流程更新。复制 `book\UEFI-Protocol\ProtocolCoursePkg` 整个目录到 edk2 根，而不是复制到 Conf。
例如：
```text
D:\edk2\
  MdePkg\
  ProtocolCoursePkg\
    ProtocolCoursePkg.dec
    Include\Protocol\CourseCounter.h
    InspectApp\InspectApp.inf
    Provider\Provider.inf
    Consumer\Consumer.inf
  Conf\target.txt
```

## 2. 配置现有平台 DSC
先找当前已正常构建的 DSC（看 build -p / ACTIVE_PLATFORM）。将以下组件条目加入该 DSC 已有的适用 [Components] 节：
```ini
[Components]
  ProtocolCoursePkg/InspectApp/InspectApp.inf
  ProtocolCoursePkg/Provider/Provider.inf
  ProtocolCoursePkg/Consumer/Consumer.inf
```
保留原有组件。若已有 [Components.X64] 则可按实际目标架构加入适用节，不必重复整个文件。
确认 DSC 已有合适的库实现。示例映射如下，**不要重复添加已有条目或盲目替换现有实现**：
```ini
[LibraryClasses]
  UefiApplicationEntryPoint|MdePkg/Library/UefiApplicationEntryPoint/UefiApplicationEntryPoint.inf
  UefiDriverEntryPoint|MdePkg/Library/UefiDriverEntryPoint/UefiDriverEntryPoint.inf
  UefiBootServicesTableLib|MdePkg/Library/UefiBootServicesTableLib/UefiBootServicesTableLib.inf
  UefiLib|MdePkg/Library/UefiLib/UefiLib.inf
  MemoryAllocationLib|MdePkg/Library/UefiMemoryAllocationLib/UefiMemoryAllocationLib.inf
```
以上为典型 UEFI 模块路径。库还有传递依赖，如 BaseLib、BaseMemoryLib、DebugLib、PrintLib、PcdLib 等；依赖树随版本和模块类型变化，应复用当前已可用的平台映射，不以示例五项冒充完整 DSC。遇到 error 4000 按报错名称查现有 DSC 和库 INF。老版 EDK II 的路径和编译配置以本地源码为准。

## 3. 编译三个模块
使用你现有 VS2010 对应的 EDK II 命令环境（若实际工具链是 VS2019/其他，向下替换工具链标签）。以下 `MyUefiPkg/MyUefiPkg.dsc` 是占位示例，必须替换为你真实平台 DSC。
```cmd
cd /d D:\edk2
edksetup.bat
build -p MyUefiPkg/MyUefiPkg.dsc -m ProtocolCoursePkg/InspectApp/InspectApp.inf -a X64 -t VS2010 -b DEBUG
build -p MyUefiPkg/MyUefiPkg.dsc -m ProtocolCoursePkg/Provider/Provider.inf -a X64 -t VS2010 -b DEBUG
build -p MyUefiPkg/MyUefiPkg.dsc -m ProtocolCoursePkg/Consumer/Consumer.inf -a X64 -t VS2010 -b DEBUG
```
不同 EDK II 版本初始化 BaseTools 方法不同；如果你已能编译自己的项目，沿用原工具环境即可。现代 EDK II 不保证支持 VS2010。
检查每次 build 的退出码（非零即失败）和 Active Platform、Active Module。然后：
```cmd
dir /s /b Build\InspectApp.efi
dir /s /b Build\Provider.efi
dir /s /b Build\Consumer.efi
```
选本次目标架构、工具链和构建类型的输出文件，避免误拿旧产物。记录 .map、AutoGen.c 和 PDB（若生成）位置。

## 4. 在 UEFI Shell 运行
把三份 EFI 文件复制到测试 VM 可访问的 FAT 格式介质（例如自建虚拟 FAT 磁盘，或 QEMU fat:rw 测试目录）。不覆盖任何固件或系统启动文件。
```text
Shell> map -r
Shell> fs0:
FS0:\> ls
FS0:\> InspectApp.efi
```
fs0: 只是示例，实际查看映射找到课程文件所在盘。
Inspector 预计输出（数据仅示意）：
```text
GOP: 1024 x 768
Block I/O handles: 3
Handle ...: block=512 lastLba=... align=1 present=1 partition=0 readonly=0
  LBA0 first bytes: ...
  ReadBlocks status: Success
Handle ...: block=512 ... partition=1 ...
```
允许无 GOP 或块设备；逐设备日志与返回码才是实际结果。没有实体输出或没有介质的设备可被跳过；只对非逻辑分区尝试读取。
  
## 5. 自定义 Protocol 实验
先保持 Provider 未加载（建议从新启动的 VM 开始）：
```text
FS0:\> Consumer.efi
Consumer locate: Not Found
FS0:\> load Provider.efi
Provider install: Success
FS0:\> Consumer.efi
Counter = 1
Counter = 2
FS0:\> Consumer.efi
Counter = 3
Counter = 4
```
计数从第一次成功加载的新实例开始，重复加载多个 Provider 会引入多个同 GUID 实例，不是本实验目标。
使用 Shell 的 `help unload`、`dh` 查找 Provider 对应的已加载镜像 Handle 编号（可用详细 Handle 信息核对镜像路径）。本例不是控制器 Driver Binding 驱动，不能假定 `drivers` 一定显示它。确认所有 Consumer 已退出：
```text
FS0:\> unload <Provider 的镜像 Handle 编号>
FS0:\> Consumer.efi
Consumer locate: Not Found
```
不要把其他设备 Handle 传给 unload。如果 Shell 不支持卸载、固件拒绝卸载或返回错误，记录真实结果并重启测试 VM 后确认 Consumer 找不到接口。不要手工释放仍被使用的驱动。
卸载成功后重新 load 应从 1 计数。如果卸载失败，不能把接口指针当已失效或直接修改它；保存日志并排查引用。

## 6. 故障排查
| 症状 | 检查 |
|---|---|
| error 4000 | 当前 DSC 的库实例、架构/模块类型、间接依赖 |
| 无法找到 CourseCounter.h | Package 在工作区的位置、INF Packages、DEC Includes |
| GUID 未定义 | INF Protocols、DEC Protocols、AutoGen、正确包路径 |
| Consumer: Not Found | Provider 是否 load 成功；GUID 一致；同一 VM 会话 |
| EFI_UNSUPPORTED | Revision 检查、固件/设备是否支持 |
| ReadBlocks EFI_MEDIA_CHANGED | 重新枚举介质并更新 MediaId |
| Invalid Parameter / Bad Buffer Size | BlockSize 倍数、IoAlign、LBA、参数指针 |
| Print 编译错误 | 使用 L"..."、UefiLib.h、UefiLib 映射；C++ 自有运行时可能冲突 |
| load 安全错误 | 测试 VM 的 Secure Boot 签名策略、镜像架构和类型；不要改变真实设备安全设置 |
| 卸载不成功 | 找对镜像 Handle，客户端退出，检查状态；必要时重启测试 VM |

## 7. 实验记录模板
```text
日期：
EDK II 版本/提交：
工具链 / ARCH / TARGET：
DSC / INF：
虚拟机和测试盘：
实际命令：
实际 EFI_STATUS / 预期：
成功路径：
失败路径和清理结果：
下一步：
```
