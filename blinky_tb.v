//------------------------------------------------------------------
// Testbench for blinky.v
//
// Copyright (c) 2026 Carlos Venegas <carlos@magnitude.es>
// X: @cavearr  github: @cavearr
//
// SPDX-License-Identifier: GPL-3.0-or-later
//------------------------------------------------------------------

`include "apio_testing.vh"

`timescale 1 ns / 1 ns

module blinky_tb ();

  // This defines a managed signal called 'clk'.
  `DEF_CLK

  // Outputs.
  wire [7:0] seven_seg;

  localparam integer PERIOD = 5;
  blinky #(
      .DIV(PERIOD)
  ) ticker (
      .sys_clk  (clk),
      .seven_seg(seven_seg)
  );

  reg [7:0] expected [0:9];
  integer cycle;
  initial begin
    `TEST_BEGIN(blinky_tb)
    // LogicPi reference codes, including the inactive decimal point.
    {expected[0], expected[1], expected[2], expected[3], expected[4]} = 40'hC0_F9_A4_B0_99;
    {expected[5], expected[6], expected[7], expected[8], expected[9]} = 40'h92_82_F8_80_90;
    #1;
    `EXPECT(seven_seg, expected[0])
    for (cycle = 1; cycle <= 20 * PERIOD; cycle = cycle + 1) begin
      `CLK
      `EXPECT(seven_seg, expected[(cycle / PERIOD) % 10])
    end
    `TEST_END
  end
endmodule
