# OnDemandBlockDevice：按需镜像块读取参考原型

[第 13 周](../../Lessons/Week-13.md) · [第 14 周](../../Lessons/Week-14.md) · [第 15 周](../../Lessons/Week-15.md)

## 文件
- [blockstore.py](blockstore.py)：生成可信清单、校验、按范围拆分。
- [remote_blocks.py](remote_blocks.py)：本机 TCP 块服务与客户端。
- [on_demand.py](on_demand.py)：有界 RAM 缓存，同块下载去重，读取总期限。
- [test_blocks.py](test_blocks.py)：独立合成文件与测试。

Python 3.8+，仅标准库，不需要第三方包。Windows/Linux 可以在此目录运行：

~~~bat
python test_blocks.py
python -c "from pathlib import Path; Path('sample.img').write_bytes(bytes(range(256))*400+bytes(19))"
python blockstore.py sample.img manifest.json
python remote_blocks.py sample.img manifest.json
~~~
保持最后一条运行，在另一个终端同目录运行：

~~~bat
python -c "from blockstore import *; from on_demand import BlockCache; c=BlockCache(load_manifest('manifest.json')); print(c.read(32760,20).hex()); print(c.read(32760,20).hex(), c.downloads,c.hits)"
~~~

服务端 Ctrl+C 停止后，已缓存块仍可读，缺失块须明确失败。重复实验使用新清单文件名（生成器不会覆盖旧清单）。sample.img 是合成数据，不是实际磁盘镜像。服务只绑定 127.0.0.1，**不具有生产认证/TLS、持久化、可写 overlay、虚拟磁盘接口、启动支持**，不要对外开放。

## 本次实际验证
在编写环境执行 python3 -m py_compile 及 python3 test_blocks.py：
- PASS：合法/非法范围、跨块、尾块、100 次随机读、并发同块去重、缓存命中、损坏块拒绝。
- PASS：使用相同合成数据和清单启动回环 TCP 服务，读取块与基准数据一致。
- PASS：停止服务器后远程读取失败。
- 未实际测试 Windows WDK、内核 driver/broker 整合、真实系统启动、物理 LAN 或 TLS；后续参照课程验收。
