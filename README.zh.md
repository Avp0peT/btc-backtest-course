# C++ 比特币回测：快速上手

这是课程项目，不接账户、不下单。解压后先用合成数据离线跑通，再看真行情结果。主程序是纯 C++17；Python 3 只用于测试和可选的公开历史数据准备。

在装有 Visual Studio C++ 工具链和 CMake 的 Windows 上，把 PowerShell 打开到本目录：

```powershell
cmake -S . -B build
cmake --build build --config Release
Push-Location build
ctest -C Release --output-on-failure
Pop-Location
.\build\Release\btc_backtest.exe .\data\demo_synthetic.csv .\out-demo
Get-Content .\out-demo\summary.csv
```

以上是 Visual Studio 生成器的路径；单配置生成器的 EXE 在 `build` 下。换一个输出目录再运行，程序不会覆盖现有结果。Linux 可用 `make test`，然后运行 `./build/btc_backtest data/demo_synthetic.csv out-demo`。

| 文件 | 用途 |
|---|---|
| `src/main.cpp` | CSV 检查、均线信号、成交及资金记账 |
| `data/demo_synthetic.csv` | 可离线运行的合成样本，不是真实行情 |
| `results/REPORT.ru.md` | 真实行情结果、限制、来源和许可 |
| `tools/prepare_binance.py` | 按固定校验和准备 2025 年 1、2 月数据 |
| `tests/regression.py` / `tests/reference.py` | 可手算的集成回归 / 真实样本独立核验 |
| `DEFENSE.ru.md` | 俄语口头讲解、成交示例、常见追问 |

默认 SMA(5,20)，初始资金 10,000 USDT，单边手续费 10 bp，单边滑点 2 bp。结论不是策略推荐：两个固定月份说明模拟成本可以改变结果，不能据此推断未来收益。
