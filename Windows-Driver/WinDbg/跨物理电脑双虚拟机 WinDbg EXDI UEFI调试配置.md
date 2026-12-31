# 跨物理电脑双虚拟机 WinDbg EXDI UEFI（.efi）调试配置说明

> 更新：2026-12-31  
> 环境：两台 Windows 11 实体电脑、VMware Workstation 17.x、Win10 x64 调试虚拟机、Win7 x64 UEFI 目标虚拟机、EDK II / VS2010、新版 WinDbg。  
> 本文为跨物理电脑调试指南，包含虚拟机配置、连接验证、PDB 与源码加载、断点及故障排查。网络地址采用本次实际实验环境的私有 IPv4 地址；以后换机器或网络时再调整。  
> 验证状态：本次用户已进入 WinDbg 的 `kd>` 命令状态，并手工登记 EFI 模块；当时符号尚未加载成功（`no symbols`）。本文记录实际配置、已观察到的现象和后续排查办法，不把源码断点命中视为已经验证。VMware 版本、虚拟化后端和 EFI 符号兼容性仍需在实际环境中确认。

同一台宿主机上的调试方法参见 [VMware + WinDbg EXDI UEFI 调试配置](VMware%20WinDbg%20EXDI%20UEFI调试配置.md)。

## 0. 下次调试的操作顺序（先看这里）

| 步骤 | 在哪里操作 | 要做什么 |
| --- | --- | --- |
| 1 | 实体电脑 B（Win11） | 目标 Win7 虚拟机完全关机，确认 UEFI 固件及 .vmx 中 guest64 / guest64.remote 配置 |
| 2 | 实体电脑 B | 启动目标 VM，进入 UEFI Shell（或让自己的 EFI 在入口打印基址后等待） |
| 3 | 实体电脑 B | 确认 VMware 进程监听 TCP 8864；防火墙仅允许 .102 访问 |
| 4 | 虚拟机 A（Win10） | 确认桥接地址 192.168.0.102，测试与 192.168.0.100:8864 连通 |
| 5 | 虚拟机 A → 新版 WinDbg | File → Start debugging → Attach to kernel → EXDI，选 VMware / x64 / Windows |
| 6 | WinDbg | GDB 服务器填写 192.168.0.100:8864，勾选 Break on connections，连接后验证寄存器及反汇编 |
| 7 | 编译端 → Win10 调试 VM | 保存同次编译的原始 EFI、PDB 和源码；附加 .exepath+、.sympath+、.srcpath+ |
| 8 | 目标 EFI / WinDbg | 获取当前 ImageBase / ImageSize；在 EFI 等待输入时 Break，手工 .reload /f |
| 9 | WinDbg | lmvm、x 验证真实 PDB；设置尚未执行的函数断点，g 后回目标 VM 按键 |
| 10 | WinDbg | 断点命中后 .open -a @$ip；逐步执行，调试结束时按第 11 节恢复 |

**本次连接地址：`192.168.0.100:8864`。** 不是虚拟机 B 的 DHCP 地址 `192.168.0.150`，也不是 `127.0.0.1:8864`（除非专门使用 SSH 本地端口转发）。无需串口线，也无需专门添加 VMware Serial Port。

## 1. 调试原理

EXDI（Extended Debugging Interface）使 WinDbg 能够通过 GDB 远程协议与 VMware 的 GDB Stub 通信，访问目标虚拟 CPU 的寄存器、内存及指令。无需等待 Win7 的 Windows 内核、网卡、KDNET 或 KDCOM 初始化。

本指南采用两台实体电脑、各运行一台 VMware 虚拟机的场景：

```text
实体电脑 A：Windows 11（192.168.0.101）
  └─ 虚拟机 A：Windows 10（192.168.0.102，桥接）
       └─ 新版 WinDbg / EXDI
                  |
                  | TCP 192.168.0.100:8864
                  | 可信测试局域网
                  v
实体电脑 B：Windows 11（192.168.0.100）
  └─ vmware-vmx.exe / GDB Stub
       └─ 虚拟机 B：Windows 7 x64（UEFI）
            ├─ DHCP 当前取得地址：192.168.0.150
            └─ 需要调试的 wyefinbp.efi
```

| 设备 | 系统 | 本次 IP | 任务 |
| --- | --- | --- | --- |
| 实体电脑 A | Windows 11 | 192.168.0.101 | 运行调试虚拟机 |
| 虚拟机 A | Windows 10 x64 | 192.168.0.102 | 安装新版 WinDbg、保存 PDB 和源码 |
| 实体电脑 B | Windows 11 | 192.168.0.100 | 运行 VMware GDB Stub |
| 虚拟机 B | Windows 7 x64 | 192.168.0.150（DHCP） | 执行被调试的 EFI |

**WinDbg 连接的是实体电脑 B 的 IP 和 TCP 8864，而不是虚拟机 B 的 DHCP IP。**

原因是服务端运行在实体电脑 B 的 VMware 进程中，而不是 Win7 客户机内。即使 EFI 尚未取得 DHCP 地址、尚未加载 Windows，或者目标虚拟机网卡断开，只要 VMware GDB Stub 正常运行，就具备建立调试连接的条件。

## 2. 环境准备

- 两台实体电脑能通过可信测试局域网互相访问。
- 调试虚拟机 A 采用桥接网络，能访问实体电脑 B 的 IP；NAT 也可能可用，但防火墙规则中的来源地址需按实际 NAT 转换后的地址确定。
- 目标虚拟机 B 已采用 X64 UEFI 固件，可进入 UEFI Shell，或者启动自有测试 EFI。
- 在目标 VM 完全关机时备份 .vmx；建议创建可恢复的测试快照。
- 在 Win10 调试虚拟机中安装支持 EXDI 图形配置的新版 WinDbg。
- 准备对应 EFI、PDB、源码、存在时的中间链接文件和 MAP 文件。

### 2.1 检查新版 WinDbg

微软提供的 EXDI 图形配置从 WinDbg 1.2410.11001.0 起提供。

官方下载：[安装 WinDbg](https://learn.microsoft.com/zh-cn/windows-hardware/drivers/debugger/)。

如需安装，在 Win10 调试虚拟机内使用：

```powershell
winget install --id Microsoft.WinDbg -e
```

也可以通过官方安装器或 Microsoft Store 安装。如果已经安装旧版 WinDbg Classic，无需卸载；旧版和新版可以共存。

在 Win10 中按 Win+R，尝试运行：

```text
WinDbgX.exe
```

若找不到，可在 PowerShell 中检查：

```powershell
where.exe WinDbgX.exe
Get-AppxPackage *WinDbg* | Select-Object Name, Version, InstallLocation
Get-StartApps | Where-Object { $_.Name -like "*WinDbg*" }
winget list WinDbg
```

Get-AppxPackage 没有输出只说明当前用户下没有查到匹配的应用包；并不能单独证明所有用户都未安装。必要时在管理员 PowerShell 中使用 -AllUsers 查询。不要修改 WindowsApps 目录权限以强行启动应用。

## 3. 配置目标 Win7 虚拟机（实体电脑 B）

### 3.1 确认目标固件

在 VMware 中选择目标 Win7 虚拟机：

```text
VM → Settings → Options → Advanced → Firmware type → UEFI
```

保留已正常使用的 UEFI 配置；不要随意把已经按 BIOS/MBR 安装的系统直接切换到 UEFI。针对本方案建议使用专用测试虚拟机。

### 3.2 配置虚拟机网络

如果目标程序需要 PXE、DHCP、TFTP 或其他网络功能，可以在 VM → Settings → Network Adapter 中选择 Bridged，勾选 Connect at power on，使 Win7 虚拟机按实际需要从 DHCP 取得地址。本次获取的地址为 `192.168.0.150`，不要求长期固定。

但 EXDI 调试连接与目标虚拟机的网络地址无关，不需要为 Win7 虚拟机配置固定 IP，也不需要为了 EXDI 修改 DHCP 服务器。

### 3.3 启用 VMware GDB Stub

完全关闭 Win7 虚拟机（不能是挂起），备份虚拟机目录中的 .vmx 文件，退出设置界面后使用文本编辑器修改。

对于 X64 UEFI：

```ini
debugStub.listen.guest64 = "TRUE"
debugStub.listen.guest64.remote = "TRUE"
```

如已有上述配置，修改原值即可，避免同名参数重复。

| 配置项 | 含义 |
| --- | --- |
| debugStub.listen.guest64 | 启用 64 位 GDB Stub |
| debugStub.listen.guest64.remote | 允许来自其他主机的直接 GDB 连接 |
| TCP 8864 | 64 位 GDB Stub 的参考端口 |

若明确调试的是 IA32 目标，VMware 社区资料记录了相应的 guest32、guest32.remote 配置及 TCP 8832；本文按 X64 UEFI 说明。

注意：这些参数来自较早的 VMware 社区公开资料，并非所有 Workstation 17.x 版本及虚拟化后端均保证支持。以实际监听结果为准。

### 3.4 是否需要添加 Serial Port？

**不需要。** EXDI 使用 VMware 的虚拟 CPU 调试接口和 GDB Stub 的 TCP 连接，而不是虚拟串口。

| 配置 | 本文 EXDI | Windows KDCOM 串口调试 | Intel UDK（串口方案） |
| --- | --- | --- | --- |
| VMware Serial Port | 不需要 | 需要 | 需要 |
| Named Pipe | 不需要 | 本机虚拟串口方案需要 | 本机虚拟串口方案需要 |
| debugStub 配置 | 需要 | 不需要 | 不需要 |
| DebugAgentDxe.efi | 不需要 | 不需要 | 需要匹配的调试代理 |
| BCD 内核调试配置 | 不需要 | 需要相应配置 | 不需要 |

如果原有 Serial Port 用于此前 Windows 内核调试，可以保留；如果是仅为 EXDI 新增，可以在关机后删除。

### 3.5 配置实体电脑 B 的防火墙

GDB Stub 能控制虚拟 CPU、访问虚拟机内存，不能将其暴露在不可信网络中。

推荐在隔离的测试局域网内进行直接连接，并保持 Windows 防火墙开启，仅允许调试虚拟机 A 的源地址访问本端口。先确认实体电脑 B 上实际网卡 IP 及当前网络配置文件：

```powershell
ipconfig
Get-NetConnectionProfile
Get-NetFirewallProfile | Select-Object Name, Enabled
```

在实体电脑 B 的管理员 PowerShell 中，根据实际地址配置规则：

```powershell
New-NetFirewallRule -DisplayName "VMware GDB Debug 8864" -Direction Inbound -Protocol TCP -LocalPort 8864 -LocalAddress 192.168.0.100 -RemoteAddress 192.168.0.102 -Profile Private -Action Allow
```

| 参数 | 含义 |
| --- | --- |
| LocalAddress | 实体电脑 B 的局域网 IP |
| RemoteAddress | Win10 调试虚拟机的桥接 IP |
| LocalPort | GDB Stub TCP 端口 |
| Profile | 防火墙规则生效的网络配置文件 |

以上规则假设可信测试网络为 Private；如果实际配置文件不同，应先核实网络性质并配置对应规则，不要把公共网络随意设为私有。还应检查原有是否存在宽泛的允许规则。

如果目前对应的防火墙配置文件已经关闭，创建允许规则不会影响当前是否能连接；但不建议在防火墙关闭状态下将 GDB 端口暴露给整个网络。优先恢复防火墙并使用受限规则，或采用本文第 8 节的 SSH 隧道方式。

### 3.6 启动虚拟机并检查监听

启动 Win7 虚拟机，优先进入 UEFI Shell。以下命令在实体电脑 B 的 Windows 11 上执行：

```cmd
netstat -ano | findstr ":8864"
```

预期示例：

```text
TCP    0.0.0.0:8864    0.0.0.0:0    LISTENING    12345
```

也可以检查：

```powershell
Get-NetTCPConnection -LocalPort 8864 -State Listen
```

如果实际 PID 为 12345，可执行：

```cmd
tasklist /fi "PID eq 12345"
```

确认监听者是目标 VMware 相关进程，例如 vmware-vmx.exe，而非其他程序。

| 结果 | 解释 |
| --- | --- |
| 0.0.0.0:8864 / LISTENING | 监听所有 IPv4 接口；仍需受限防火墙 |
| 192.168.0.100:8864 / LISTENING | 监听指定局域网地址 |
| 127.0.0.1:8864 / LISTENING | 只能直接本机连接；远程配置尚未生效或受版本限制 |
| 无输出 | GDB Stub 可能未启动、配置未生效、后端不支持或端口不同 |
| ESTABLISHED | 已有 TCP 连接；不等于 EXDI 已完成握手 |

如果无监听，应先排查 .vmx、完全关机后重启、端口冲突和 VMware 版本兼容性，不要盲目关闭 Hyper-V/VBS 等宿主机安全功能。

## 4. 配置调试端 Win10 虚拟机（实体电脑 A）

### 4.1 使用桥接网络

在 Win10 虚拟机的 VMware 设置中选择：

```text
VM → Settings → Network Adapter
→ Bridged: Connected directly to the physical network
```

启动 Win10 并运行 `ipconfig`，确认本次实际地址为 `192.168.0.102`。同时检查子网掩码、网关及桥接对应的物理网卡是否正确（多网卡时可在 Virtual Network Editor 中将 VMnet0 桥接到实际使用的网卡）。

实体电脑 A 本身无需设置 GDB Stub；调试虚拟机 A 不需要 Serial Port。

### 4.2 测试 TCP 连接

在 Win10 虚拟机中执行：

```cmd
ping 192.168.0.100
```

Ping 只能判断 ICMP 是否可达。进一步在 PowerShell 中测试：

```powershell
Test-NetConnection 192.168.0.100 -Port 8864
```

预期：

```text
RemoteAddress    : 192.168.0.100
RemotePort       : 8864
TcpTestSucceeded : True
```

True 表示 TCP 层连接成功，并不能保证 GDB-RSP 或 WinDbg EXDI 握手成功。建议在 WinDbg 尚未连接时执行端口测试，避免干扰已有调试会话。

## 5. WinDbg EXDI 连接

在 Win10 调试虚拟机打开新版 WinDbg（不要误打开 WinDbg Classic 或 Intel UDK 启动器），依次选择：

```text
File → Start debugging → Attach to kernel → EXDI
```

| 配置项 | 填写内容 |
| --- | --- |
| Target type | VMware |
| Target architecture | x64 |
| Target OS | Windows |
| Image scanning heuristic size | 先保留默认值；必要时尝试 0xFE - PreNT |
| Gdb server and port | 192.168.0.100:8864（实体电脑 B 的实际 IP） |
| Break on connections | 勾选 |
| Show communication packet log | 初次可不勾选，连接异常时启用 |

Target type 选择 VMware，是因为实际 GDB 服务端由 VMware 提供。Windows 尚未启动不妨碍 EXDI 的底层调试原理。

Image scanning 的 None 不等同于完全关闭所有扫描；Microsoft 文档说明它可能回退到传统映像扫描方式。

点击 OK。出现可输入命令的中断状态（例如 `kd>`）后，验证：

```text
r
u @$ip
```

- r：读取 CPU 寄存器。
- u @$ip：反汇编当前指令地址。
- p：尝试单步执行。
- g：恢复目标运行。

如果虚拟机画面停住，可能只是 CPU 被调试器暂停。先验证上述基础命令，再尝试加载 PDB；UEFI 阶段找不到 NT 内核或普通 Windows 模块列表并不一定意味着连接失败。

## 6. 准备 VS2010 编译产物、PDB 和源码

### 6.1 选择编译模式

EDK II 的旧版本通常在 64 位 Windows 编译环境中使用 VS2010x86 工具链标签，而 X64 目标由 -a X64 指定。以当前项目已经成功使用的工具链为准，检查：

```cmd
findstr /i "TOOL_CHAIN_TAG" Conf\target.txt
findstr /i "VS2010" Conf\tools_def.txt
```

示例命令（替换为实际 DSC 和已配置好的工具链）：

```cmd
build -a X64 -t VS2010x86 -b DEBUG -p MyUefiPkg/MyUefiPkg.dsc
```

如项目支持 NOOPT，可使用它来减少编译器优化带来的源码调试困难。旧版 EDK II、VS2010 工具链的具体配置以项目实际版本为准；不要为此直接更换成不支持 VS2010 的最新 EDK II。

常见调试参数：

| 参数 | 作用 |
| --- | --- |
| /Z7 | 将编译调试信息放在 OBJ 中 |
| /Zi | 生成编译调试信息 |
| /DEBUG（或适合工具链的调试链接选项） | 链接时生成最终 PDB |
| /Od | 关闭编译器优化 |

不要覆盖工具链整行编译参数。先检查现有 DEBUG/NOOPT 配置。

### 6.2 查找 PDB 文件

PDB 不一定与最终 .efi 文件位于同一目录，可能在模块的 DEBUG 或 OUTPUT 子目录。

在编译电脑的 EDK II 根目录中执行：

```cmd
dir /s /b Build\*.pdb
```

如果只查找某个程序：

```cmd
dir /s /b Build\MyBoot.pdb
```

如果使用 PowerShell：

```powershell
Get-ChildItem .\Build -Recurse -Filter MyBoot.pdb
```

如果没有文件，检查 VS2010 工具链的编译和链接标志；实际项目文件名可能不同。

### 6.3 在调试虚拟机保存文件

将匹配的一组文件复制到调试虚拟机 A，而不是必须复制到 Win7 被调试端。

```text
D:\UefiDebug\
├── Symbols\
│   └── MyBoot.pdb
├── Images\
│   ├── MyBoot.efi
│   ├── MyBoot.dll        （如果构建产生中间 PE/COFF 文件）
│   └── MyBoot.map        （如果存在）
└── Source\
    ├── MyBoot.c
    ├── MyBoot.h
    └── 其他源码和头文件
```

被调试端只需运行对应版本的 EFI。调试端应保留同次构建的 PDB、原始 EFI、中间文件和源码快照。不能仅凭文件名相同使用另一次编译的 PDB。

### 6.4 本次实际 VS2010 / EDK II 编译脚本与改名流程

当前项目由 `C:\WFBS\Src` 下的旧版 EDK II 构建。用户本次使用的脚本如下（按实际提供的脚本记录）：

```bat
set wfbspath=c:\wfbs
c:
cd   %wfbspath%\src
call %wfbspath%\src\EdkSetup.bat
copy  uefi\book\AppPkg\AppPkgEfiNbp2.dsc  uefi\book\AppPkg\AppPkg.dsc
build -a X64 -p uefi\book\AppPkg\AppPkg.dsc
rem build -a X64 -p uefi\book\Nt32Pkg\Nt32Pkg.dsc
rem build -a X64 -p StdLib\StdLib.dsc

copy  %wfbspath%\Src\Build\AppPkg\DEBUG_VS2010x86\X64\wyefinbp2.efi  %wfbspath%\src\wyefi2\wyefinbp.efi
pause
```

其中最后一条 copy 将原始 EFI 复制并改名；不会重新链接，也不会因为文件名改变而自动生成新 PDB。

| 文件 / 目录 | 本次实际位置 |
| --- | --- |
| EDK II 根目录 | `C:\WFBS\Src` |
| 原始 EFI | `C:\WFBS\Src\Build\AppPkg\DEBUG_VS2010x86\X64\wyefinbp2.efi` |
| 复制后 EFI | `C:\WFBS\Src\wyefi2\wyefinbp.efi` |
| PDB 目录（本次 WinDbg 已配置） | `C:\WFBS\Src\Build\AppPkg\DEBUG_VS2010x86\X64\WYEfi2\wyefinbp2\DEBUG` |
| 源码目录（本次 WinDbg 已配置） | `C:\WFBS\Src\WYEfi2` |

注意：上表 PDB 目录已在用户的 WinDbg 中通过路径检查，但仍需实际核对文件名和文件存在性；不能仅凭目录名断言 PDB 已生成或匹配。若在另一台机器编译，需要把同次编译产物复制到调试 VM 的对应目录，或者改用调试 VM 上真实存在的路径。这里的路径不是 Win7 目标 VM 内的路径。

编译命令未显式指定 `-b DEBUG -t VS2010x86`，实际默认值来自当前 EDK II 配置和环境变量；本次输出目录显示 DEBUG_VS2010x86。建议检查 `Conf\target.txt` 与 build 输出，不要误以为所有环境的默认值相同。批处理原版未检查 build 是否成功，实际部署前应确认编译完成，避免复制上一次遗留的旧文件；可在 call、copy、build 各步骤后检查 ERRORLEVEL。

在 **Win10 调试虚拟机** 的 PowerShell 中查找相应文件：

```powershell
Get-ChildItem 'C:\WFBS\Src\Build\AppPkg\DEBUG_VS2010x86\X64' -Recurse -File |
    Where-Object { $_.Name -like 'wyefinbp*' } |
    Select-Object FullName, Length
```

如果只需要比较两个 EFI 是否一致，使用 CMD（或在 PowerShell 中明确调用 fc.exe）：

```cmd
fc.exe /b C:\WFBS\Src\Build\AppPkg\DEBUG_VS2010x86\X64\wyefinbp2.efi C:\WFBS\Src\wyefi2\wyefinbp.efi
```

也可用 PowerShell 的 Get-FileHash 计算 SHA256。此比较只验证这两份本地文件，不证明目标 VM 中实际启动的 EFI 一定也是该版本；部署时也应核实实际运行的文件。

## 7. 在 WinDbg 调试过程中添加源码与 PDB

在已经建立 EXDI 连接，目标处于可输入命令的中断状态后执行以下命令。无需重新安装 WinDbg 或重新启动虚拟机。

### 7.1 添加 PDB 搜索目录

```text
.sympath+ D:\UefiDebug\Symbols
.sympath
```

若多个目录：

```text
.sympath+ D:\ProjectA\Debug
.sympath+ D:\ProjectB\Debug
```

| 命令 | 作用 |
| --- | --- |
| .sympath 路径 | 设置符号搜索路径（可能覆盖原路径） |
| .sympath+ 路径 | 追加符号搜索路径 |
| .sympath | 显示当前符号搜索路径 |

填写 PDB 所在目录，不是 PDB 文件名。符号路径应加入真实存放 PDB 的具体子目录，不要假定会自动递归遍历每个构建子目录。

微软公共符号服务器提供 Windows 的系统符号，并不会为自己的 EFI 自动生成 PDB。已有 Windows 符号缓存可以通过 .sympath+ 保留。

### 7.2 添加源码路径

```text
.srcpath+ D:\UefiDebug\Source
.srcpath
```

如保留了完整 EDK II 源码树，也可按实际结构添加：

```text
.srcpath+ D:\edk2\MyUefiPkg
.srcpath+ D:\edk2\MdePkg
.srcpath+ D:\edk2\MdeModulePkg
```

源码路径是用于查找实际源文件的目录。PDB 中保存的源码行号及源文件信息必须与正在执行的 EFI 对应。

### 7.3 添加映像搜索路径

```text
.exepath+ D:\UefiDebug\Images
.exepath
```

这对调试器查找原始 EFI 和匹配的中间 PE/COFF 文件可能有帮助，尤其是目标固件中的映像头或调试目录不可用时。

### 7.4 尝试加载符号

首先查看：

```text
lm
```

若已正确识别 MyBoot.efi：

```text
.reload /f MyBoot.efi
lmvm MyBoot
```

但在 UEFI 阶段，EXDI 没有普通 Windows 内核的模块链表信息，不能期待 EFI 自动出现。先获取 EFI 的真实运行时映像基址和大小，然后尝试：

```text
.reload /f MyBoot.efi=0x7E100000,0x18000
lmvm MyBoot
```

以上基址和大小是示例，必须替换为当前加载的真实值；不要使用磁盘文件长度代替内存映像大小。映像每次加载还可能发生重定位。

微软 .reload 的格式为：

```text
.reload /f Module=Address,Size
```

但语法正确并不保证 EXDI 能识别任意 EFI 格式或加载其 PDB。VS2010 EDK II 生成的最终 EFI 可能和中间 PE 的调试目录不同，请保留匹配构建文件。

### 7.5 如何获得 EFI 的运行时基址

如果可以修改自己的测试 EFI，可以在程序入口或初始化代码中查询 EFI_LOADED_IMAGE_PROTOCOL：

```c
#include <Uefi.h>
#include <Protocol/LoadedImage.h>
#include <Library/UefiLib.h>
#include <Library/UefiBootServicesTableLib.h>

EFI_STATUS
EFIAPI
UefiMain (
  IN EFI_HANDLE ImageHandle,
  IN EFI_SYSTEM_TABLE *SystemTable
  )
{
  EFI_STATUS Status;
  EFI_LOADED_IMAGE_PROTOCOL *LoadedImage;
  UINTN EventIndex;
  EFI_INPUT_KEY Key;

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
  Print (L"Set breakpoint in WinDbg, then press a key.\n");

  do {
    Status = gBS->WaitForEvent (
                    1,
                    &SystemTable->ConIn->WaitForKey,
                    &EventIndex
                    );
    if (EFI_ERROR (Status)) {
      return Status;
    }
    Status = SystemTable->ConIn->ReadKeyStroke (SystemTable->ConIn, &Key);
  } while (Status == EFI_NOT_READY);

  if (EFI_ERROR (Status)) {
    return Status;
  }

  // 在此处或后续测试函数设置断点。
  Print (L"Debug test reached.\n");
  return EFI_SUCCESS;
}
```

以上是独立测试应用入口示例；要确保 INF 包含所需 UefiApplicationEntryPoint、UefiLib、UefiBootServicesTableLib 和 gEfiLoadedImageProtocolGuid，DSC 已映射这些库。更完整的示例请参见同一宿主机调试文档。

在 UEFI Shell 中手动运行自己的测试 EFI，记录实际打印地址，并保留等待输入的时间，让 WinDbg 中断和设置断点。若已通过 EXDI 暂停 CPU，先在 WinDbg 执行 `g` 才能操作 Shell。

例如使用 UEFI Shell 的 `map -r` 刷新映射，再用 `fs0:`、`ls` 查找实际存放 EFI 的卷和目录，进入正确目录后执行 `wyefinbp.efi`。实际卷也可能是 `fs1:`、`fs2:` 等，应以文件列表为准。不要把 Windows 内的 C: 路径当作 UEFI Shell 的路径。无需为了首次调试而替换系统的 bootmgfw.efi。此时 UefiMain 已开始执行，因此不要期待在已经执行过去的入口处重新中断，应选择等待之后尚未执行的函数或指令。

### 7.6 验证符号

```text
lmvm MyBoot
x MyBoot!*
x MyBoot!*UefiMain*
```

查看是否已加载真实匹配的私有 PDB；实际模块名称可能与示例不同，以 lm 和 x 的输出为准。

符号解析正常后，可尝试设置尚未执行的函数的断点：

```text
bp MyBoot!DebugTarget
bl
g
```

DebugTarget 是示例函数名，请替换为实际存在、尚未执行的测试函数。如果 PDB 未加载，可根据准确的当前函数地址尝试设置地址断点：

```text
bp 0x7E101230
```

这同样只是地址示例。不要盲目设置错误地址断点。

### 7.7 打开源码并逐行调试

直接打开文件：

```text
.open D:\UefiDebug\Source\MyBoot.c
```

断点命中后打开当前执行位置的源码：

```text
.open -a @$ip
```

后者需要当前地址属于已识别的映像、PDB 含源码行信息且原始源文件能够找到。

普通打开 .c 文件只能显示文本；只有符号及行号映射建立后，才能在源码窗口对应位置设置源码断点、查看变量或逐行调试。

- p：单步跳过。
- t：单步进入。
- dv：在可用的符号和栈上下文中查看局部变量。
- g：继续运行。

EXDI 没有普通 Windows 内核调试会话的全部上下文，部分命令、数据断点、调用栈及源码变量功能可能不支持。先验证原始寄存器与地址断点，再验证源码调试。

### 7.8 符号加载失败时的排查

```text
!sym noisy
.reload /f MyBoot.efi=0x7E100000,0x18000
lmvm MyBoot
```

再次使用实际基址和映像大小。检查输出是否显示：

- 文件未找到：核对 .sympath、.exepath 和文件所在子目录。
- PDB 不匹配：必须换成同一次构建的符号，不要使用强制忽略匹配的选项。
- 只有导出符号或没有行号：检查是否有私有调试信息以及构建模式。
- 找不到源码：核对 .srcpath 和源码版本。
- 断点不命中：检查符号地址对应当前 EFI 映像，函数是否已经执行，是否优化/内联，以及 EXDI 是否支持该类断点。

日志排查结束后可尝试：

```text
!sym quiet
```

### 7.9 本次实际操作：wyefinbp2.efi 改名后的符号加载

#### 7.9.1 在 EFI 中打印当前加载基址、大小，并等待

第 7.5 节已经给出完整入口示例。若现有 EFI 入口已经获得 ImageHandle，只需在合适位置（ExitBootServices 之前）查询协议并打印：

```c
EFI_STATUS Status;
EFI_LOADED_IMAGE_PROTOCOL *LoadedImage;

Status = gBS->HandleProtocol(
    ImageHandle,
    &gEfiLoadedImageProtocolGuid,
    (VOID **)&LoadedImage
);

if (!EFI_ERROR(Status)) {
    Print(L"ImageBase = %p\n", LoadedImage->ImageBase);
    Print(L"ImageSize = 0x%Lx\n", (UINT64)LoadedImage->ImageSize);

    Print(L".reload /f wyefinbp2.efi=0x%Lx,0x%Lx\n",
          (UINT64)(UINTN)LoadedImage->ImageBase,
          (UINT64)LoadedImage->ImageSize);
}
```

需要 include `<Protocol/LoadedImage.h>`、`<Library/UefiLib.h>`、`<Library/UefiBootServicesTableLib.h>`，并确保相应 INF / DSC 配置存在。若在已有程序中修改，用程序本身的错误处理方式替代此示例的控制流。用户已有等待按键的实现时，可在打印后调用自己的等待函数；否则参考第 7.5 节。

本次实际尝试使用的数值是：

| 字段 | 本次值 |
| --- | --- |
| ImageBase | `0xDF01000` |
| ImageSize | `0x6D2C0` |
| 映像范围末端（不含） | `0xDF6E2C0` |

每次重新启动或重新加载 EFI 都可能改变 ImageBase，必须重新记录真实值。不能把 EFI 的磁盘文件大小当作 ImageSize。

想在入口第一行执行前就下断点时，需要选择不同的时机：例如自有测试加载器调用 LoadImage 后、StartImage 前，使用返回的子 ImageHandle 查询 Loaded Image Protocol，再暂停并设置目标入口/函数断点。仅在入口内部打印地址的办法不能追溯已经执行过的代码。

#### 7.9.2 本次推荐使用原始构建名加载

在 WinDbg 中如果当前目标正在运行，先使用 Break（Ctrl+Break 或图形界面中的中断操作）。EFI 处于等待键盘输入的状态时执行以下命令。

若前一次已经以 wyefinbp 注册了失败的模块，先移除旧登记（这只是 WinDbg 的模块/符号记录，不会卸载 EFI）：

```text
.reload /u wyefinbp.efi
```

如果此前没有这个模块，可以跳过。接着添加真实的映像、符号、源码路径：

```text
.exepath+ C:\WFBS\Src\Build\AppPkg\DEBUG_VS2010x86\X64
.sympath+ C:\WFBS\Src\Build\AppPkg\DEBUG_VS2010x86\X64\WYEfi2\wyefinbp2\DEBUG
.srcpath+ C:\WFBS\Src\WYEfi2
.exepath
.sympath
.srcpath
!sym noisy
.reload /f wyefinbp2.efi=0xDF01000,0x6D2C0
lm
lmvm wyefinbp2
x wyefinbp2!*
```

最后的地址和大小必须替换为每次实际加载值。建议使用原始文件名 wyefinbp2.efi，因为它与原始 EDK II 构建名称一致，且本地映像目录内有这个名字；实际启动的改名文件只要与它字节一致，就可尝试用原始映像关联符号。能否加载仍取决于 EFI 内有效的 PE/COFF 调试信息、PDB 签名/age 匹配及 EXDI 支持情况。

如果想保留实际部署名，另一种可尝试的办法是：

```text
.reload /u wyefinbp2.efi
.exepath+ C:\WFBS\Src\wyefi2
.reload /f wyefinbp.efi=0xDF01000,0x6D2C0
lmvm wyefinbp
x wyefinbp!*
```

两种方式择一，不要同时将同一段内存登记成两个模块。改名本身不会修改 EFI 内部的 CodeView 调试记录，所以无需为了名字一致将原 PDB 手工改名。实际 PDB 可能叫 wyefinbp2.pdb，也可能采用构建系统给出的其他名字，以文件内容及日志为准。

#### 7.9.3 已经遇到的错误与解决顺序

本次用户实际执行：

```text
.reload /f wyefinbp.efi=0xDF01000,0x6D2C0
*** WARNING: Unable to verify timestamp for wyefinbp.efi
Unable to load image wyefinbp.efi, Win32 error 0n2
```

随后 lm 中显示：

```text
00000000`0df01000 00000000`0df6e2c0 wyefinbp T (no symbols)
```

说明 WinDbg 已建立该地址范围的模块记录，但没有成功加载符号。Win32 error 0n2 是十进制错误 2（找不到指定文件），优先核对本地 EFI 文件和 .exepath。单单 .sympath 路径显示 OK 只代表路径通过检查，并不能证明 PDB 已找到或匹配。timestamp 警告也不是单凭一条日志就能断定 PDB 损坏。

排查顺序：

1. 在 Win10 调试虚拟机核实原始 EFI 和 PDB 是否真实存在，避免误用宿主机或 Win7 里的磁盘路径。
2. 核对 `.exepath` 中包含本地原始 EFI 所在目录，`.sympath` 中包含 PDB 所在的具体目录；符号路径不应被误认为会自动递归搜索所有子目录。
3. 比较原始 EFI 与改名后的 EFI 内容，并确认目标运行的是同一次构建。
4. 检查实际目标内存是否能读。在 WinDbg 中执行 `db 0xDF01000 L20`（地址替换为本次 ImageBase）。如果 PE DOS 头仍存在，通常从 4D 5A 开始；头被处理、映像格式差异或内存读取异常时不能仅据此判断整个 EFI 无效。
5. 执行 `!sym noisy` 后重新 .reload /f，观察它具体尝试的 EFI、PDB、符号 ID 与失败原因。
6. 如仍然失败，在 VS2010 对应的 Visual Studio Command Prompt 中检查原始映像（如有中间链接文件，也分别检查）：

```cmd
dumpbin /headers C:\WFBS\Src\Build\AppPkg\DEBUG_VS2010x86\X64\wyefinbp2.efi
```

查看 PE Debug Directory 中的 CodeView 记录（如 RSDS、PDB 路径及标识）。旧版工具链或 GenFw 可能改变/剥离某些调试记录；如果最终映像缺乏可识别的调试信息，需保留同次构建中间 PE、PDB、MAP，核实实际节布局与符号 RVA 后再尝试相关排查，不能直接假定中间 DLL 和最终 EFI 的地址映射相同。

不要用 `.reload /i` 强制接受不匹配 PDB 来掩盖问题。错误符号可能让断点落在错误机器指令上。

#### 7.9.4 验证并进入源码调试

符号加载成功的判断不是 lm 中出现模块，而是：

- `lmvm wyefinbp2` 显示有效的匹配符号信息；最好是带源码行号的私有 PDB。
- `x wyefinbp2!*` 能解析实际存在的函数。
- 选取等待输入之后会执行的函数，用 `u wyefinbp2!实际函数名` 验证反汇编。

设置断点（以下 DebugTarget 仅为函数名示例，先用 x 查实际名称）：

```text
bp wyefinbp2!DebugTarget
bl
g
```

只有执行 g 恢复 CPU 后，才回虚拟机 B 的 UEFI 界面按键，让代码继续执行。命中断点后尝试：

```text
.open -a @$ip
dv
p
t
```

如使用改名后的模块登记，则把以上命令中的 wyefinbp2 改成 wyefinbp。源码行步进、局部变量和调用栈仍取决于匹配 PDB、编译优化以及当前 EXDI 支持。初始目标应先验证地址断点，再验证符号及源码。

结束详细符号日志：

```text
!sym quiet
```

## 8. 备选：使用 SSH 隧道（避免直接暴露 GDB 服务）

如果两台实体电脑处于共享网络，建议采用经过身份验证的 SSH 转发，而不是直接向网络暴露 GDB Stub。

前提：实体电脑 B 已安全配置可访问的 OpenSSH Server，且允许来自授权调试端的连接。

此方案中目标 VM 的 .vmx 保留：

```ini
debugStub.listen.guest64 = "TRUE"
```

取消或设为 FALSE 的 guest64.remote，验证本地监听 127.0.0.1:8864。

在 Win10 调试虚拟机 A 执行（替换 your_user 为目标宿主机上的授权 SSH 用户）：

```cmd
ssh -N -L 127.0.0.1:8864:127.0.0.1:8864 your_user@192.168.0.100
```

保持 SSH 会话运行，完成主机指纹验证和身份认证，在 WinDbg EXDI 中填写：

```text
127.0.0.1:8864
```

这时才可以使用 Win10 虚拟机自己的 127.0.0.1，因为 SSH 在该虚拟机本地建立转发端口。实际 TCP 8864 服务仍位于实体电脑 B。无需额外开启直接访问 GDB 的入站规则。

若 Workstation 根本未成功启动 GDB Stub，SSH 转发不能修复该问题。

## 9. 常见问题

| 现象 | 处理方法 |
| --- | --- |
| WinDbg 找不到 EXDI 页 | 确认打开新版 WinDbgX.exe，核对版本 |
| Win7 虚拟机没有 COM 串口 | 不影响 EXDI；不需要添加 |
| Win7 尚未取得 DHCP IP | 不影响宿主机 GDB 连接 |
| Port 8864 无监听 | 排查 VMX 配置、完全关机、端口占用、虚拟化后端和版本 |
| Port 8864 只监听本机 | 核对 remote 是否生效，或使用 SSH 隧道 |
| TCP 测试失败 | 先核对目标是实体电脑 B，检查真实防火墙配置和 Win10 桥接网络 |
| TCP 测试成功、EXDI 失败 | 核对 GDB Stub 归属、目标类型 VMware / x64、通信日志和版本兼容性 |
| 连接后虚拟机卡住 | 若调试器成功中断 CPU，使用 g 恢复 |
| lm 看不到 EFI | 根据本次加载的映像基址及大小尝试手动注册 |
| PDB 文件有但不能加载 | 核对同次构建、真实映像基址、大小、调试目录及参数 |
| 源码打开但断点不生效 | 检查行号符号、地址映射、调用时机及编译优化 |

## 10. 快速命令清单

实体电脑 B（Win11，目标宿主机）：

```cmd
netstat -ano | findstr ":8864"
```

调试虚拟机 A（Win10）：

```powershell
Test-NetConnection 192.168.0.100 -Port 8864
```

WinDbg EXDI（在目标中断后）：

```text
r
u @$ip
.sympath+ D:\UefiDebug\Symbols
.srcpath+ D:\UefiDebug\Source
.exepath+ D:\UefiDebug\Images
.reload /f MyBoot.efi=0x7E100000,0x18000
lmvm MyBoot
x MyBoot!*
bl
```

本次项目可以用第 7.9 节的实际命令替代以上通用 MyBoot 示例：

```text
.exepath+ C:\WFBS\Src\Build\AppPkg\DEBUG_VS2010x86\X64
.sympath+ C:\WFBS\Src\Build\AppPkg\DEBUG_VS2010x86\X64\WYEfi2\wyefinbp2\DEBUG
.srcpath+ C:\WFBS\Src\WYEfi2
!sym noisy
.reload /f wyefinbp2.efi=0xDF01000,0x6D2C0
lmvm wyefinbp2
x wyefinbp2!*
```

地址为本次已经尝试的值，下次必须重新获取；目录如有移动也必须调整。

| WinDbg 命令 | 作用 |
| --- | --- |
| .sympath+ | 追加 PDB 目录 |
| .srcpath+ | 追加源码目录 |
| .exepath+ | 追加映像搜索目录 |
| .reload /f | 强制加载符号 |
| lm | 查看模块 |
| lmvm MyBoot | 查看指定模块详情 |
| x MyBoot!* | 查找符号 |
| .open -a @$ip | 尝试打开当前指令对应源码 |
| r / u @$ip | 寄存器、反汇编 |
| bp 地址或符号 | 设置断点 |
| bl / bc 0 / bc * | 查看、删除指定、删除全部断点 |
| p / t / g | 单步跳过、单步进入、继续 |
| dv | 查看局部变量（取决于符号和环境） |

## 11. 验收与恢复

- [ ] 两台实体电脑接入可信测试网络。
- [ ] Win10 调试虚拟机安装新版 WinDbg，并能访问目标宿主机。
- [ ] Win7 虚拟机采用 UEFI，并备份 .vmx。
- [ ] 目标宿主机确认 VMware GDB Stub 监听正确端口。
- [ ] 已配置受限的防火墙规则或 SSH 转发。
- [ ] WinDbg EXDI 连接成功，能查看寄存器和指令。
- [ ] 已准备同次编译的 EFI、PDB、源码。
- [ ] 已获得本次实际 EFI 映像加载地址与大小。
- [ ] 地址断点通过验证，若支持，进一步验证符号断点和源码调试（本次记录到手动登记模块，尚未确认 PDB 成功）。
- [ ] 调试结束后删除断点、恢复目标并按需退出调试会话。

不再使用时，完全关闭 Win7 虚拟机并移除添加的 debugStub 配置或恢复备份，重新启动确认端口不再监听。

如果创建了本指南的防火墙规则，可按该规则准确的名称删除；先确认其对应关系：

```powershell
Get-NetFirewallRule -DisplayName "VMware GDB Debug 8864"
Remove-NetFirewallRule -DisplayName "VMware GDB Debug 8864"
```

如果使用 SSH 转发，结束 SSH 会话。避免长期留下可远程连接的调试服务。

## 12. 参考资料

1. [Microsoft：配置 EXDI Debugger Transport](https://learn.microsoft.com/en-us/windows-hardware/drivers/debugger/configuring-the-exdi-debugger-transport)
2. [VMware/Broadcom 社区：EFI Debugging（包含 GDB Stub 和跨主机参数的历史资料）](https://community.broadcom.com/vmware-cloud-foundation/communities/community-home/digestviewer/viewthread?CommunityKey=0c3a2021-5113-4ad1-af9e-018f5da40bc0&MessageKey=297e5acf-7f5e-4f4e-aab0-952d2cdf03a1)
3. [TianoCore：Windows Systems Toolchain Matrix](https://www.tianocore.org/tianocore-wiki.github.io/build-tooling/environment-setup/windows_systems_toolchain_matrix.html)
4. [Microsoft：.reload 重载模块](https://learn.microsoft.com/en-us/windows-hardware/drivers/debuggercmds/-reload--reload-module-)
5. [Microsoft：.srcpath 设置源码路径](https://learn.microsoft.com/en-us/windows-hardware/drivers/debuggercmds/-srcpath---lsrcpath--set-source-path-)
6. [Microsoft：.open 打开源码](https://learn.microsoft.com/en-us/windows-hardware/drivers/debuggercmds/-open--open-source-file-)
7. [Microsoft：New-NetFirewallRule](https://learn.microsoft.com/en-us/powershell/module/netsecurity/new-netfirewallrule)
8. [Microsoft：/DEBUG 生成调试信息](https://learn.microsoft.com/en-us/cpp/build/reference/debug-generate-debug-info)

9. [Microsoft：.exepath 设置可执行映像搜索路径](https://learn.microsoft.com/en-us/windows-hardware/drivers/debuggercmds/-exepath--set-executable-path-)
10. [Microsoft：验证符号与详细符号日志](https://learn.microsoft.com/en-us/windows-hardware/drivers/debugger/verifying-symbols)
11. [UEFI Forum：EFI Loaded Image Protocol](https://uefi.org/sites/default/files/resources/UEFI_2.8_final.pdf#page=353)
