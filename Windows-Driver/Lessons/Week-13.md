# 第 13 周｜镜像块映射与本地缓存

[课程目录](README.md) · [上一周](Week-12.md) · [下一周](Week-14.md)

**课程 37–39，实验 L13 LocalBlockStore。** 从此进入按需下载项目。先证明块索引、映射及数据一致性，暂时不涉及驱动。课程配套 Python 3.8+ 参考实验可运行于 Windows/Linux，便于立即验证数学和协议；你的 C++ 产品可按同样接口移植。

## 37｜镜像格式设计
一个镜像由不可变版本标识、容量、块大小、块索引、每块摘要构成。块可按编号存储，也可按实际数据位置保存。本周采用原始文件 + SHA-256 manifest，索引隐含为数组下标；这是教学格式，不是对任意现有 OsMap 格式的解析器。

~~~json
{
  "version": 1,
  "size": 98323,
  "block_size": 32768,
  "sha256": ["每块64位十六进制摘要，示例占位"]
}
~~~
上述 JSON 仅展示结构，真实数组必须有 4 个摘要。镜像总容量可大于当前已下载数据量。用 canonical JSON 的 SHA-256 标识镜像版本，服务器和客户端持有同一可信 manifest。单纯 SHA-256 摘要只提供对可信清单的完整性验证，不提供清单来源认证；正式系统需要可信分发/签名以及加密身份认证。制作 manifest 时输入必须冻结或是离线的一致镜像；即使文件大小没变，写入内容也可能变化。

状态设计：
| 状态 | 含义与读取行为 |
|---|---|
| Missing | 缺失，不允许伪造零 |
| Fetching | 一个获取操作，其他请求共享等待 |
| Valid | 已校验有效，可读 |
| Zero | 仅由可信清单明确标记，才可合成零 |
| Dirty | overlay 中修改过的数据，覆盖基础镜像 |
| Failed | 错误或期限到，依策略重试/返回错误 |

1 bit 只有两种状态。真实项目用 bitmap 表示已持久化有效与否，额外状态表处理 Fetching/Failed/Dirty。

## 38｜跨块区间
假设 B=32768，offset=32760，length=20。
| 步骤 | 当前 offset | block | in-block | take |
|---|---:|---:|---:|---:|
| 1 | 32760 | 0 | 32760 | 8 |
| 2 | 32768 | 1 | 0 | 12 |

核心算法如下（C++ 伪代码风格，fetch 必须验证并返回确切有效块）：
~~~cpp
// 先检查 offset <= capacity && length <= capacity - offset
while (length != 0) {
    uint64_t index = offset / blockSize;
    size_t within = static_cast<size_t>(offset % blockSize);
    auto data = fetchValidatedBlock(index); // 返回有所有权的缓冲
    if (within >= data.size()) throw ReadError();
    size_t take = static_cast<size_t>(std::min<uint64_t>(
        length, data.size() - within));
    append(data.data() + within, take);
    offset += take;
    length -= take;
}
~~~
尾块长度 min(B, capacity-index*B)。逻辑请求长度可小于整块，必须裁剪返回。任何块损坏应使请求失败或执行明确定义的部分读取语义，本课程原型采用全部成功才返回。

## 39｜缓存与 overlay
只读 base image 永远不修改，缓存为可丢弃副本，overlay 是独立本地写入层，优先读取 overlay。读-改-写整块时，若 base 缺失而只写部分块，必须先获得缺失部分或采用带有效字节区间的覆盖层设计，不能空填成零。

持久化次序示例（设计概念，不是仅调用 flush 就能保证所有硬件落盘）：
1. 验证版本、块索引、长度、摘要。
2. 写独立数据记录或临时文件，使用平台正确持久化语义。
3. 提交带校验的映射/日志，保证重启能够识别不完整记录。
4. 宣告这个块 Valid；后续读取才可命中。
5. 恢复时先重放已提交记录、校验内容，不认可半写/版本过期的数据。

overlay 需要自己的持久化、并发、写入合并与 flush 规则。当前课程参考脚本只实现只读与 RAM 缓存，持久层是设计作业。

## L13：运行本地块读取
源码：[blockstore.py](../Labs/OnDemandBlockDevice/blockstore.py) · [test_blocks.py](../Labs/OnDemandBlockDevice/test_blocks.py)。将 Labs/OnDemandBlockDevice 目录一并保存。在该目录创建合成测试数据，不是真实系统镜像：
~~~bat
python -c "from pathlib import Path; Path('sample.img').write_bytes(bytes(range(256))*400+bytes(19))"
python blockstore.py sample.img manifest.json
python -c "from blockstore import *; m=load_manifest('manifest.json'); d=read_range(m,32760,20,lambda i:local_block('sample.img',m,i)); print(d.hex(),len(d))"
python test_blocks.py
~~~
预期 20 字节，前 8 字节来自块 0，后 12 字节来自块 1；manifest 使用独占创建，若已有 manifest，请为新版本使用新文件名，不原地覆盖。test_blocks.py 在临时目录生成可重复的随机数据，不改 sample.img。

阅读源码重点：
- make_manifest 计算每块校验，canonical 清单派生 image ID。
- check_index 处理负数/越界和有效尾长。
- local_block 每次打开文件并定位索引，验证内容；无共享文件指针竞争。
- read_range 对长度限制、范围、尾块和跨块拆分进行检查。MAX_READ 1 MiB 是教学限制，分块不要求磁盘对齐，因为操作的是普通文件。

测试：读取 0 字节、尾部 19 字节、跨块 20 字节、随机范围；对照直接文件切片。复制 sample.img 为 corrupted.img，在副本改变 1 字节，使用原 manifest 读取对应块，必须失败；不要修改原始样本。

### C++ 移植作业
定义 struct ImageManifest（固定宽度容量、blockSize、vector 摘要），抽象 IBlockSource::ReadBlock(index)，实现 LocalFileSource 与后续 RemoteSource。返回 std::vector<uint8_t> 或有明确生命周期的缓冲，不返回已释放栈内存。文件并发读取可用独立文件句柄/显式偏移 I/O，SHA-256 用受支持的加密库而非手写。建立与 Python 样本相同的测试向量。

## 自测与验收
- 32 KiB 位图是否足够表示已下载、正在下载、脏块和失败全部状态？（单比特不够。）
- 为什么网络收到全部字节还需校验？（传输成功不代表版本与内容正确。）
- [ ] manifest、跨块、尾块、随机读取与异常测试通过。
- [ ] 能区分基础镜像、缓存和 overlay。
- [ ] 画出持久化崩溃恢复提交次序。
