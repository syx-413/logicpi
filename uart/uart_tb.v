`timescale 1ns/1ps
module uart_tb;
    reg clk = 0;
    reg rst_n = 0;
    wire tx;
    always #10 clk = ~clk;

    // 每位 4 个时钟，缩短仿真时间。
    uart_demo_top #(.CLK_HZ(50000000), .BAUD(12500000),
                    .SEND_INTERVAL_CLKS(50)) dut (
        .sys_clk(clk), .rst_n(rst_n), .uart_tx(tx)
    );
    localparam [9:0] FRAME = {1'b1, 8'h5C, 1'b0};
    integer i;
    initial begin
       
        $dumpvars(0, uart_tb);
        repeat (3) @(negedge clk);
        if (tx !== 1'b1) $fatal(1, "Expected idle high");
        rst_n = 1;
        repeat (2) begin
            @(negedge tx);
            #40;
            for (i = 0; i < 10; i = i + 1) begin
                if (tx !== FRAME[i]) $fatal(1, "Bad frame bit %0d", i);
                #80;
            end
        end
        $display("PASS: UART 0x5C x 2");
        $finish;
    end
    initial #5000 $fatal(1, "UART timeout");
endmodule
