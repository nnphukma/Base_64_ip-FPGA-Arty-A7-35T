`timescale 1ns / 1ps

import axi_vip_pkg::*;
import design_1_axi_vip_0_0_pkg::*;

module base64_ip_tb();

    // =========================================================================
    // Cấu hình địa chỉ gốc: khớp với Master Base Address trong Address Editor
    // (Nếu bạn đổi sang 0xC000_0000 thì sửa dòng này thành 32'hC000_0000)
    // =========================================================================
    localparam xil_axi_ulong BASE_ADDR   = 32'h44A0_0000;
    localparam xil_axi_ulong ADDR_CTRL   = BASE_ADDR + 32'h00;
    localparam xil_axi_ulong ADDR_DIN    = BASE_ADDR + 32'h04;
    localparam xil_axi_ulong ADDR_DOUT   = BASE_ADDR + 32'h08;
    localparam xil_axi_ulong ADDR_STATUS = BASE_ADDR + 32'h0C;

    // Bit điều khiển thanh ghi CTRL
    localparam bit [31:0] CTRL_ENC_3B     = 32'h0000_0003; // Encode 3B, Standard
    localparam bit [31:0] CTRL_ENC_2B     = 32'h0000_0002; // Encode 2B + '=', Standard
    localparam bit [31:0] CTRL_ENC_1B     = 32'h0000_0001; // Encode 1B + '==', Standard
    localparam bit [31:0] CTRL_ENC_3B_URL = 32'h0000_000B; // Encode 3B, URL-safe (-, _)
    localparam bit [31:0] CTRL_DEC_STD    = 32'h0000_0004; // Decode, Standard
    localparam bit [31:0] CTRL_DEC_URL    = 32'h0000_000C; // Decode, URL-safe (-, _)

    bit aclk    = 1'b0;
    bit aresetn = 1'b0;

    xil_axi_prot_t prot = 3'b000;
    xil_axi_resp_t resp;

    // Biến hiển thị rõ trên Waveform
    bit [31:0] tb_ctrl;
    bit [31:0] tb_din;
    bit [31:0] tb_dout;
    bit [31:0] tb_status;
    bit [31:0] tb_expected;

    int pass_cnt = 0;
    int fail_cnt = 0;

    // Clock 100 MHz (chu kỳ 10ns)
    always #5ns aclk = ~aclk;

    // Instance Block Design Wrapper
    design_1_wrapper DUT (
        .aclk_0    (aclk),
        .aresetn_0 (aresetn)
    );

    design_1_axi_vip_0_0_mst_t master_agent;

    // =========================================================================
    // Task kiểm thử 1 trường hợp Encode hoặc Decode
    // =========================================================================
    task automatic run_case(
        input string     name,
        input bit [31:0] ctrl_val,
        input bit [31:0] din_val,
        input bit [31:0] exp_dout,
        input bit [1:0]  exp_out_bytes,
        input bit        exp_err
    );
        bit [31:0] exp_status;
        begin
            tb_ctrl     = ctrl_val;
            tb_din      = din_val;
            tb_expected = exp_dout;
            exp_status  = {16'hB641, 12'h000, exp_out_bytes, exp_err, ~exp_err};

            // Ghi CTRL và DATA_IN qua AXI4-Lite
            master_agent.AXI4LITE_WRITE_BURST(ADDR_CTRL, prot, ctrl_val, resp);
            master_agent.AXI4LITE_WRITE_BURST(ADDR_DIN,  prot, din_val,  resp);

            // Đọc lại DATA_OUT và STATUS
            master_agent.AXI4LITE_READ_BURST(ADDR_DOUT,   prot, tb_dout,   resp);
            master_agent.AXI4LITE_READ_BURST(ADDR_STATUS, prot, tb_status, resp);

            if ((tb_dout === exp_dout) && (tb_status === exp_status)) begin
                pass_cnt++;
                $display("[PASS] %-28s | DIN=0x%08h -> DOUT=0x%08h (\"%c%c%c%c\") | STATUS=0x%08h",
                         name, din_val, tb_dout,
                         tb_dout[31:24], tb_dout[23:16], tb_dout[15:8], tb_dout[7:0],
                         tb_status);
            end else begin
                fail_cnt++;
                $display("[FAIL] %-28s | DIN=0x%08h | GOT DOUT=0x%08h (EXP=0x%08h) | GOT ST=0x%08h (EXP=0x%08h)",
                         name, din_val, tb_dout, exp_dout, tb_status, exp_status);
            end
        end
    endtask

    // =========================================================================
    // Kịch bản kiểm thử chính (RFC 4648 + Padding + URL-safe + Decode + Error)
    // =========================================================================
    initial begin
        master_agent = new("master_vip_agent", DUT.design_1_i.axi_vip_0.inst.IF);
        master_agent.set_agent_tag("Master VIP");
        master_agent.set_verbosity(0); // Đổi thành 400 nếu muốn xem log chi tiết từng gói AXI
        master_agent.start_master();

        // Giữ reset 50ns rồi nhả reset
        #50ns;
        aresetn = 1'b1;
        #20ns;

        $display("====================================================================================");
        $display("  BAT DAU KIEM THU BASE64_IP (AXI4-LITE) - RFC 4648 & EXTENSIONS");
        $display("====================================================================================");

        // 1. Test Encode 3 byte mặc định ngay sau reset (CTRL = 0 -> mặc định Encode 3B)
        run_case("ENC Default 3B 'Man'",     32'h0000_0000,   32'h004D_616E, 32'h5457_4675, 2'd3, 1'b0); // "Man" -> "TWFu"

        // 2. Bộ RFC 4648 Test Vectors chuẩn (1B, 2B, 3B, chuỗi 'foobar')
        run_case("ENC RFC4648 1B 'f'",       CTRL_ENC_1B,     32'h0066_0000, 32'h5A67_3D3D, 2'd1, 1'b0); // "f"   -> "Zg=="
        run_case("ENC RFC4648 2B 'fo'",      CTRL_ENC_2B,     32'h0066_6F00, 32'h5A6D_383D, 2'd2, 1'b0); // "fo"  -> "Zm8="
        run_case("ENC RFC4648 3B 'foo'",     CTRL_ENC_3B,     32'h0066_6F6F, 32'h5A6D_3976, 2'd3, 1'b0); // "foo" -> "Zm9v"
        run_case("ENC RFC4648 3B 'bar'",     CTRL_ENC_3B,     32'h0062_6172, 32'h596D_4679, 2'd3, 1'b0); // "bar" -> "YmFy"

        // 3. Test giá trị biên & ký tự 62, 63 (Standard vs URL-safe)
        run_case("ENC All-Zero 0x000000",    CTRL_ENC_3B,     32'h0000_0000, 32'h4141_4141, 2'd3, 1'b0); // 0x000000 -> "AAAA"
        run_case("ENC All-One  0xFFFFFF",    CTRL_ENC_3B,     32'h00FF_FFFF, 32'h2F2F_2F2F, 2'd3, 1'b0); // 0xFFFFFF -> "////"
        run_case("ENC Std idx 62/63 +/+/",   CTRL_ENC_3B,     32'h00FB_FFBF, 32'h2B2F_2B2F, 2'd3, 1'b0); // 0xFBFFBF -> "+/+/"
        run_case("ENC URL idx 62/63 -_-_",   CTRL_ENC_3B_URL, 32'h00FB_FFBF, 32'h2D5F_2D5F, 2'd3, 1'b0); // 0xFBFFBF -> "-_-_"

        // 4. Test Decode (Giải mã ngược 4 ký tự -> 1/2/3 byte)
        run_case("DEC 3B 'TWFu' -> 'Man'",   CTRL_DEC_STD,    32'h5457_4675, 32'h004D_616E, 2'd3, 1'b0);
        run_case("DEC 2B 'Zm8=' -> 'fo'",    CTRL_DEC_STD,    32'h5A6D_383D, 32'h0066_6F00, 2'd2, 1'b0);
        run_case("DEC 1B 'Zg==' -> 'f'",     CTRL_DEC_STD,    32'h5A67_3D3D, 32'h0066_0000, 2'd1, 1'b0);
        run_case("DEC URL '-_-_' -> FBFFBF", CTRL_DEC_URL,    32'h2D5F_2D5F, 32'h00FB_FFBF, 2'd3, 1'b0);

        // 5. Test phát hiện lỗi khi Decode ký tự không hợp lệ / padding sai
        run_case("DEC ERR Invalid '@!#?'",   CTRL_DEC_STD,    32'h4021_233F, 32'h0000_0000, 2'd0, 1'b1);
        run_case("DEC ERR Bad Pad 'AA=A'",   CTRL_DEC_STD,    32'h4141_3D41, 32'h0000_0000, 2'd0, 1'b1);

        #50ns;
        $display("====================================================================================");
        $display("  TONG KET: %0d PASS / %0d FAIL", pass_cnt, fail_cnt);
        if (fail_cnt == 0)
            $display("  ==> ALL TESTS SUCCEEDED!");
        else
            $display("  ==> SOME TESTS FAILED!");
        $display("====================================================================================");

        $finish;
    end

endmodule