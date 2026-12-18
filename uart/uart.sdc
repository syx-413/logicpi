create_clock -name sys_clk -period 20.000 [get_ports {sys_clk}]
create_clock -name tck_pad_i -period 50 -waveform {0 25} [get_ports {tck_pad_i}]
set_clock_groups -asynchronous -group [get_clocks {sys_clk}] -group [get_clocks {tck_pad_i}]
