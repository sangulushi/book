# Protocol 速查与源码阅读导航
[返回首页](README.md)

不必记住所有名字：先判断功能类别，再找 MdePkg/Include/Protocol 及其他 Package 的 Include/Protocol，最后对照 UEFI 规范。关键参数和返回值以正在使用的固件及头文件版本为准。

## 协议数据库操作（gBS）
| 函数 | 用途 | 生命周期提示 |
|---|---|---|
| LocateProtocol | 找第一个匹配实例 | 接口归提供者；不拥有接口 |
| LocateHandleBuffer | 枚举匹配 Handle | 成功返回句柄数组需要 FreePool |
| HandleProtocol | 从指定 Handle 获取接口 | 不延长接口生命周期 |
| ProtocolsPerHandle | 获得 Handle 上的协议列表 | 释放成功返回的数组 |
| OpenProtocol | 按属性获取/测试/跟踪接口 | 按属性和约定执行 CloseProtocol |
| OpenProtocolInformation | 查看已打开信息 | 释放返回数组 |
| CloseProtocol | 关闭对应的已打开关系 | 参数匹配，非卸载协议 |
| InstallProtocolInterface | 给 Handle 安装接口 | 接口在注册期间有效 |
| InstallMultipleProtocolInterfaces | 批量安装接口 | GUID/接口成对，以 NULL 结束 |
| UninstallProtocolInterface | 删除接口 | 成功后才可释放自有接口资源 |
| ReinstallProtocolInterface | 替换接口 | 遵循规范的已打开关系处理 |
| RegisterProtocolNotify | 注册安装通知 | Event/上下文生命周期要匹配 |

## 常见标准协议
| 头文件（MdePkg/Include/Protocol） | GUID C 名称 | 用途 |
|---|---|---|
| BlockIo.h | gEfiBlockIoProtocolGuid | 逻辑块读写 |
| DiskIo.h | gEfiDiskIoProtocolGuid | 字节偏移读写 |
| SimpleFileSystem.h | gEfiSimpleFileSystemProtocolGuid | 文件卷访问 |
| DevicePath.h | gEfiDevicePathProtocolGuid | 设备路径 |
| GraphicsOutput.h | gEfiGraphicsOutputProtocolGuid | 显示模式与图像 |
| LoadedImage.h | gEfiLoadedImageProtocolGuid | EFI 镜像信息 |
| DriverBinding.h | gEfiDriverBindingProtocolGuid | Supported/Start/Stop |
| SimpleNetwork.h | gEfiSimpleNetworkProtocolGuid | 帧收发 |
| Dhcp4.h | gEfiDhcp4ProtocolGuid | DHCP |
| Udp4.h | gEfiUdp4ProtocolGuid | UDP4 |
| Tcp4.h | gEfiTcp4ProtocolGuid | TCP4 |
| Mtftp4.h | gEfiMtftp4ProtocolGuid | TFTP/MTFTP |
| PxeBaseCode.h | gEfiPxeBaseCodeProtocolGuid | PXE |
| SimpleTextIn.h | gEfiSimpleTextInProtocolGuid | 键盘输入 |
| SimpleTextOut.h | gEfiSimpleTextOutProtocolGuid | 文本输出 |

Service Binding 通常采用不同服务专有 GUID（例如 gEfiUdp4ServiceBindingProtocolGuid），子句柄上使用对应的功能 Protocol GUID（gEfiUdp4ProtocolGuid），二者不要混淆。

## 常用 EFI_STATUS 的处理
| 返回值 | 常见含义 |
|---|---|
| EFI_SUCCESS | 功能完成 |
| EFI_NOT_FOUND | 无匹配项（语义看调用函数） |
| EFI_INVALID_PARAMETER | 参数非法 |
| EFI_UNSUPPORTED | 该接口或操作不支持 |
| EFI_OUT_OF_RESOURCES | 内存等资源不足 |
| EFI_NO_MEDIA | 无可用介质 |
| EFI_MEDIA_CHANGED | MediaId 已变化 |
| EFI_BAD_BUFFER_SIZE | 缓冲区大小不合要求 |
| EFI_ACCESS_DENIED | 请求的访问或关系不允许 |
| EFI_TIMEOUT | 操作超时 |

使用 EFI_ERROR(Status) 判断错误；警告返回值根据 API 契约处理，不能把非零一律当成错误。UEFI Print 的 %r 可以用于显示 EFI_STATUS 名称。

## 文档
- [UEFI 2.10 Boot Services §7.3](https://uefi.org/specs/UEFI/2.10/07_Services_Boot_Services.html)
- [UEFI 2.10 Driver Model §11](https://uefi.org/specs/UEFI/2.10/11_Protocols_UEFI_Driver_Model.html)
- [UEFI 2.10 Media Access §13](https://uefi.org/specs/UEFI/2.10/13_Protocols_Media_Access.html)
- [完整 UEFI 规范索引（含网络章节）](https://uefi.org/specifications)
- [EDK II INF 规范](https://tianocore-docs.github.io/edk2-InfSpecification/)
- [EDK II DSC 规范](https://tianocore-docs.github.io/edk2-DscSpecification/)
- [EDK II 官方源代码](https://github.com/tianocore/edk2)
- [UEFI 包 GUID 声明 MdePkg.dec](https://github.com/tianocore/edk2/blob/master/MdePkg/MdePkg.dec)
- [标准协议头文件目录](https://github.com/tianocore/edk2/tree/master/MdePkg/Include/Protocol)

对旧 EDK II 源码，优先对照其本地版本而非直接复制 master 的实现。教学代码为本课程原创，没有复制完整固件驱动实现。
