// LogicPi FPGA-G1 (GW2A-18C), 50 MHz on T7.
// Copyright (c) 2026 Carlos Venegas <carlos@magnitude.es>
// X: @cavearr  github: @cavearr
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
module blinky #(
    parameter integer DIV = (50000000 / 2)  // 0.5秒切换一次数字
) (
    input        sys_clk,
    output [7:0] seven_seg  // {DP, AG, AF, AE, AD, AC, AB, AA}
);

  reg [3:0] num = 0;
  function [6:0] decode;
    input [3:0] digit;

    // 0~9 的段码编码（低电平点亮）
    case (digit)
      4'd0: decode = 7'b1000000;  // 0
      4'd1: decode = 7'b1111001;  // 1
      4'd2: decode = 7'b0100100;  // 2
      4'd3: decode = 7'b0110000;  // 3
      4'd4: decode = 7'b0011001;  // 4
      4'd5: decode = 7'b0010010;  // 5
      4'd6: decode = 7'b0000010;  // 6
      4'd7: decode = 7'b1111000;  // 7
      4'd8: decode = 7'b0000000;  // 8
      4'd9: decode = 7'b0010000;  // 9
      default: decode = 7'b1111111;
    endcase
  endfunction

  assign seven_seg[6:0] = decode(num);
  assign seven_seg[7]   = 1'b1;  // 关闭小数点

  // 计数器分频：每 0.5 秒数字加 1
  reg [31:0] cnt = 0;
  always @(posedge sys_clk) begin
    if (cnt < DIV - 1) begin
      cnt <= cnt + 1;
    end else begin
      cnt <= 0;
      if (num < 9) num <= num + 1;
      else num <= 0;
    end
  end

endmodule
