module uart_tx #(
    parameter integer CLK_PER_BIT = 434
) (
    input  wire       sys_clk,
    input  wire       rst_n,       // 低电平有效复位
    input  wire       start,       // 发送启动信号
    input  wire [7:0] data,        // 待发送字节
    output reg        tx,          // 串口发送线（空闲/停止为 1）
    output reg        busy         // 发送忙信号
);
    localparam [1:0] S_IDLE  = 2'd0,
                     S_START = 2'd1,
                     S_DATA  = 2'd2,
                     S_STOP  = 2'd3;
    

    reg [1:0]  state      = S_IDLE;
    reg [31:0] clk_cnt    = 32'd0;
    reg [2:0]  bit_cnt    = 3'd0;
    reg [7:0]  tx_shift   = 8'd0;
    reg        start_d1   = 1'b0;

    wire       start_trig = start & ~start_d1;
    wire       fire_req   = (~busy) && start_trig;

    always @(posedge sys_clk or negedge rst_n) begin
        if (!rst_n) begin
            start_d1 <= 1'b0;
            state    <= S_IDLE;
            clk_cnt  <= 32'd0;
            bit_cnt  <= 3'd0;
            tx_shift <= 8'd0;
            tx       <= 1'b1;
            busy     <= 1'b0;
        end else begin
            start_d1 <= start;

            case (state)
                S_IDLE: begin
                    tx      <= 1'b1;
                    busy    <= 1'b0;
                    clk_cnt <= 32'd0;
                    bit_cnt <= 3'd0;
                    if (fire_req) begin
                        tx_shift <= data;
                        busy     <= 1'b1;
                        tx       <= 1'b0; // 起始位拉低
                        state    <= S_START;
                    end
                end

                S_START: begin
                    tx   <= 1'b0;
                    busy <= 1'b1;
                    if (clk_cnt == CLK_PER_BIT - 1) begin
                        clk_cnt <= 32'd0;
                        bit_cnt <= 3'd0;
                        tx      <= tx_shift[0]; // 输出 LSB
                        state   <= S_DATA;
                    end else begin
                        clk_cnt <= clk_cnt + 32'd1;
                    end
                end

                S_DATA: begin
                    tx   <= tx_shift[0];
                    busy <= 1'b1;
                    if (clk_cnt == CLK_PER_BIT - 1) begin
                        clk_cnt <= 32'd0;
                        if (bit_cnt == 3'd7) begin
                            bit_cnt <= 3'd0;
                            tx      <= 1'b1; // 停止位拉高
                            state   <= S_STOP;
                        end else begin
                            bit_cnt  <= bit_cnt + 3'd1;
                            tx_shift <= tx_shift >> 1;
                        end
                    end else begin
                        clk_cnt <= clk_cnt + 32'd1;
                    end
                end

                S_STOP: begin
                    tx   <= 1'b1;
                    busy <= 1'b1;
                    if (clk_cnt == CLK_PER_BIT - 1) begin
                        clk_cnt <= 32'd0;
                        busy    <= 1'b0;
                        state   <= S_IDLE;
                    end else begin
                        clk_cnt <= clk_cnt + 32'd1;
                    end
                end

                default: begin 
                    state   <= S_IDLE;
                    tx      <= 1'b1;
                    busy    <= 1'b0;
                    clk_cnt <= 32'd0;
                    bit_cnt <= 3'd0;
                end
            endcase
        end
    end
endmodule

