# 第 3 周：Handle 数据库与查找接口
[返回目录](../README.md) | [上一周](week02.md) | [下一周](week04.md)

目标：熟练使用 LocateProtocol、LocateHandleBuffer、HandleProtocol；认识同类型的多个实例。

## 第 7 课：Handle 和 Protocol 的多对多关系（60 分钟）
一个 Handle 可挂多种 Protocol；同一种 Protocol GUID 可在多个 Handle 上出现。EFI_HANDLE 是固件管理的不透明令牌，不能自行解引用或用数值判断磁盘身份。
举例：磁盘 Handle 可能有 Block I/O、Disk I/O、Device Path；分区又可能有自己的 Block I/O、文件系统等。一个磁盘和其分区并非同一实例。

实验：UEFI Shell 使用 `help dh`、`dh`、`map -r` 观察现有设备句柄和文件系统映射，任选两个 Handle 并比较其协议组成。Shell 实现与版本的输出会不同。FS0 不是永久设备编号。

## 第 8 课：LocateProtocol 获取第一个实例（60–90 分钟）
```c
EFI_GRAPHICS_OUTPUT_PROTOCOL *Gop = NULL;
EFI_STATUS Status = gBS->LocateProtocol(
  &gEfiGraphicsOutputProtocolGuid, NULL, (VOID **)&Gop);
if (!EFI_ERROR(Status) && Gop != NULL) {
  // 在 Boot Services 有效且实例未卸载时才使用。
}
```
参数 1 是 GUID 的地址，参数 2 为通知注册相关筛选键（常规搜索 NULL），参数 3 接收接口指针。不能假定第一个接口是特定控制台或指定设备。
练习：在 InspectApp 中查看 GOP 当前分辨率。没有 GOP（例如某些 headless 环境）时，打印 EFI_STATUS 并允许继续磁盘检查，不把缺失视为崩溃。

## 第 9 课：枚举多个 Handle（90 分钟）
调用 LocateHandleBuffer(ByProtocol, GUID, NULL, &Count, &Handles) 获取句柄数组，再 HandleProtocol(Handles[Index], GUID, &Interface)。
- 数组来自固件分配；成功时最终 FreePool。
- 单个句柄查找失败要独立处理。
- 不要 FreePool 接口指针；它属于提供者。
- 如果调用 ProtocolsPerHandle，成功返回的数组也需要 FreePool，但数组指向的 GUID 对象不自行释放。
- HandleProtocol 与 LocateProtocol 适合快速、短期的教学查询；在标准驱动模型中，按用途采用 OpenProtocol 跟踪关系。

实验：编译运行 [InspectApp](../ProtocolCoursePkg/InspectApp/InspectApp.c)，比较只有一个虚拟磁盘与添加第二块空测试虚拟盘后的输出。记录 LogicalPartition 和 BlockSize；不能只用枚举顺序判断系统盘。

### 验收
- [ ] 能解释 LocateProtocol 只匹配一个实例。
- [ ] 能枚举多块测试盘和分区；每个 Handle 独立检查返回值。
- [ ] 正确释放句柄数组。
- [ ] 能说出 EFI_NOT_FOUND 和 EFI_INVALID_PARAMETER 常见原因。
参考：UEFI 2.10 [Boot Services](https://uefi.org/specs/UEFI/2.10/07_Services_Boot_Services.html) §7.3。
