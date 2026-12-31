# 自测与学习进度
[返回首页](README.md)

每节课先读后做，能够解释才打勾；可在自己的 Git 分支修改清单，保留日志。每周 4–6 小时建议时间，不作为硬性要求。

## 8 周学习清单
- [ ] 01：函数指针、Protocol 契约和实例
- [ ] 02：gST/gBS/gRT 和 Boot Services 边界
- [ ] 03：静态库与 Protocol 区别
- [ ] 04：GUID 结构与协议类型
- [ ] 05：INF/DEC/DSC 对应关系
- [ ] 06：AutoGen 和编译错误定位
- [ ] 07：Handle 多对多关系
- [ ] 08：LocateProtocol/GOP
- [ ] 09：LocateHandleBuffer/HandleProtocol/FreePool
- [ ] 10：自定义接口、协议头文件和 DEC
- [ ] 11：Provider 安装与卸载
- [ ] 12：Consumer 查找、调用、缺失测试
- [ ] 13：OpenProtocol 与关系管理
- [ ] 14：Supported/Start/Stop
- [ ] 15：RegisterProtocolNotify/Depex
- [ ] 16：Block I/O 只读实验
- [ ] 17：Disk I/O、Device Path、GPT 设计
- [ ] 18：文件系统只读实验
- [ ] 19：PXE 网络协议层次
- [ ] 20：Service Binding child handle
- [ ] 21：隔离虚拟网络抓包与异步流程
- [ ] 22：块数据服务扩展设计/实现
- [ ] 23：错误注入与调试
- [ ] 24：完整验收报告

## 闭卷思考题（不要背 API 参数）
1. INF 声明 gEfiBlockIoProtocolGuid 就一定会存在 Block I/O 吗？
2. GUID 相同的两个 Block I/O 接口是否一定是同一硬盘？
3. 为什么 LocateProtocol 不适合选定某一块系统盘？
4. 为什么安装协议时不能把入口函数里的局部变量地址发布给其他模块？
5. LocateHandleBuffer 返回什么，需要释放哪个对象？
6. Provider 卸载后能不能继续调用以前保存的函数指针？
7. DSC 和 DEC 在库与 GUID 解析中分别扮演什么角色？
8. 逻辑块大小 4096 字节时，32 KiB 同传块包含多少 LBA？
9. ExitBootServices 成功之后还可以调用 LocateProtocol 吗？
10. Service Binding 为什么需要 DestroyChild？什么时候才能销毁？
11. EFI_ERROR(Status) 与 Status != 0 有什么区别？
12. 不依赖 Driver Binding 的教学 Provider 为什么不等同于控制物理设备的完整标准驱动？

## 参考答案
1. 不一定，构建声明与运行时实例存在不同。
2. 不一定，同一个 GUID 表示协议类型，可有多个设备/分区实例。
3. 它返回第一个匹配接口；应按句柄、设备路径、介质属性等明确选取。
4. 入口返回后栈对象失效；接口及其函数必须在发布期间保持有效。
5. 返回匹配的 Handle 数组，成功后 FreePool 数组；不能释放固件拥有的协议接口。
6. 不能；应先停止使用，解除受管理访问，重新查找当前有效实例。
7. DSC 选择库实现；DEC 声明包提供的 GUID 及公共资源；INF 声明依赖。
8. 32768 / 4096 = 8。
9. 不能再使用 gBS；普通 Boot Services 接口也不保证有效。
10. 释放创建的子实例，完成或取消异步操作并清理关系之后才能销毁。
11. EFI_ERROR 识别错误状态；非零可能是警告，需按 API 文档处理。
12. 该 Provider 只在自己的镜像句柄发布软件服务；标准驱动模型还需管理控制器绑定和完整资源生命周期。

## 推荐实践记录
记录每条命令和真实返回值，注明没有进行过的测试；把编译错误与运行时错误分开记录。
