# 第 8 周：综合实践、调试与验收
[返回目录](../README.md) | [上一周](week07.md)

目标：把构建、发现、调用、设备访问、服务发布和退出清理串联起来；形成今后独立读源码的习惯。

## 第 22 课：小项目——可发现的块数据服务（90–120 分钟）
先完成随包三个模块：Provider、Consumer、InspectApp。不要直接 Hook 系统磁盘或替换 ESP。
扩展设计：在个人测试分支新增一个只读 CourseBlockInfo Protocol，使用新 GUID，不改变既有 CourseCounter 的契约。建议接口：
- Revision：接口版本。
- GetBlockSize：返回测试设备逻辑块大小。
- QueryBlock：返回某个测试逻辑数据块的状态（Missing / Downloading / Ready / Failed）。
- ReadReadyBlock：只在数据真实 ready、索引有效、缓冲足够时复制数据，否则返回合适状态。用小型内存模拟数据源（例如 4×32KiB），不替代真实 Block I/O。检查乘法、范围和缓冲长度。
先模拟顺序下载，再模拟第 2 块迟到与失败；不要让查找/读取无限等待。此为独立编程任务，不是现成网络驱动。

## 第 23 课：错误注入与调试（90 分钟）
| 故障 | 操作 | 验收 |
|---|---|---|
| Protocol 不存在 | 不加载 Provider 运行 Consumer | 打印 EFI_NOT_FOUND，无崩溃 |
| GUID 错误 | 测试副本使用另一个有效 GUID | 找不到目标接口 |
| 不兼容版本 | 让 Consumer 期望更高 Revision | EFI_UNSUPPORTED |
| 输入为空 | 在调用契约允许返回错误的情况下传 NULL | EFI_INVALID_PARAMETER |
| 不符合块大小 | 只在自建内存模拟例子测试非法长度 | 明确拒绝，不越界 |
| 介质变化 | 实验中观察热插拔/MediaId 变化（可选） | 不使用陈旧结果 |
| 清理 | 消费者退出后卸载 Provider | 查找失败，无旧指针使用 |

WinDbg/EXDI 或固件 GDB 调试可辅助，但不作为必备条件：优先使用 UEFI Shell、Print / DEBUG、映射文件与实际状态码。若旧 VS2010 版 EXDI 不稳定，记录打印和模块加载地址，不把调试器异常当业务代码已验证。
Print 使用 EDK II 的 L"字符串"；DEBUG 宏需要 DebugLib 映射与可用输出通道。不要把 Windows printf 格式或 KdPrint 直接套用到 UEFI。

## 第 24 课：验收与下一阶段计划（60–90 分钟）
交付自己的实验记录：
1. Build 命令、EDK II 分支/提交、工具链、架构、固件与 VM 网络配置。
2. INF/DEC/DSC 关系图、Handle/Protocol/实例关系图。
3. Provider/Consumer 正常与缺失测试结果，Inspector 设备枚举及读取日志。
4. 资源表：Allocate/Free、Install/Uninstall、CreateChild/DestroyChild、需配对的 Open/Close 和事件清理。
5. 测试盘只读取、未修改 ESP 的确认。
6. 下一阶段架构图：下载块状态、LBA 映射、读请求策略、错误恢复；说明 Boot Services 与 OS 驱动交接边界。

### 结业评价（100 分）
| 项目 | 分数 |
|---|---:|
| Protocol/GUID/Handle 原理说明 | 25 |
| EDK II 构建与 GUID 查找 | 15 |
| 独立驱动发布、应用消费、卸载 | 25 |
| 只读设备枚举与块读取 | 15 |
| 网络 Service Binding/生命周期和扩展设计 | 10 |
| 错误处理、日志、清理和安全试验 | 10 |

建议达到 80 分并能独立解释前四项，再学习标准 Driver Binding 设备驱动、异步网络收发、缓存与 OS 接管。遇到错误回到相应周次修正，不能只凭编译通过判定掌握。
