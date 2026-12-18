# LogicPi FPGA-G1 模板 v2

运行 `./logicpi install` 安装到 ~/.local，然后使用下列命令。

| 命令 | 用途 |
| --- | --- |
| `logicpi -v` 或 `logicpi --version` | 查看版本号 |
| `logicpi new demo` | 50 MHz 数码管，按 rtl、sim、constraints 和 ip 分目录 |
| `logicpi new serial -t uart` | UART 115200 8N1，带官方 GAO 工程和探针 |
| `logicpi new classic -t legacy` | 兼容旧平铺目录 |
| `logicpi vscode .` | 为已有 G1 工程生成 VS Code 任务和波形配置，已有 .vscode 时退出 |

使用 Apio 1.7，VS Code 中 Ctrl+Shift+B 构建。运行任务可选择仿真测试或临时下载。
仅识别 apio.ini 中使用标准 logicpi program sram 命令的环境。默认优先选择 default-env。
波形查看需 VaporView，官方调试需 HDL 中文悬停及 Gowin 工具。LOGICPI.md 保留原版硬件指南。
