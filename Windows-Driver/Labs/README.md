# Windows 驱动课程实验文件

[返回正式课目录](../Lessons/README.md)

本目录包含课程中可独立复制的教学 C/C++ 源文件与第 13–15 周的 Python 3.8+ 可运行验证代码。没有预编译 SYS/EXE、真实镜像、签名私钥或产品代码。

| 实验 | 源文件 | 使用方式 |
|---|---|---|
| L01 | [HelloDriver.c](L01-HelloDriver/HelloDriver.c) | WDM 空项目，按第 1 周 |
| L02 | [CourseCtl.c](L02-ControlDevice/CourseCtl.c) · [OpenCtl.cpp](L02-ControlDevice/OpenCtl.cpp) | WDM 项目（链接 Wdmsec.lib）+ 普通 EXE |
| L03 | [CourseCtl.c](L03-IoctlEcho/CourseCtl.c) · [CourseProtocol.h](L03-IoctlEcho/CourseProtocol.h) · [IoctlClient.cpp](L03-IoctlEcho/IoctlClient.cpp) | 驱动与客户端共用头文件 |
| L04 | [CourseCtl.c](L04-MemoryDevice/CourseCtl.c) · [CourseProtocol.h](L04-MemoryDevice/CourseProtocol.h) · [MemoryClient.cpp](L04-MemoryDevice/MemoryClient.cpp) | WDM RAM 设备，观察实际传入偏移 |
| L09 | [CourseKmdf.c](L09-KmdfEcho/CourseKmdf.c) · [CourseProtocol.h](L09-KmdfEcho/CourseProtocol.h) | KMDF 项目 + 自己匹配的安全 INF，枚举接口路径 |
| L13–15 | [OnDemandBlockDevice](OnDemandBlockDevice/README.md) | 普通 Python 3 标准库，合成文件与回环 TCP |

驱动源文件尚未在真实 WDK 构建、签名与加载环境验证。源文件不含 .sln/.vcxproj/.inf；按每周正文创建匹配目标 OS 的项目。早期项目统一使用 C 源文件，客户端使用 C++。L02–L04 复用同名设备/服务，测试时一次只安装一个版本，停止并清理旧驱动后再更换。所有实验只在自己控制且快照可恢复的 VM 中完成。对于 L05–L08、L10–L12 和 L15B/L16 请阅读对应周的实践步骤、官方样例链接与边界，不将片段误作可部署完整驱动。
