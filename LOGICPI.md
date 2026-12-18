# LogicPi FPGA-G1 开发与烧录指南

适用于本机 Linux、Apio 1.7.0、OSS CAD Suite 和 openFPGALoader 1.2.0。示例在单个共阳数码管上循环显示 0 到 9，每半秒换一次数字。先用 SRAM 验证功能，再把需要保留的版本写入 Flash。

## 1. 选择上传命令

先进入包含 `apio.ini` 的项目根目录。打开该文件，看到 `logicpi program` 就用新项目一栏，看到 `./tools/ofl-compat` 就用 Project1 一栏。

| 操作 | Project2 和 logicpi new 创建的项目 | 原始 Project1 |
| --- | --- | --- |
| 仿真检查 | `apio test` | `apio test` |
| 编译，不下载 | `apio build` | `apio build` |
| 临时下载到 FPGA SRAM | `apio upload` | `apio upload` |
| 快速写入并完整校验 Flash | `apio upload -e flash` | `apio upload -e flash-turbo` |
| 写入和读回均保留 100 µs 拆包间隔 | `apio upload -e flash-tuned` | `apio upload -e flash-tuned` |

**注意**　Project1 的默认环境是 `compat`。显式指定 `-e sram` 会走旧的原生下载路径。Project1 的 `-e flash` 也是早期方案，未包含尾部擦除修正。日常固化优先用表中两种模式。

SRAM 内容断电后丢失，重启时板子会尝试加载 Flash 里的旧镜像。Flash 上传从地址 0 开始擦写 W25Q64，会覆盖原启动程序。若还存放用户数据，先备份并检查擦除范围。写入时保持供电，不要同时从 IDE 和终端烧录。

## 2. 安装和创建项目

从维护工具的 Project1 安装或更新，无需 sudo。安装程序将命令链接放到 `~/.local/bin/logicpi`，将工具和当前示例快照放到 `~/.local/share/logicpi`。如果改过 Project1 的示例源码，重新安装也会更新今后新建项目的起始内容。

```sh
cd ~/develop/FPGA/OSSA/Project1
./logicpi install
command -v logicpi
command -v apio
```

在父目录下创建一个尚不存在的目录。下面以 Project3 为例。

```sh
cd ~/develop/FPGA/OSSA
logicpi new Project3
cd Project3
apio info project -e flash
apio test
apio build
```

确认连接了目标开发板，再按第 1 节选择上传命令。生成的项目各自维护代码和配置，共用已安装的烧录工具。另一台电脑也需要安装这些工具。IDE 找不到命令时检查其终端的 PATH 是否包含 `~/.local/bin` 和 Apio 所在目录。

**给旧项目补注释**　在 Project1 中执行下列命令。它只检查列出的模板文件，跳过与模板配置项不一致或有额外自定义注释的文件，保留已有指南。不会修改 Verilog、构建产物或上传程序。

```sh
./logicpi sync-docs ../Project2
```

## 3. 配置文件怎么改

| 文件 | 修改要点 |
| --- | --- |
| `apio.ini` | `default-env` 选择默认环境，`-e` 仅覆盖本次选择。`board` 与板卡定义的键名一致。`programmer-cmd` 中的 `${BIN_FILE}` 由 Apio 替换，保留双引号。 |
| `boards.jsonc` | `description` 用于显示。`fpga-id` 引用标准器件定义。USB 的 `0403:6010` 用于筛选下载器，具体序列号由兼容脚本指定。 |
| `blinky.cst` | `IO_LOC` 绑定物理管脚，`IO_PORT` 描述电气属性。修改端口时同步检查两处。BANK_VCCIO 声明板上电压，不能改变实际供电。 |
| `blinky.v` | 顶层逻辑按 50 MHz 输入时钟计算，`DIV = 25000000`。换频率时按“输入频率 × 切换秒数”重新计算。 |
| `blinky_tb.v`、`apio_testing.vh` | 测试平台用较小的 DIV 加速仿真，逐周期检查段码和回绕。改变显示行为后同步调整期望值。 |

**增加子模块**　例如新建 `counter.v`，定义 `module counter` 并在顶层实例化。只增加内部信号时可以保留原约束。新增外部端口时需要核对板卡原理图和引脚。

**更换顶层**　例如把顶层换成 `module top`，创建对应测试平台和约束文件后，保留原有环境段，将公共段改为如下内容。

```ini
[common]
board = logicpi-fpga-g1
top-module = top
default-testbench = top_tb.v
constraint-file = top.cst
```

测试平台内也要实例化新的顶层。检查 `apio info project -e flash` 中的顶层和器件，再运行仿真与编译。构建产物按环境隔离，例如新项目的 Flash 码流在 `_build/flash/hardware.fs`。

### 3.1 Verilog、SystemVerilog 和 VHDL 文件规则

**先分清文件、设计单元和实例。** 例如 `counter.v` 是文件，`counter` 是模块，`u_count` 是这个模块在上层电路中的一次实例。Apio 的 `top-module` 填最终交给综合器的顶层模块名。文件名可以不同，建议保持相同，便于定位。

| 用途 | Verilog / SystemVerilog | VHDL |
| --- | --- | --- |
| 设计源码 | `.v` / `.sv` | `.vhd` / `.vhdl` |
| 电路接口 | `module top (...);` | `entity top is ... end entity;` |
| 电路实现 | 写在模块内，以 `endmodule` 结束 | `architecture rtl of top is ... end architecture;` |
| 引用子模块 | `counter u_count (.clk(sys_clk));` | `u_count : entity work.counter port map (clk => sys_clk);` |
| 8 位总线 | `wire [7:0] data;` | `signal data : std_logic_vector(7 downto 0);` |
| 总线最低位 | `data[0]` | `data(0)` |
| 测试平台 | `top_tb.v` 或 `top_tb.sv` | `top_tb.vhd`，用 GHDL 运行 |
| 大小写 | `Top` 和 `top` 是两个名字 | 普通标识符不区分大小写。转换后按生成的 Verilog 名称填写配置 |

本项目建议用小写字母、数字和下划线命名，以字母开头，不用语言保留字。Linux 文件名区分大小写。顶层的外部端口才需要物理引脚约束，内部连线和实例名不用填到 CST。

### 3.2 Verilog 顶层如何连接已有模块

在新项目中保留 `blinky.v`，另建 `top.v`。下面的顶层把时钟和数码管直接接到已有模块。端口没变，继续使用 `blinky.cst` 即可。

```verilog
module top (
    input  wire       sys_clk,
    output wire [7:0] seven_seg
);
    blinky u_display (
        .sys_clk   (sys_clk),
        .seven_seg (seven_seg)
    );
endmodule
```

1. 在 `apio.ini` 的 `[common]` 中设置 `top-module = top`，保留 `constraint-file = blinky.cst`。不要再添加第二个 `[common]`。
2. 左边的 `.sys_clk` 是子模块端口，括号中的 `sys_clk` 是顶层信号。实例名 `u_display` 只在当前层级使用。
3. 原来的 `blinky_tb.v` 仍可单独测试 `blinky`。要验证整个顶层，需要另写 `top_tb.v` 并实例化 `top`，再把 `default-testbench` 改成实际文件名。上面的 `top` 没有暴露 `DIV`，不能原样照搬原测试中的参数覆盖。
4. 在本模板中把设计文件放在项目根目录。Apio 构建时会忽略 `*_tb.v` 和 `*_tb.sv`。不要把仿真文件命名成 `tb_top.v` 或把备份命名成 `top_old.v` 留在源码目录，避免仿真语句参与综合或模块重复定义。
5. `.vh` 和 `.svh` 用于头文件。示例中的 `` `include "apio_testing.vh" `` 只放在测试平台里。普通子模块通过实例化连接，已经由构建工具读取的模块文件无需再 include。

### 3.3 VHDL 怎样接入当前 Apio 工程

本机 Apio 1.7.0 的 Gowin 默认构建流程没有自动读取单独放入的 `top.vhd`。实测可以先用 OSS CAD Suite 自带的 GHDL 将可综合的 VHDL 转成 Verilog，再交给 Apio。以下示例与 3.2 二选一，不能同时保留两个名为 `top` 的模块。

新建 `top.vhd`。示例让 A 段每个时钟翻转一次，用于检查时序逻辑和编译链路。50 MHz 时肉眼看不到闪烁，要实现可见闪烁需另加分频计数器。

```vhdl
library ieee;
use ieee.std_logic_1164.all;

entity top is
  port (
    sys_clk   : in  std_logic;
    seven_seg : out std_logic_vector(7 downto 0)
  );
end entity;

architecture rtl of top is
  signal state : std_logic := '0';
begin
  process (sys_clk)
  begin
    if rising_edge(sys_clk) then
      state <= not state;
    end if;
  end process;
  seven_seg <= "1111111" & state;
end architecture;
```

设置 `top-module = top`，沿用 `blinky.cst`。把 `top_generated.v` 专门留给生成器，别在其中手改逻辑。下面的命令在项目根目录执行，转换成功才替换生成文件并开始构建。

```sh
~/.apio/packages/oss-cad-suite/bin/ghdl synth --std=08 --out=verilog top.vhd -e top > top_generated.v.tmp && mv top_generated.v.tmp top_generated.v && apio build
```

- **修改 VHDL 后**，每次先重新执行上面的转换和构建。若转换失败，旧的 `top_generated.v` 仍在，先修复报错。直接运行 `apio upload` 不会自动刷新 VHDL。
- **多个 VHDL 文件**，把包、子实体、顶层按依赖顺序列在 `-e top` 前，例如 `defs.vhd counter.vhd top.vhd -e top`。只列设计文件。建议向量计算使用 `ieee.numeric_std` 的 `unsigned` 或 `signed`，显式处理位宽和符号。
- **混合语言**，可以只转换 VHDL 子实体，例如用 `counter.vhd -e counter` 生成 `counter_generated.v`，再由 Verilog 的 `top.v` 实例化生成的模块。检查生成文件中的模块名、端口方向和位宽。每个模块只保留一份定义。
- **纯 VHDL 仿真**，将下方测试平台保存为 `top_tb.vhd`，在项目根目录运行其后的三条命令。示例将仿真限制在 1 µs，可按测试需求修改。模板的 `apio test` 只运行原有 Verilog 测试，不能据此判断新 VHDL 顶层是否通过。

```vhdl
library ieee;
use ieee.std_logic_1164.all;
entity top_tb is end entity;
architecture sim of top_tb is
  signal clk : std_logic := '0';
  signal seg : std_logic_vector(7 downto 0);
begin
  dut : entity work.top port map (clk, seg);
  clk <= not clk after 10 ns;
  process
  begin
    wait for 1 ns;
    assert seg = x"FE" severity failure;
    wait for 10 ns;
    assert seg = x"FF" severity failure;
    wait for 20 ns;
    assert seg = x"FE" severity failure;
    wait;
  end process;
end architecture;
```

```sh
~/.apio/packages/oss-cad-suite/bin/ghdl -a --std=08 top.vhd top_tb.vhd
~/.apio/packages/oss-cad-suite/bin/ghdl -e --std=08 top_tb
~/.apio/packages/oss-cad-suite/bin/ghdl -r --std=08 top_tb --stop-time=1us --vcd=top_tb.vcd
```

### 3.4 写可综合逻辑的约定

- **时序逻辑**用时钟上升沿。Verilog 用 `always @(posedge sys_clk)` 配合非阻塞赋值 `<=`，SystemVerilog 可用 `always_ff`。VHDL 用 `rising_edge(sys_clk)` 和信号赋值 `<=`。同一寄存器由一个时序块驱动。
- **组合逻辑**在 Verilog 中常用 `assign` 或 `always @*` 配合阻塞赋值 `=`，SystemVerilog 可用 `always_comb`。VHDL 可用并行赋值或 VHDL-2008 的 `process(all)`。在所有分支给输出赋值，避免意外推断锁存器。
- **时钟和复位**明确计数器上电初值或复位行为。慢速操作优先用计数器产生单周期使能。外部按键先同步，再根据用途消抖。
- **仿真专用语句**如 Verilog 的 `#10`、`$display` 和 VHDL 的 `wait for 10 ns` 留在测试平台。硬件延时用时钟和计数器实现。
- **构建报错**遇到 `Module ... not found`，依次检查模块拼写、大小写、文件后缀、是否误用测试文件名，以及 VHDL 转换结果。遇到引脚找不到，核对顶层端口和 CST 的名称及位序。

更多配置说明见 [Apio 项目文件文档](https://fpgawars.github.io/apio/docs/project-file/)。在本机运行 `apio build --help` 可查看当前版本的文件筛选规则。

## 4. 核对硬件和引脚

Apio 的 `User custom` 表示板卡由本地定义，`Apio standard` 表示 FPGA 或烧录器沿用标准定义。器件 ID 为 `gw2a-lv18pg256c8-i7`，对应 GW2A-LV18PG256C8/I7。`20k` 是资源规模分类，板卡参数表列出 20,736 个 LUT4。GD32 的 120 MHz 不能用来计算此示例的 FPGA 分频。

| 端口 | 封装引脚 | 功能 |
| --- | --- | --- |
| sys_clk | T7 | FPGA 系统时钟输入 |
| seven_seg[0] 到 [3] | G13、H16、H12、H13 | A、B、C、D |
| seven_seg[4] 到 [6] | H14、G12、G11 | E、F、G |
| seven_seg[7] | L14 | DP 小数点，高电平关闭 |

数码管低电平点亮。按 [立创数码管例程](https://wiki.lckfb.com/zh-hans/fpga-ljpi/beginner/key_seg.html) 的位序，数字 0 为 `8'hC0`，数字 1 为 `8'hF9`。更换外设时可从[板卡接口说明](https://wiki.lckfb.com/zh-hans/fpga-ljpi/open-source-hardware/port.html)查起。

## 5. 烧录实现和限制

1. 新项目由 Apio 调用 `logicpi program`。命令选择 SRAM 或 Flash 参数，然后执行共享的 `tools/ofl-compat`。Project1 直接运行项目内的脚本。两处脚本各自加锁，跨项目操作仍应避免并发。
2. `ofl-compat` 临时编译并加载 `mpsse.c`，限定 FTDI 通道 A 和序列号 `2023081413`。本机兼容层调整 MPSSE 初始化、FIFO 清理和命令拆分，Flash 时钟按 1 MHz 配置。换下载器时先核对序列号和通道。
3. 针对当前版本的尾部擦除行为，优化模式将最后一个不完整 64 KiB 块内符合条件的非块首擦除命令改为 4 KiB 扇区擦除。此逻辑假设从地址 0 写入 W25Q64。更新烧录器、切换 Flash 型号或改用非零偏移时，需要重新核对命令格式和擦除边界。
4. 优化模式对整块擦除、扇区擦除和写页分别等待 750、450、4 毫秒后再轮询状态。这些数值来自本机适配。快速模式仅取消写入阶段 USB 拆包之间的额外等待，保留芯片操作等待和状态检查。读回阶段保留 100 微秒间隔。
5. `fs_to_bin.py` 将文本码流打包为预期字节。写入后脚本从地址 0 读回同样长度并用 `cmp` 比较。验证范围是本次码流。看到 `Verified all ... bytes` 和 `SUCCESS` 后，重新上电确认自动启动。示例曾用 38.02 秒校验 577178 字节，其他设计的长度和耗时可能不同。

## 6. 故障排查

在新项目中保存完整日志。下面这条命令会实际写入 Flash。

```sh
apio upload -e flash 2>&1 | tee /tmp/logicpi-flash.log
```

| 现象 | 优先检查 |
| --- | --- |
| 找不到板卡 | 在项目根目录运行 `apio info project -e flash`，核对 `boards.jsonc` 和板卡 ID。 |
| 找不到下载器或 IDCODE 超时 | 用 `lsusb` 核对设备，关闭占用下载器的程序。已安装工具可执行 `~/.local/share/logicpi/tools/ofl-compat --status` 查看设备节点和占用情况。 |
| `write en: Error` | 表示未确认写使能成功。记录 JEDEC ID、最后一次 WREN 和状态返回。检查供电、板卡选择和下载器连接，再考虑 `flash-tuned`。 |
| `Verification failed` | 暂停重烧，保留日志给出的 `/tmp/logicpi-mismatch.*` 目录。预期文件为 `expected.bin`，实际文件为 `readback.bin`。`cmp` 的字节编号从 1 开始，减 1 才是从零开始的偏移。 |
| 校验通过但断电不启动 | 核对实际上传环境、启动配置和上电后的显示。单独的 SRAM 上传成功无法证明 Flash 冷启动成功。 |

只有当板上对应的是 Project1 的 `_build/flash-turbo/hardware.fs` 时，才在 Project1 使用 `./tools/flash-check --turbo` 双重读回。它不会擦写 Flash，但可能清除正在运行的 SRAM 配置。比较前保留当时的码流，避免用新构建结果误判旧镜像。
