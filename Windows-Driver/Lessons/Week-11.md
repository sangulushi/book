# 第 11 周｜磁盘、GPT、FAT32 与系统镜像

[课程目录](README.md) · [上一周](Week-10.md) · [下一周](Week-12.md)

**课程 31–33，实验 L11 DiskInspect。** 从这一周开始接近真实项目，但仅操作普通镜像文件和独立测试盘的只读查询。

## 31｜Sector、LBA、Cluster、Block
| 名称 | 含义 |
|---|---|
| Logical sector | 对设备寻址的基本扇区大小，查询获得，如 512 或 4096 字节 |
| Physical sector | 介质内部实际物理扇区大小；512e 可能为 4096 |
| LBA | 逻辑扇区序号，从 0 开始 |
| Cluster | 文件系统分配单元，通常若干扇区 |
| Image block | 镜像工具自定义分块，例如 32 KiB |

公式：byteOffset = LBA × logicalSectorSize；blockIndex = byteOffset / blockSize；inBlockOffset = byteOffset % blockSize。若 512 字节逻辑扇区、32 KiB 块，64 个扇区一块。LBA 65 = 33280 字节，落入块 1，块内偏移 512。若 4Kn，32 KiB 仅 8 个扇区。

读取起始 32760、长度 20 时，第一块读 8 字节，第二块读 12 字节。所有运算以足够宽整数进行且先检查边界。一个读取不是固定一块。

## 32｜GPT、分区、卷和文件系统
~~~text
整盘 LBA 0: Protective MBR（GPT 保护性 MBR）
LBA 1: Primary GPT header
接下来: GPT partition entry array（位置由 header 声明）
可用 LBA 区: ESP (FAT) / MSR / Windows 数据分区 / 恢复等
磁盘尾部: backup entry array + backup GPT header
~~~
GPT Header 包含 signature "EFI PART"、header size、CRC32、current/backup LBA、first/last usable LBA、entry LBA/count/size 与 entries CRC32。GPT Entry 包含类型 GUID、唯一 GUID、起止 LBA、属性、名称。UEFI Windows 常见 ESP 存放 EFI 启动文件；MSR 是微软保留分区，不是 EFI 启动文件分区。Windows 系统卷存在 NTFS 等文件系统元数据。

FAT BPB 常见字段：偏移 0x0B 两字节 bytes/sector（00 02 小端=512），0x0D sectors/cluster，0x0E reserved sectors，0x10 number of FATs，FAT32 常用 0x24 FAT size、0x2C root cluster。字段是否有效由 FAT 类型与范围决定，不能仅依据标签字符串判断 FAT32。

## 33｜镜像格式与最小磁盘
整盘原始镜像按扇区顺序存储，完整容量与目标盘要求直接关联；已用块镜像可能另存位图、块映射与数据文件。假设自定义三件套：
- DiskBitmap：块是否需要保存（定义位序与缺失含义）。
- OsMap：按序列记录实际块编号。
- DiskData：按 OsMap 记录顺序拼接数据。
这些不是 Windows 统一格式，必须有明确定义。位图为 1 不能直接推断最后一块已下载，不能把“未被保存”都等同已知零块。压缩镜像还需要数据位置与长度表。

100 GiB / 32 KiB = 3,276,800 块，单比特位图 409,600 字节（400 KiB），不含头部；64 位块编号数组若保存全部块，则 25 MiB。实际用量取决于格式。已用块的数据总长度不代表目标磁盘最小容量；如果最后必要块位于磁盘末端，要保持布局或可靠缩小文件系统/分区并更新 GPT。在线复制运行中的系统卷应通过受支持的一致性快照机制或离线获取，避免写中读到混合版本。

## L11A：Windows 只读磁盘信息
在 VM 中额外添加独立虚拟磁盘，确认编号和容量。PowerShell 管理员：
~~~powershell
Get-Disk | Select Number,FriendlyName,PartitionStyle,Size,LogicalSectorSize,PhysicalSectorSize
Get-Partition -DiskNumber <测试盘编号> | Format-Table
~~~
将占位值改为实际测试盘编号。Get-Disk/Get-Partition 主要用于较新 Windows；Win7 可用磁盘管理、diskpart 的 list disk/list partition（只读命令）。不使用 clean、format 或写原始盘。本实验可在只读普通镜像完成 GPT 解析。

C++ 用户态查询思路：CreateFileW 打开明确的 \\.\PhysicalDriveN（反斜杠需 C++ 转义，GENERIC_READ、FILE_SHARE_READ|FILE_SHARE_WRITE、OPEN_EXISTING），用 DeviceIoControl IOCTL_DISK_GET_DRIVE_GEOMETRY_EX 得到逻辑扇区大小和容量；用 IOCTL_STORAGE_QUERY_PROPERTY 的 StorageAccessAlignmentProperty 获取物理/逻辑对齐属性；用 IOCTL_DISK_GET_DRIVE_LAYOUT_EX 获取分区布局。动态输出缓冲按返回大小与版本重新验证、处理 ERROR_INSUFFICIENT_BUFFER/MORE_DATA，查询失败不猜测大小；CloseHandle。**不执行原始写入。**

## L11B：可运行的 GPT 镜像文件解析练习（Python 3，独立 .py）
此工具只读普通文件，故意限制最大表长；检查主 GPT header/entries CRC 与边界，并显示分区。不完整实现 GPT 所有约束，备用 GPT 校验作扩展练习。
~~~python
import argparse, os, struct, uuid, zlib

def inspect(path, sector):
    cap = os.path.getsize(path)
    if sector not in (512, 4096) or cap % sector or cap < sector * 3:
        raise ValueError("invalid capacity or sector")
    sectors = cap // sector
    with open(path, "rb") as f:
        def get(off, n):
            if off < 0 or n < 0 or off > cap or n > cap-off:
                raise ValueError("range")
            f.seek(off)
            data = f.read(n)
            if len(data) != n: raise IOError("short read")
            return data
        h = get(sector, sector)
        if h[:8] != b"EFI PART": raise ValueError("not primary GPT")
        size, crc = struct.unpack_from("<II", h, 12)
        if not 92 <= size <= sector: raise ValueError("header size")
        tmp = bytearray(h[:size])
        tmp[16:20] = bytes(4)
        if zlib.crc32(tmp) & 0xffffffff != crc: raise ValueError("header CRC")
        current, backup, first, last = struct.unpack_from("<QQQQ", h, 24)
        entries, count, length, ecrc = struct.unpack_from("<QIII", h, 72)
        if current != 1 or backup != sectors-1 or not 1 < first <= last < backup:
            raise ValueError("header ranges")
        total = count*length
        if not count or length < 128 or length%8 or total > 32*1024*1024:
            raise ValueError("entry table size")
        if entries < 2 or entries*sector+total > first*sector:
            raise ValueError("entry table range")
        table = get(entries*sector, total)
        if zlib.crc32(table) & 0xffffffff != ecrc:
            raise ValueError("entries CRC")
        spans = []
        for i in range(count):
            e = table[i*length:(i+1)*length]
            if e[:16] == bytes(16): continue
            a,b = struct.unpack_from("<QQ",e,32)
            if not first <= a <= b <= last: raise ValueError("partition range")
            spans.append((a,b))
            name=e[56:128].decode("utf-16-le",errors="replace").split("\0")[0]
            print(i, uuid.UUID(bytes_le=e[:16]), a,b,repr(name))
        spans.sort()
        if any(x[1]>=y[0] for x,y in zip(spans,spans[1:])):
            raise ValueError("overlapping partitions")
        print("Primary GPT basic checks OK; backup not yet checked")

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("image")
    p.add_argument("--sector",type=int,default=512)
    a=p.parse_args()
    inspect(a.image,a.sector)
~~~
在独立镜像运行 python inspect_gpt.py test.img --sector 512；若文件包含的是单分区而非整盘，不存在 GPT 是合理结果。对备用 GPT 扩展：读取 backup LBA 的头，重新校验 CRC，检查 current/alternate LBA 对调、disk GUID、usable range、entry table 内容/CRC，正确判断两头不一致；不要自动修复。

## 自测与验收
- LBA 64、扇区 512、块 32 KiB，哪个块？（第 1 块，0 起算。）
- 为什么分区内部 cluster 不等于整盘 block？（地址起点、大小和职责不同。）
- [ ] 查询独立测试盘逻辑/物理扇区，核对 512e/4Kn。
- [ ] 解析整盘镜像的 GPT，验证 CRC、分区边界并扩展备用校验。
- [ ] 用位图算保存块数、数据长度与最高必要 LBA，说明最小目标盘的限制。

参考：[IOCTL_DISK_GET_DRIVE_GEOMETRY_EX](https://learn.microsoft.com/windows-hardware/drivers/ddi/ntdddisk/ni-ntdddisk-ioctl_disk_get_drive_geometry_ex) · [Storage alignment descriptor](https://learn.microsoft.com/windows-hardware/drivers/ddi/ntddstor/ns-ntddstor-_storage_access_alignment_descriptor)
