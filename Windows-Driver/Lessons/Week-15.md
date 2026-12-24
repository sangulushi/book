# 第 15 周｜按需块设备原型与 I/O 依赖

[课程目录](README.md) · [上一周](Week-14.md) · [下一周](Week-16.md)

**课程 43–45，实验 L15 OnDemandDevice。** 目标：在用户态原型验证需求读取、合并请求、有界缓存与失败恢复；明确如何连接一个非启动教学设备。不要宣称这个原型已经能让 Windows 挂载真实系统盘。

## 43｜设备架构选择
三种路线：先用非 PnP 控制设备提供自定义 IOCTL（最易验证）；采用 KMDF 教学设备/队列承接应用读取；真正虚拟存储设备需选受支持的存储接口，完成容量查询、设备枚举、存储命令、对齐、错误、刷新、电源、移除等要求，不是简单实现 READ。

~~~mermaid
flowchart LR
    A["应用读取(offset,length)"] --> B["非启动教学设备 / 用户态模拟"]
    B --> C["请求范围拆分"]
    C --> D["本地缓存与请求调度"]
    D --> E["网络块服务器"]
    E --> D
    D --> B
~~~

建议先把驱动边界内外分别验证。第 3 周 IOCTL 负责“能通信”；第 6 周 CSQ/KMDF 队列负责“能挂起和取消”；第 13–14 周 fetch 负责“能读准确数据”。真正整合时使用受控用户态 broker（服务），驱动只允许指定权限主体操作，不向任意进程开放内核数据/原始盘。

## 44｜状态机与并发
~~~mermaid
stateDiagram-v2
    [*] --> Missing
    Missing --> Fetching: 第一请求占有槽位
    Fetching --> Valid: 完整性校验通过
    Fetching --> Failed: 超时/拒绝/校验失败
    Failed --> Missing: 有界重试
    Valid --> Missing: RAM 缓存淘汰
~~~
同一块未命中时，只有一个 owner 发网络请求；其他请求等待同一个 Future。共享下载不是每个等待者私有，取消某个等待者不能把其他人都取消。下载成功后存入有界缓存，发布结果；失败不设置 Valid，唤醒等待者并释放 in-flight 槽位。整个请求跨块共享 deadline。

配套 [on_demand.py](../Labs/OnDemandBlockDevice/on_demand.py)：
- BlockCache 持 OrderedDict 实现 LRU，默认 16 个块（约 512 KiB 数据）；最多 8 个正在获取的不同块。不包括各请求结果缓冲和解释器开销，真实驱动须另设全局内存预算。
- Lock 保护缓存字典、pending 和计数，但不在锁内执行网络 fetch。线程等待 Future 的期限由读请求决定。
- owner 取得数据后再次校验；缓存失败不保留坏块。owner 自己的期限可能使共享下载失败，其他等待者依策略重新获取（本教学版不自动重试）。
- read_range 仅在全部块成功后返回，避免把不完整数据冒充成功。这里没有持久缓存、写入 overlay、认证服务器、后台预取或 Windows 内核 I/O 集成。

## 45｜防止 I/O 循环依赖

假设系统想读目标盘 X 的某块，过滤驱动调用用户服务；但服务程序/网络依赖 DLL 正好需要从目标盘 X 读取尚未下载的块。结果请求 A 等服务，服务又等请求 B，B 等同一个服务。这比代码层面是否使用异步更重要。

~~~mermaid
flowchart TD
    X["目标系统卷读取"] --> A["按需驱动等待"]
    A --> B["取块服务 / 缓存"]
    B --> C["需要加载 DLL 或访问缓存文件"]
    C --> X
~~~
实验把用户态服务与缓存放在独立、已完整可用的数据源；不让实验控制设备承载它们的启动数据。检查分页、日志、内存、线程创建、网络启动以及认证材料的依赖关系。boot 阶段进一步讨论见 Week-16。

## L15A：运行已提供的用户态原型
终端 A（先按 Week-14 创建 sample.img 和 manifest.json）：
~~~bat
python remote_blocks.py sample.img manifest.json
~~~
终端 B：
~~~bat
python -c "from blockstore import *; from on_demand import BlockCache; c=BlockCache(load_manifest('manifest.json')); print(c.read(32760,20).hex()); print(c.read(32760,20).hex(), c.downloads,c.hits)"
python test_blocks.py
~~~
对 20 字节跨两块读取，首次需下载 2 块；第二次两块命中。运行 test_blocks.py 用合成随机输入检验范围、100 个随机读、4 线程并发同块去重、缓存命中、损坏拒绝。

扩展测试：
- 把 capacity 改为 1；交替读取两个块，应产生淘汰及再次下载。
- 预先进行 read(0,1)，停止服务器，仍在缓存的读取成功，未缓存的请求明确失败；不能无限挂起。
- 多线程分别访问相邻块，记录 downloads、hits、joined、队列满失败、请求耗时；解释为什么 hits 和 joined 不是同一个指标。
- 添加故障注入，fetch 直接抛 TimeoutError 或返回错误摘要，验证 cache/pending 清理。等待线程超时和 owner 失败可能不同，均应有明确结果。
- 记录总 deadline（当前 Python 模型是尽力遵守时间预算，不是内核硬实时保证）。

## L15B：非启动驱动与 broker 整合设计实验（在 VM，未提供完整 SYS）
采用第 9 周 KMDF 的控制接口与第 6 周受管理队列做扩展。以下是设计规格，需基于官方 queue/cancel sample 编码、逐条验证；不要把伪代码直接作为完整驱动。

| IOCTL/操作 | 方向 | 语义 |
|---|---|---|
| READ_RANGE | 测试客户端 → 驱动 | offset/length，挂起直到结果就绪 |
| GET_WORK | 受限 broker → 驱动 | 等待可处理请求，返回不可猜测或有生命周期的请求 ID、块号和版本 |
| SUBMIT_RESULT | broker → 驱动 | 请求 ID、版本、状态、有效数据长度和数据 |
| CANCEL/停止 | 管理与客户端 | 清理对应 open/context 请求，终止未处理任务 |

不要传递裸内核指针到应用。驱动验证每个字段、长度与权限，响应 ID 必须匹配正在运行的请求且不能重放/双重完成。排队的 WDFREQUEST 可由手动队列管理，取消进行中的请求时采用框架可取消协议或其他经过验证的同步设计。取块结果返回后，在允许的上下文复制到原请求缓冲，完成前确认请求仍归当前完成路径所有。对取消与 broker 退出，排队/运行中的请求按状态机收尾，不能只盲目调用 WdfRequestComplete。

实施顺序：
1. 先实现同步模拟 READ_RANGE（使用第 4 周固定 RAM 的确定性数据）。
2. 只实现一条 pending READ + broker 取任务/回填；先本地取块，测试成功、无 broker、取消。
3. 用本周 Python 原型说明算法，将网络/清单逻辑移植到 C++ broker 或用受控用户态测试桥接；确保 broker 和缓存放在非目标设备。
4. 扩展多个请求、同块合并、最长等待、broker 崩溃恢复。每次扩展都保留上一版本测试。
5. 使用 WinDbg 追踪请求 owner 和 I/O 完成，Verifier 验证自己的测试驱动。不得直接把它连接系统启动盘。

## 验收与自测
- [ ] L15A 读取结果与完整基准字节一致。
- [ ] 断开服务器后命中/缺失行为符合预期，坏块不进入缓存。
- [ ] 能定义 L15B 边界接口、ACL、请求所有权、取消和停止流程；逐步实现可作为后续作业。
- [ ] 清楚区分“已有用户态原型”的实测结果、待验证内核整合，以及真正启动盘三种阶段。
- 为什么非启动控制设备能读取并不等于系统能启动？（没有完整存储接口、启动可达性与生命周期保证。）
