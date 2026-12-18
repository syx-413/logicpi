module uart_demo_top #(
    parameter integer CLK_HZ = 50_000_000,
    parameter integer BAUD = 115_200,
    parameter integer SEND_INTERVAL_CLKS = CLK_HZ
)(
    input  wire sys_clk,
    input  wire rst_n,
    output wire uart_tx
);
    // 50 MHz / 115200 四舍五入后：每个 UART 位保持 434 拍。
    localparam integer CLK_PER_BIT = (CLK_HZ + BAUD / 2) / BAUD;

    // 默认从 0 数到 49_999_999，需要 26 位。
    localparam integer TICK_W = (SEND_INTERVAL_CLKS > 1)
                                ? $clog2(SEND_INTERVAL_CLKS) : 1;
    localparam [TICK_W-1:0] LAST_TICK = SEND_INTERVAL_CLKS - 1;

    reg [1:0] reset_sync = 2'b00;
    reg [TICK_W-1:0] interval_cnt;
    wire run_rst_n;
    wire tick;
    wire busy;
    wire start;

    assign run_rst_n = reset_sync[1];
    assign tick = (interval_cnt == LAST_TICK);
    assign start = tick && !busy;

    // 按下复位立即生效，松开后同步到 sys_clk。
    always @(posedge sys_clk or negedge rst_n) begin
        if (!rst_n)
            reset_sync <= 2'b00;
        else
            reset_sync <= {reset_sync[0], 1'b1};
    end

    // 默认每秒回零一次，产生一拍发送请求。
    always @(posedge sys_clk or negedge run_rst_n) begin
        if (!run_rst_n)
            interval_cnt <= 0;
        else if (tick)
            interval_cnt <= 0;
        else
            interval_cnt <= interval_cnt + 1'b1;
    end

    uart_tx #(
        .CLK_PER_BIT(CLK_PER_BIT)
    ) u_tx (
        .sys_clk (sys_clk),
        .rst_n   (run_rst_n),
        .start   (start),
        .data    (8'h5C),
        .tx      (uart_tx),
        .busy    (busy)
    );
endmodule