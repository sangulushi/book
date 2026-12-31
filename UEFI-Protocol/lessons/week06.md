# 第 6 周：磁盘与文件系统协议
[返回目录](../README.md) | [上一周](week05.md) | [下一周](week07.md)

目标：以只读方式识别虚拟磁盘、读取 LBA0、理解磁盘和分区设备、文件访问层。所有练习只对 VMware/QEMU 测试盘进行，不写入真实磁盘、不替换 ESP 文件。

## 第 16 课：Block I/O（90 分钟）
读头文件 MdePkg/Include/Protocol/BlockIo.h，重点观察：
| 字段 | 意义 |
|---|---|
| MediaId | 当前介质标识，用于 ReadBlocks |
| MediaPresent | 介质是否存在 |
| LogicalPartition | 当前接口是否表示逻辑分区 |
| BlockSize | 每个逻辑块的字节数 |
| LastBlock | 最后一个有效 LBA（从 0 起算） |
| IoAlign | I/O 缓冲地址对齐要求（0/1 无限制；否则为 2 的幂） |
| ReadOnly | 是否只读 |

容量在不溢出的情况下为 (LastBlock+1)×BlockSize；不要默认 512 字节。
ReadBlocks 的 BufferSize 必须为 BlockSize 的整数倍，传入适当的 MediaId，LBA 范围有效且缓冲满足 IoAlign。读取失败不把未初始化缓冲当有效数据。
实验：InspectApp 枚举 Block I/O，并对满足条件的整盘介质读取 1 个逻辑块，输出第 0 块前 16 字节和状态。比较虚拟测试盘和分区。先确认环境只连接测试盘。
思考：每个 32 KiB 同传块包含多少逻辑扇区？512 字节时 64，4096 字节时 8。如果非整数倍，需调整映射策略而不能静默截断。

## 第 17 课：Disk I/O、GPT 与 Device Path（90 分钟）
Disk I/O 接受字节偏移和长度，一般由下层 Block I/O 支撑，适合非整块访问。Device Path 描述设备定位，不能仅依赖 Handle 地址或枚举下标。
GPT：保护 MBR 通常位于 LBA0，主 GPT Header 通常 LBA1；有效性需验证 EFI PART 签名、HeaderSize、CRC32、分区数组范围和 CRC；分区起始 LBA 是相对于其所属磁盘的地址，不是分区内 LBA。
练习：为测试盘设计只读 GPT 验证流程，先核对块大小，再校验范围/整数溢出后读取 LBA1。不把发现 0x55AA 就当 GPT 有效，不执行写回。
扩展：课后自行添加 Device Path 转文本，或把读到的 MBR/GPT 首部与 HxD/ImHex 中同一测试镜像比较。

## 第 18 课：Simple File System（90 分钟）
SimpleFileSystem->OpenVolume 返回根 EFI_FILE_PROTOCOL，文件操作通过 Open/Read/GetInfo/Close 完成。
```text
LocateHandleBuffer(SimpleFileSystemGuid)
  -> HandleProtocol
  -> OpenVolume(&Root)
  -> Root->Open(&File, L"\\COURSE.TXT", EFI_FILE_MODE_READ, 0)
  -> File->Read(&Size, Buffer)
  -> File->Close()
  -> Root->Close()
  -> FreePool(Handles)
```
每步检查返回值；Read 会更新 Size（实际读取字节数），不假定已读满。不要直接把原始磁盘上的分区号当 FS0。练习：在测试 FAT 镜像创建 COURSE.TXT，然后自行编写只读文件验证应用。该扩展未随包提供完整源码。

### 验收
- [ ] 能解释 MediaId、BlockSize、LastBlock、IoAlign。
- [ ] 能读整盘 LBA0 并区分分区的 LBA0。
- [ ] 完成只读 GPT 检查设计及错误路径。
- [ ] 能解释 Block I/O、Disk I/O、Simple File System 的层次差异。
参考：[UEFI 2.10 Media Access](https://uefi.org/specs/UEFI/2.10/13_Protocols_Media_Access.html)。
