# 第 7 周：网络协议与 PXE 启动
[返回目录](../README.md) | [上一周](week06.md) | [下一周](week08.md)

目标：识别 SNP、DHCP4、UDP4、MTFTP4、PXE Base Code 的角色；掌握 child handle 和异步 token 生命周期。本周为协议阅读与独立网络实验任务，不提供未验证的完整网络栈代码。

## 第 19 课：网络启动链路（60–90 分钟）
| 协议 | 用途 |
|---|---|
| Simple Network (SNP) | 数据链路层收发帧 |
| Managed Network / IP4 | 管理网络数据收发及 IPv4 |
| DHCP4 | 从 DHCP 服务获取 IPv4 配置 |
| UDP4 / TCP4 | 传输层通信 |
| MTFTP4 | TFTP/MTFTP 文件传输 |
| PXE Base Code | PXE 启动相关操作和数据 |
PXE Base Code 是面向启动环境的上层接口，并不要求应用直接操作每个底层协议。网卡可能有多个相关实例；网络固件支持和配置会影响可用性。
练习：结合已学习的 DHCP 67/68、TFTP 初始请求到 UDP 69，画出 DHCP 配置、启动服务器发现、TFTP 请求与后续传输（后续使用协商产生的传输 ID/端口）的逻辑顺序。不要把所有 TFTP 数据包都当作 69 端口。

## 第 20 课：Service Binding 创建子实例（90 分钟）
DHCP4、UDP4、MTFTP4 常以各自的 Service Binding 提供实例创建能力：
```text
枚举目标网卡关联的 Service Binding
  -> CreateChild(&Child)
  -> OpenProtocol/HandleProtocol(Child, 对应接口 GUID)
  -> Configure/Start/Transmit/Receive 等（依具体接口）
  -> 取消或等待未完成操作；释放 token/event
  -> 关闭需要关闭的访问
  -> DestroyChild(Child)
```
不同协议的 Configure 和 token 类型不同，不要将 DHCP4/UDP4/MTFTP4 的参数混用。DestroyChild 前确保异步操作已完成或已取消并获得完成确认。不能释放缓冲后再等待设备写入。
练习：打开 Protocol/Dhcp4.h、Udp4.h、Mtftp4.h、ServiceBinding.h，分别记录接口函数、token/event、超时及取消相关返回值；参考对应版本 NetworkPkg 的实现。

## 第 21 课：隔离虚拟网络实验（90–120 分钟）
1. 使用 VMware 独立测试网络或 QEMU 隔离网络，仅连接实验 DHCP/TFTP 服务。不要在公司/家庭生产 LAN 启动额外 DHCP 服务器。
2. 在 Shell 通过 `help ifconfig`、`help ping`（如果当前 Shell 支持）观察网卡地址与基本连通性。
3. 观察服务端抓包，区分 DHCP boot 选项与 TFTP 读文件消息。
4. 仅下载一个自己制作的测试文本或 EFI 应用。记录 DHCP 失败、TFTP 超时、文件缺失不同诊断，不执行来源未知的 EFI。
5. 设计不阻塞无限等待的状态机：Idle → Configure → Transfer → Complete/Failed → Cleanup；记录传输 ID、已接收长度、重试次数与错误码。
6. 扩展设计：如何用 32 KiB 块映射表追踪下载块，让未到达的数据可等待并可超时退出，而不是回传伪造成功。
不要在本课程中替换 Windows 启动文件，或宣称已实现操作系统边下载边启动；先验证独立的下载与只读数据映射概念。

### 验收
- [ ] 能区分 SNP、UDP4、DHCP4、MTFTP4 和 PXE Base Code。
- [ ] 能写出 Service Binding 的创建/销毁流程。
- [ ] 能描述异步操作完成前不能释放缓冲的原因。
- [ ] 能解释超时、重试、取消及清理；网络实验记录存入自己的笔记。
参考：[UEFI 2.10 规范](https://uefi.org/specs/UEFI/2.10/) 网络协议各章及 [Service Binding](https://uefi.org/specs/UEFI/2.10/11_Protocols_UEFI_Driver_Model.html)。
