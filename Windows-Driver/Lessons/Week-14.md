# 第 14 周｜网络数据块、超时与预取

[课程目录](README.md) · [上一周](Week-13.md) · [下一周](Week-15.md)

**课程 40–42，实验 L14 RemoteBlockStore。** 将上一周的本地读取抽象替换为网络读取，而文件范围切分和完整性校验保持不变。

## 40｜TCP、UDP 与块协议
TCP 提供可靠有序字节流，不保证一次 send 对应一次 recv。UDP 是数据报，不保证可靠或顺序；使用 UDP 要自己定义重试、去重、乱序和拥塞/流量控制。初学用 TCP，先处理明确的消息长度和错误。

教学服务定为 127.0.0.1:9876，只接受本机回环连接。单次连接仅一个 GET block 请求，无写入功能。消息字段使用网络字节序，并不直接发送 C++ struct（避免填充和大小端歧义）。

| 消息 | 字节 | 字段 |
|---|---:|---|
| Request | 4 | ASCII BLK1 |
| | 32 | image ID（SHA-256 原始 32 字节） |
| | 8 | unsigned block index |
| Response | 1 | status：0 成功、非 0 失败 |
| | 4 | payload length |
| | length | 数据（成功时必须等于该块有效长） |

生产协议还应包含协议版本、请求 ID、认证、授权、密钥管理、错误类别以及限流。这份回环协议依赖可信清单确认内容，不认证服务端身份，**不允许直接扩展到开放 LAN/互联网**；真实局域网实验先采用平台 TLS、证书身份验证、ACL 与授权，把源绑定、限速和服务资源纳入安全评审。不要上传真正系统镜像。

C++ Winsock2 常用次序：WSAStartup → socket → connect → send/recv → closesocket → WSACleanup。send/recv 返回的字节数可能小于要求，要循环处理；recv 为 0 是对端有序关闭（尚未收齐则失败）；SOCKET_ERROR 查 WSAGetLastError。网络长度不得直接用于无上限分配。

## 41｜总期限、调度与性能
单次套接字 timeout 不是整个读取的总超时。记录 monotonic deadline，发送/接收之前重新计算剩余时间，重复操作共享该期限。当分块读取失败，应清理、返回明确失败或在预算允许的范围重试，不阻塞无限时间。

下载队列：
- 可见的前台读取优先，多个请求同一块共享 in-flight 请求。
- 后台顺序预取与前台独立限额，优先让前台成功，避免后台填满内存与连接。
- 达到资源上限使用背压或明确定义的错误；不要不断创建 kernel thread。
- 磁盘吞吐与启动延迟不是同一个指标。大量小随机读使尾延迟比带宽更重要。
若每次读取 32 KiB 且 RTT 10 ms、单并发、忽略传输时间，理论约 100 块/秒 = 3.125 MiB/s。并发提高吞吐但增加队列与服务压力；实际测量 P50/P95/P99。

## 42｜Winsock、WSK、NDIS
Winsock2 是用户态 socket API。WSK（Winsock Kernel）提供内核网络 I/O 模型，有注册、provider NPI、socket 操作、IRP/完成上下文等；不能把用户态 SOCKET 或 Winsock 函数直接搬到 SYS。NDIS（Network Driver Interface Specification）是 Windows 网络驱动体系，包含协议、过滤、miniport 等角色。写普通网络传输不必编写 NDIS 驱动。
课程先用用户态 Winsock 同类概念验证协议，再根据设备和启动依赖选择受支持内核网络模型。阻塞操作必须在允许等待的上下文，网络完成回调可能有不同 IRQL。不要在 DPC 自旋等待网络 IRP。

## L14：TCP 回环块服务器与客户端
源码：[remote_blocks.py](../Labs/OnDemandBlockDevice/remote_blocks.py)，依赖第 13 周 blockstore.py。在 Labs/OnDemandBlockDevice 目录打开两个终端，沿用 sample.img 和 manifest.json。

终端 A：
~~~bat
python remote_blocks.py sample.img manifest.json
~~~
终端 B：
~~~bat
python -c "from blockstore import *; from remote_blocks import remote_block; m=load_manifest('manifest.json'); print(read_range(m,32760,20,lambda i:remote_block(m,i)).hex())"
~~~
比对第 13 周读取结果。服务端绑定 127.0.0.1，顺序处理一个连接的请求，listen backlog 不等于并行工作数，因此代码简单、资源受限；仅教学用。数据长度确认后才 receive_exact，verify 比对 manifest 摘要。remaining 计算整个单块传输预算（3 秒）；本地文件 I/O 本身可能阻塞，不能把该进程当硬实时服务。跨块读取总期限在 L15 实现。

异常实验：
1. 停止 A（Ctrl+C），再次运行 B，连接失败应明确报错。
2. 在 A 使用 --delay 4 启动服务端，读取应在约 3 秒预算附近报错（OS 调度影响实际耗时）。停止再以正常参数启动。
3. 使用第 13 周生成的另一版本清单作为客户端输入，服务端必须拒绝 image ID 不匹配。
4. 用 corrupted.img（只修改独立样本的副本）和原清单启动 A，访问损坏块必须失败并且不能标为 Valid。
5. 对 B 的多个顺序及随机读请求计时。使用 time.perf_counter，按秒计时；记录中位数和 95/99 百分位，样本数至少数百才有讨论意义。测试限额、断开和尾部长度。

Wireshark 可观察本机回环（Windows 需支持 loopback 的捕获适配器），过滤 tcp.port == 9876。只采集测试协议。实测包数量与 recv 次数不必一致。

## 作业：移植到 C++ 消息结构
使用独立编码函数写 big-endian 64 位索引（8 字节），先读取固定 5 字节 response header，检查 status/length 后再分配；避免把 size_t/char* 当 wire 字段。recv_exact 检查 EOF 和总期限，协议长度以 MAX_BLOCK/有效尾长约束。保留 manifest hash，算错拒绝，不无限重试。

## 自测与验收
- TCP 是否能把消息边界保持和 UDP 一样？（不能，应用层分帧。）
- 为什么需要 image ID？（旧镜像或不同版本的块不能混用。）
- WSK 和 NDIS 是否等价？（不同接口层与职责。）
- [ ] 回环 TCP、断开、错误摘要、错误版本和超时路径能解释。
- [ ] 测量至少一组命中与未命中延迟；下一周验证去重和总期限。
- [ ] 能解释为什么正式 LAN 网络需要认证与传输安全。

参考：[Introduction to Winsock Kernel](https://learn.microsoft.com/windows-hardware/drivers/network/winsock-kernel4) · [网络驱动文档](https://learn.microsoft.com/windows-hardware/drivers/network/)
