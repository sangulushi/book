# 第 2 周：GUID、DEC、INF、DSC 与 AutoGen
[返回目录](../README.md) | [上一周](week01.md) | [下一周](week03.md)

目标：知道 GUID 的意义、构建期如何解析名字，以及运行时如何通过 GUID 找实例。

## 第 4 课：GUID 是协议类型的标识（60 分钟）
GUID 是 128 位标识符。相同协议契约应使用相同 GUID，不同实例允许同 GUID 挂在不同 Handle 上；不要为每个磁盘生成一个新的 Block I/O GUID。
EFI_GUID 是结构体，不能用两个指针地址是否相等判断两个 GUID 值相等。可用 CompareGuid（需要相应库映射）或规范化打印 %g。
在 MdePkg.dec 搜索 gEfiBlockIoProtocolGuid，在 Include/Protocol/BlockIo.h 查找 extern 声明和接口结构体。注意 GUID 字段的表示与原始字节序，不需要背诵数值。

练习：在 Windows PowerShell 运行 `[guid]::NewGuid()`，把生成的值写成 EFI_GUID 的字段布局。不要修改现有标准 GUID。

## 第 5 课：INF/DEC/DSC 各做什么（90 分钟）
- DEC 的 [Protocols] 声明 C 名称对应的 GUID；[Includes] 声明包的公共头目录。
- INF 的 [Packages] 声明依赖的 DEC；[Protocols] 声明源代码涉及的 GUID；[LibraryClasses] 声明所需库类。
- DSC 的 [LibraryClasses] 选择库实现；[Components] 列出构建模块。可从 build 的 -p 或 Conf/target.txt 的 ACTIVE_PLATFORM 找实际使用的 DSC。
- [Protocols] 不是安装命令。CONSUMES / PRODUCES 是描述用途的注释；DXE 的 [Depex] 是调度依赖，不能让不存在的设备出现。

示例：
```ini
[Packages]
  MdePkg/MdePkg.dec
[LibraryClasses]
  UefiLib
  UefiBootServicesTableLib
[Protocols]
  gEfiGraphicsOutputProtocolGuid ## CONSUMES
```
用 Source Insight Search Project 或 CMD 搜索：
```cmd
findstr /s /i /n /c:"gEfiGraphicsOutputProtocolGuid" *.dec *.inf
findstr /s /i /n /c:"UefiBootServicesTableLib|" *.dsc *.inc
```
搜索结果包含许多平台，构建只使用被选中的 DSC 及其 include 和适用规则。

## 第 6 课：跟踪 AutoGen 与链接（90 分钟）
1. 按 [实验说明](../labs.md) 编译 InspectApp，记录 build 输出 Active Platform / Active Module。
2. 在 Build 目录搜索 AutoGen.c、AutoGen.h 和 .map；观察 GUID 的生成定义、入口包装、链接信息（文件位置随版本和平台变化）。
3. 在测试副本里暂时移除 INF 的 gEfiGraphicsOutputProtocolGuid 声明再重编。记录实际错误；若其他库也引用同 GUID，可能仍链接成功，不能据此断言 INF 可省略。
4. 恢复配置。再在副本尝试错误的 GUID 名称并观察诊断。
5. 比较瞬间找到构建 GUID 与运行时 LocateProtocol 返回 EFI_NOT_FOUND：前者是构建资源，后者是数据库没有匹配实例。

### 验收
- [ ] 能从 INF 找到对应 DEC、头文件和构建输出。
- [ ] 能解释为什么不需要在 DSC 为每一个 Protocol 写库映射。
- [ ] 能区分编译错误、链接错误和运行时 EFI_STATUS。
- [ ] 恢复所有故意破坏的配置。
参考：[INF 规范](https://tianocore-docs.github.io/edk2-InfSpecification/)；[DSC 规范](https://tianocore-docs.github.io/edk2-DscSpecification/)；MdePkg/MdePkg.dec。
