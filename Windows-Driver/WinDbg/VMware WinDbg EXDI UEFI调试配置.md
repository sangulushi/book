# VMware + WinDbg EXDI 调试 UEFI（.efi）完整配置说明

> 更新日期：2026-12-31
> 适用环境：Windows 11 宿主机、VMware Workstation 17.x、采用 UEFI 固件的 Windows 7 x64 虚拟机、EDK II + VS2019。
> 说明：本指南依据 Microsoft EXDI 文档及 VMware 社区公开的 GDB Stub 配置整理。VMware 的具体版本、虚拟化后端、EXDI 连接及源码断点支持仍需按下文在实际环境验证；本文未在真实 VMware 环境完成端到端实测。

## 1. 为什么调试 EFI 需要另一种方法

UEFI Application 和 UEFI Driver 在 Windows 内核初始化之前就可能执行。传统 WinDbg 内核调试（KDNET / 串口 KDCOM）依赖 Windows 调试协议，因此不能直接用于任意 UEFI 程序。

EXDI（Extended Debugging Interface，扩展调试接口）允许 WinDbg 通过 GDB Remote Serial Protocol（GDB-RSP）连接虚拟机的 GDB Stub，直接访问虚拟 CPU 的寄存器和内存。只要虚拟机和调试传输支持，就可以在 Windows 尚未启动时尝试单步执行与断点调试。

| 调试方式 | 目标 | 是否需要 Windows 已运行 |
| --- | --- | --- |
| WinDbg 用户态调试 / dbgsrv | Windows 应用程序 | 是 |
| WinDbg KDNET / KDCOM | Windows 内核及 .sys 驱动 | 不必进入桌面，但需要相应 Windows 调试组件初始化 |
| WinDbg EXDI + VMware GDB Stub | 虚拟 CPU、UEFI 固件、.efi 程序 | 否 |

EXDI 不是一个完整的 UEFI 专用源码调试器；某些依赖 Windows 内核对象、模块链表或符号的 WinDbg 命令在 UEFI 阶段不可用。实际连接成功后，先验证寄存器、反汇编及单步，再尝试加载 PDB。

## 2. 调试架构与桥接模式

```text
Windows 11 宿主机
  WinDbg（EXDI 客户端）
        | TCP 127.0.0.1:8864
  vmware-vmx.exe（GDB Stub 服务端）
        | 控制虚拟 CPU / 内存
  VMware Windows 7 x64 虚拟机
        | UEFI 固件
        | UEFI Shell
        | UefiDebugDemo.efi
```

**关键：GDB Stub 由宿主机上的 VMware 虚拟机进程提供，不是 Windows 7 客户机内的 TCP 服务。**

因此，如果 WinDbg 与 VMware Workstation 在同一台 Windows 11 宿主机上运行，即使被调试虚拟机使用桥接网络，仍应首先连接 `127.0.0.1:8864`（以实际监听结果为准）。

| 场景 | WinDbg 应连接的地址 |
| --- | --- |
| WinDbg 和 VMware 在同一物理系统中 | `127.0.0.1:8864` |
| WinDbg 安装在另一台虚拟机中 | 不能用该虚拟机自己的 127.0.0.1；需要能访问 VMware 宿主机上的调试服务 |
| WinDbg 在另一台实体电脑中 | 需要能够访问 VMware 宿主机的服务；默认本地监听不能直接从外部连接 |

桥接、NAT、Host-only 决定的是客户机网卡的网络连接方式，对宿主机本地的 GDB Stub 连接没有直接影响。

建议把新版 WinDbg 安装在运行 VMware 的宿主机上，仅使用回环地址调试。GDB 调试端口可控制虚拟 CPU 和内存，不应开放到公网或不可信局域网；本指南不需要开放远程端口、关闭防火墙或修改客户机 IP。

## 3. 准备环境

- Windows 11 宿主机：安装 VMware Workstation、新版 WinDbg。
- VMware 虚拟机：设置为 UEFI 固件，目标为 x64；建议准备独立测试虚拟机及可恢复快照。
- EDK II 工程：保留同一次编译生成的 `.efi`、`.pdb`、中间 PE/COFF 文件及源码。
- UEFI Shell：用于手动启动测试程序，避免直接覆盖 Windows 原有的启动文件。

### 3.1 安装 WinDbg

新版 WinDbg 官方安装说明：[Microsoft Learn - 安装 WinDbg](https://learn.microsoft.com/zh-cn/windows-hardware/drivers/debugger/)。也可以在宿主机使用：

```powershell
winget install Microsoft.WinDbg
```

新版 WinDbg 的 EXDI 配置界面从版本 `1.2410.11001.0` 起提供。若找不到 EXDI 选项，优先检查 WinDbg 版本，不要把旧版 WinDbg Classic 的 COM/KDNET 连接窗口当成 EXDI 配置界面。原有的 Win7 串口内核调试环境可以继续保留。

## 4. 配置 VMware GDB Stub

### 4.1 关闭虚拟机并备份配置

1. 完全关闭目标虚拟机，不要使用挂起状态。
2. 在虚拟机目录中找到 `.vmx` 文件（例如 `Windows 7 x64.vmx`）。
3. 备份 `.vmx` 文件；关闭该虚拟机的 VMware 配置界面，避免编辑后被覆盖。
4. 使用文本编辑器打开 `.vmx` 文件。

### 4.2 添加调试配置

在 `.vmx` 文件中加入下列配置；如果已有同名配置，修改原值，不要重复添加。

```ini
debugStub.listen.guest64 = "TRUE"
```

VMware 社区资料还说明了 32 位目标的对应配置：

```ini
debugStub.listen.guest32 = "TRUE"
```

| 配置 | 参考 TCP 端口 | 用途 |
| --- | --- | --- |
| `debugStub.listen.guest64` | 8864 | 64 位 GDB 连接 |
| `debugStub.listen.guest32` | 8832 | 32 位 GDB 连接 |

对于本文的 x64 UEFI 测试，只需先尝试 64 位配置。不需要为了桥接模式添加 `remote` 配置。上述选项来自较早的 VMware 社区说明，不代表所有 Workstation 17.x 版本和虚拟化后端都保证支持。

### 4.3 启动虚拟机并检查端口

重新打开 VMware，启动该虚拟机，进入 UEFI Shell（可通过固件启动菜单选择 Shell 所在的测试介质）。

注意：以下命令在 **Windows 11 宿主机** 上执行，而不是在 Win7 客户机或 UEFI Shell 中执行。

```cmd
netstat -ano | findstr ":8864"
```

预期示例（地址和 PID 以实际结果为准）：

```text
TCP    127.0.0.1:8864    0.0.0.0:0    LISTENING    12345
```

```cmd
tasklist /fi "PID eq 12345"
```

如果显示对应的 `vmware-vmx.exe` 进程并处于 LISTENING，说明端口已开始监听。也可以在 PowerShell 中直接查看：

```powershell
Get-NetTCPConnection -LocalPort 8864 -State Listen
```

没有监听时，先排查 `.vmx` 编辑是否生效、是否完全关机后再启动、端口占用、Workstation 版本及虚拟化后端；不要仅因为虚拟机是桥接模式，就将连接地址改为 Win7 的 IP。

## 5. WinDbg EXDI 连接步骤

1. 保持 VMware 虚拟机运行，停留在 UEFI Shell。
2. 在宿主机启动新版 WinDbg。
3. 选择 `File` → `Start debugging` → `Attach to kernel`，进入 `EXDI` 配置页（界面布局可能随版本变化）。
4. 填写下表。

| 配置项 | 建议设置 | 说明 |
| --- | --- | --- |
| Target type | VMware | 对端是 VMware 的 GDB Stub，而非 EFI 程序内置的 GDB Stub |
| Target architecture | x64 | 目标 CPU 架构 |
| Target OS | Windows | 本场景的最终目标系统为 Windows 7，不表示此刻 Windows 已启动 |
| Image scanning heuristic size | 先保留 VMware 默认值；必要时尝试 `0xFE - PreNT` | UEFI 阶段尚未初始化 NT 内核；`None` 不等价于完全关闭扫描 |
| Gdb server and port | `127.0.0.1:8864` | VMware 宿主机本地监听地址 |
| Break on connections | 勾选 | 连接成功后尝试中断虚拟 CPU |
| Show communication packet log | 默认不勾选 | 连接异常时再启用通信日志 |

5. 点击 `OK` 尝试连接。
6. 观察 WinDbg 与 EXDI 通信窗口。连接后可能显示找不到 Windows 内核、无法加载符号等信息；UEFI 阶段不能仅凭这些消息认定调试失败。
7. 如果进入可输入命令的中断状态，执行：

```text
r
u @$ip
```

`r` 显示寄存器，`u @$ip` 反汇编当前指令地址。确认可读取寄存器与指令后，再尝试 `p` 单步；使用 `g` 恢复虚拟机运行。若 VMware 窗口无法响应键盘，可能是虚拟 CPU 当前被 WinDbg 暂停，而不是虚拟机崩溃。

## 6. 编译带符号的 EFI 测试程序

以下使用一个独立的 EDK II 应用作为验证样例，避免直接修改真实启动链。对于已有 UEFI 驱动，可使用等价的日志输出、真实映像基址和 PDB。

### 6.1 示例源码 UefiDebugDemo.c

```c
#include <Uefi.h>
#include <Protocol/LoadedImage.h>
#include <Library/UefiLib.h>
#include <Library/UefiBootServicesTableLib.h>

// 本示例使用 VS2019（MSVC），禁止内联以便设置函数入口断点。
STATIC __declspec(noinline)
VOID
EFIAPI
DebugTarget (VOID)
{
  Print (L"DebugTarget executed.\n");
}

EFI_STATUS
EFIAPI
UefiMain (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS                Status;
  EFI_LOADED_IMAGE_PROTOCOL *LoadedImage;
  EFI_INPUT_KEY             Key;
  UINTN                     Index;

  Status = gBS->HandleProtocol (
                  ImageHandle,
                  &gEfiLoadedImageProtocolGuid,
                  (VOID **)&LoadedImage
                  );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Print (L"ImageBase = %p\n", LoadedImage->ImageBase);
  Print (L"ImageSize = 0x%Lx\n", (UINT64)LoadedImage->ImageSize);
  Print (L"DebugTarget = %p\n", (VOID *)(UINTN)DebugTarget);
  Print (L"Attach WinDbg, set breakpoint, then press a key.\n");

  do {
    Status = gBS->WaitForEvent (
                    1,
                    &SystemTable->ConIn->WaitForKey,
                    &Index
                    );
    if (EFI_ERROR (Status)) {
      return Status;
    }
    Status = SystemTable->ConIn->ReadKeyStroke (
                                    SystemTable->ConIn,
                                    &Key
                                    );
  } while (Status == EFI_NOT_READY);

  if (EFI_ERROR (Status)) {
    return Status;
  }

  DebugTarget ();
  return EFI_SUCCESS;
}
```

### 6.2 示例模块 UefiDebugDemo.inf

```ini
[Defines]
  INF_VERSION                    = 0x0001001B
  BASE_NAME                      = UefiDebugDemo
  FILE_GUID                      = 9AF6B778-6F34-4D64-9EB9-7FCD60A03C22
  MODULE_TYPE                    = UEFI_APPLICATION
  VERSION_STRING                 = 1.0
  ENTRY_POINT                    = UefiMain

[Sources]
  UefiDebugDemo.c

[Packages]
  MdePkg/MdePkg.dec

[LibraryClasses]
  UefiApplicationEntryPoint
  UefiLib
  UefiBootServicesTableLib

[Protocols]
  gEfiLoadedImageProtocolGuid
```

将 `.c`、`.inf` 放进自己的 EDK II 包，加入对应 DSC 的 `[Components]`。确保 DSC 提供所需 LibraryClass 的具体实现。以用户自建的 `MyUefiPkg` 路径为例（根据实际目录修改）：

```ini
[Components]
  MyUefiPkg/UefiDebugDemo/UefiDebugDemo.inf
```

使用已经配置好 EDK II 与 VS2019 工具链的命令行编译：

```cmd
build -a X64 -t VS2019 -b DEBUG -p MyUefiPkg/MyUefiPkg.dsc
```

建议保留同一构建输出中的 EFI、PDB、源码及中间 `.dll` / PE 文件。若编译配置仍开启部分优化，源码行与实际指令可能不完全对应。必要时按工程支持的 `NOOPT` 配置编译。

### 6.3 在 UEFI Shell 中启动测试程序

将编译好的 `UefiDebugDemo.efi` 放在测试 FAT32 介质中。例如：

```text
FS0:\test\UefiDebugDemo.efi
```

在虚拟机的 UEFI Shell 中执行：

```text
map -r
fs0:
cd test
UefiDebugDemo.efi
```

若实际文件系统是 FS1: 或 FS2:，切换到对应编号。程序会显示本次加载的真实基址、大小和待调试函数地址，并等待键盘输入。

```text
ImageBase = 000000007E100000
ImageSize = 0x18000
DebugTarget = 000000007E101230
Attach WinDbg, set breakpoint, then press a key.
```

以上三个地址仅为演示值，不能直接用于实际运行。EFI 文件的实际加载地址可能因重新启动或重新加载而变化。

## 7. 断点与 PDB 符号加载

### 7.1 先验证地址断点

在 EFI 应用等待输入时，通过 WinDbg 的 Break 按钮中断目标。若 WinDbg 已经处于中断状态，可以直接输入命令。用第 6 节中实际打印的 DebugTarget 地址设置断点：

```text
bp 0x7E101230
bl
g
```

回到 VMware 窗口按任意键。如果调试传输成功实现相应断点，程序将在 DebugTarget 的入口处停住。若软件断点不可用，也可尝试受后端支持的硬件执行断点 `ba e 1 地址`；不要同时在同一地址盲目设置多个断点。

```text
r
u @$ip
p
t
```

先完成这一验证，再进行符号断点，便于区分是 EXDI 连接问题还是 PDB 加载问题。

### 7.2 配置符号路径与源码路径

以下为宿主机示例目录，请改成 EDK II 的实际构建输出路径及源码目录。

```text
.sympath+ D:\edk2\Build\MyUefiPkg\DEBUG_VS2019\X64
.exepath+ D:\edk2\Build\MyUefiPkg\DEBUG_VS2019\X64
.srcpath+ D:\edk2\MyUefiPkg
.sympath
.exepath
.srcpath
```

`PDB` 需要与当前正在运行的 EFI 来自同一次编译。若 PDB 实际位于模块 `DEBUG` 或 `OUTPUT` 子目录，应该把该确切目录也加入符号路径（不要假定符号路径自动递归搜索所有子目录）。WinDbg 必要时还需要相匹配的中间 PE/COFF 文件。

微软公共符号服务器提供 Windows 系统组件符号，不提供自己编译的 EFI 私有 PDB。

### 7.3 尝试手动注册 EFI 映像并加载符号

UEFI 阶段没有正常的 Windows 内核模块链表，无法指望 `lm` 自动列出 EFI 模块。使用实际 ImageBase 和 ImageSize 尝试手动加载：

```text
!sym noisy
.reload /f UefiDebugDemo.efi=0x7E100000,0x18000
lm
x UefiDebugDemo!*DebugTarget*
```

`.reload /f 模块名=基址,大小` 是 WinDbg 支持的手动映像重载语法，不意味着 EXDI 必然能够成功注册并加载任意 EFI 映像。某些 EDK II 工具链产生独立的中间 PE/COFF 文件，EFI 转换过程中也可能缺失 WinDbg 需要的调试目录；遇到这种情况，需要检查匹配的构建产物和符号加载日志。

如果没有加载到 PDB，不要强制使用不匹配的符号文件。可以继续使用打印出的真实函数地址和反汇编进行调试。

### 7.4 符号断点与源码调试

如果上一步能解析符号，则用 `x` 的输出确认实际符号地址，再尝试符号断点：

```text
x UefiDebugDemo!*DebugTarget*
bp UefiDebugDemo!DebugTarget
bl
g
```

程序中断后，可尝试在新版 WinDbg 中打开对应源码，或在存在行号信息且路径匹配时执行：

```text
.open -a @$ip
```

若 bp 的符号名称与示例不同，使用 `x` 返回的真实名称或地址。如果已存在地址断点，可先 `bc` 删除对应编号，再设置符号断点。

注意：示例程序打印地址时已经进入 `UefiMain`，所以此时设置 `UefiMain` 入口断点不会回到过去的入口调用。可先验证尚未执行的 `DebugTarget`；若要截获真正的入口，需要在入口发生之前获得有效地址或使用支持该场景的加载事件/断点机制。

## 8. 常用 WinDbg 命令

| 命令 | 作用 |
| --- | --- |
| `r` | 查看寄存器 |
| `r rip` | 查看 x64 当前指令地址 |
| `u @$ip` | 查看当前指令附近的汇编 |
| `db 地址 L20` | 查看内存中的 0x20 字节 |
| `dq 地址 L8` | 查看 8 个八字节值 |
| `p` | 单步执行，通常越过函数调用 |
| `t` | 单步跟踪，尝试进入函数 |
| `g` | 恢复目标运行 |
| `bp 地址` | 设置软件执行断点（需后端支持） |
| `ba e 1 地址` | 尝试设置硬件执行断点（需后端支持） |
| `bl` | 查看断点 |
| `bd 0` / `be 0` | 禁用 / 启用编号 0 的断点 |
| `bc 0` | 删除编号 0 的断点 |
| `bc *` | 删除全部断点 |
| `x 模块名!*函数名*` | 查找符号（需已经加载该模块符号） |
| `.sympath` | 显示符号搜索路径 |
| `!sym noisy` | 开启详细符号加载日志 |

UEFI 阶段优先使用寄存器、内存、反汇编和实际地址。不能保证调用栈回溯、数据断点、源码逐行、所有扩展命令与普通 Windows 内核会话的表现一致。

## 9. 常见问题排查

| 现象 | 排查方法 |
| --- | --- |
| 无法连接 GdbServer | 在宿主机检查 8864 是否 LISTENING；确认是 VMware 进程；核对端口与 EXDI 目标类型。 |
| 桥接虚拟机可以 ping 通但 EXDI 连接失败 | 客户机 IP 不是此场景的 GDB 服务地址，检查宿主机本地监听而不是客户机网络。 |
| 没有 8864 监听 | 检查 `.vmx`、完全关机后重启、同名配置冲突、版本与虚拟化后端兼容性；关闭其他使用相同端口的测试 VM。 |
| 找不到 EXDI 选项 | 更新新版 WinDbg，核对是否误打开 Classic。 |
| 端口监听但 WinDbg 报 `0x80004005` | 退出旧调试会话，检查 EXDI 通信日志及残留的相关 COM 服务进程；必要时重启宿主机。不要无差别结束所有 dllhost.exe。 |
| EXDI 提示无法找到 NT 内核 | 可能是仍处在 UEFI 环境。尝试默认扫描设置或 PreNT，验证寄存器和反汇编是否可读。 |
| 连接后虚拟机界面冻结 | 可能是断点或 Break 暂停了 CPU；使用 `g` 继续运行。 |
| 断点没有命中 | 检查函数是否尚未执行、地址是不是本次加载地址、编译是否内联/优化、后端是否支持所用断点。 |
| PDB 加载失败 | 检查实际符号目录、同一次构建的 PDB、PE/COFF 中间文件、基址与大小，查看 `!sym noisy` 日志。 |
| Win7 无法运行 kdnet.exe | 这不是本方案的前置条件。EXDI 连接 VMware GDB Stub，不依赖 Win7 执行 kdnet.exe。 |

如果 Workstation 始终无法建立 GDB 监听，不能直接断言是桥接或系统防火墙问题。VMware 不同版本、宿主机虚拟化后端（包括与 Hyper-V/VBS 的兼容方式）可能存在差异；不建议仅凭旧版经验关闭宿主机安全功能。可使用独立 QEMU + OVMF 测试环境作为替代。

## 10. 备选方案：QEMU + OVMF + WinDbg EXDI

如果已有 EDK II / OVMF 的本机 QEMU 启动命令，可以在原有参数基础上加入：

```text
-gdb tcp:127.0.0.1:1234 -S
```

`-gdb` 指定 GDB 监听地址，`-S` 让虚拟 CPU 等待调试器后再执行。此时 WinDbg EXDI 的 Target type 选择 `QEMU`，架构选择 x64，Gdb server and port 改为 `127.0.0.1:1234`，连接后使用 `g` 使目标执行。保留既有的 OVMF 固件、测试磁盘等启动参数。源码调试同样取决于匹配的符号和调试传输支持。

Microsoft 提供了专门的 [QEMU EXDI 配置文档](https://learn.microsoft.com/en-us/windows-hardware/drivers/debugger/setting-up-qemu-kernel-mode-debugging-using-exdi)，QEMU 官方也记录了 [GDB 调试参数](https://www.qemu.org/docs/master/system/gdb.html)。

## 11. 与原来的 Windows 驱动调试如何配合

可以保留原来的 Win7 串口内核调试配置：

- Windows 启动之前：使用 EXDI 观察 UEFI 程序与虚拟 CPU。
- Windows 内核调试组件初始化之后：切换到原有 KDCOM 调试会话，调试 `.sys` 驱动的 DriverEntry、IRP 分发函数等。
- UEFI 程序通常使用 EDK II 的 `Print`、`DEBUG` 宏或相应串口输出，而不是 Windows 内核 `DbgPrint` / `KdPrint`。

EXDI 中断会影响整个虚拟 CPU 执行，避免让两个调试会话同时停住目标。如果只调试自己的 EFI 程序，不必为了 EXDI 改动 Windows BCD、关闭驱动签名校验或开启测试签名。

## 12. 完成验收与恢复

- [ ] VMware 虚拟机已设置 UEFI，并完成配置备份/快照。
- [ ] 宿主机观察到对应 VMware 进程监听 8864。
- [ ] WinDbg 通过 EXDI 连接 `127.0.0.1:8864`。
- [ ] 能读取寄存器和反汇编、继续和暂停虚拟 CPU。
- [ ] 手动运行测试 EFI 并打印真实映像基址与函数地址。
- [ ] 在函数执行前成功验证地址断点。
- [ ] 若后端和构建产物支持，验证 PDB、符号断点和源码行。
- [ ] 调试结束后清除断点、恢复运行并退出调试会话。

不再使用 GDB Stub 时，完全关机后从 `.vmx` 删除本指南添加的 `debugStub.listen.guest64`（如果添加过 32 位配置，也一并移除）或还原事先备份的配置。重新启动后确认不再监听相关端口。

## 13. 参考资料

1. [Microsoft Learn：EXDI Debugger Transport](https://learn.microsoft.com/en-us/windows-hardware/drivers/debugger/configuring-the-exdi-debugger-transport)
2. [Microsoft Learn：EXDI XML Configuration Files](https://learn.microsoft.com/en-us/windows-hardware/drivers/debugger/exdi-xml-configuration-files)
3. [VMware/Broadcom Community：EFI Debugging（VMware 员工介绍 GDB Stub 配置，2012 年）](https://community.broadcom.com/vmware-cloud-foundation/communities/community-home/digestviewer/viewthread?CommunityKey=0c3a2021-5113-4ad1-af9e-018f5da40bc0&MessageKey=297e5acf-7f5e-4f4e-aab0-952d2cdf03a1)
4. [Microsoft Learn：.reload（重新加载模块）](https://learn.microsoft.com/zh-cn/windows-hardware/drivers/debuggercmds/-reload--reload-module-)
5. [Microsoft Learn：QEMU Kernel-Mode Debugging Using EXDI](https://learn.microsoft.com/en-us/windows-hardware/drivers/debugger/setting-up-qemu-kernel-mode-debugging-using-exdi)
6. [QEMU：GDB usage](https://www.qemu.org/docs/master/system/gdb.html)
7. [TianoCore EDK II](https://github.com/tianocore/edk2)
