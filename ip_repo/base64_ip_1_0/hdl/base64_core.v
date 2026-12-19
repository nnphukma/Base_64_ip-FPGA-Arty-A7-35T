`timescale 1 ns / 1 ps

// ============================================================================
// Module: base64_enc_lut
// Description: 6-bit index (0..63) -> 8-bit Base64 ASCII character (RFC 4648)
//              Supports Standard (+, /) and URL-safe (-, _) alphabets.
// ============================================================================
module base64_enc_lut (
    input  wire [5:0] idx,
    input  wire       url_safe,
    output reg  [7:0] char_out
);
    always @(*) begin
        if (idx <= 6'd25) begin
            char_out = {2'b00, idx} + 8'h41;                // 'A'..'Z'
        end else if (idx <= 6'd51) begin
            char_out = ({2'b00, idx} - 8'd26) + 8'h61;      // 'a'..'z'
        end else if (idx <= 6'd61) begin
            char_out = ({2'b00, idx} - 8'd52) + 8'h30;      // '0'..'9'
        end else if (idx == 6'd62) begin
            char_out = url_safe ? 8'h2D : 8'h2B;            // '-' or '+'
        end else begin
            char_out = url_safe ? 8'h5F : 8'h2F;            // '_' or '/'
        end
    end
endmodule

// ============================================================================
// Module: base64_dec_lut
// Description: 8-bit Base64 ASCII character -> 6-bit value + valid/pad flags
//              Supports Standard (+, /) and URL-safe (-, _) alphabets.
// ============================================================================
module base64_dec_lut (
    input  wire [7:0] char_in,
    input  wire       url_safe,
    output reg  [5:0] val,
    output reg        is_valid,
    output reg        is_pad
);
    reg [7:0] tmp_val;

    always @(*) begin
        tmp_val  = 8'd0;
        is_valid = 1'b0;
        is_pad   = 1'b0;

        if (char_in >= 8'h41 && char_in <= 8'h5A) begin
            tmp_val  = char_in - 8'h41;                     // 'A'..'Z' -> 0..25
            is_valid = 1'b1;
        end else if (char_in >= 8'h61 && char_in <= 8'h7A) begin
            tmp_val  = (char_in - 8'h61) + 8'd26;           // 'a'..'z' -> 26..51
            is_valid = 1'b1;
        end else if (char_in >= 8'h30 && char_in <= 8'h39) begin
            tmp_val  = (char_in - 8'h30) + 8'd52;           // '0'..'9' -> 52..61
            is_valid = 1'b1;
        end else if ((!url_safe && char_in == 8'h2B) || (url_safe && char_in == 8'h2D)) begin
            tmp_val  = 8'd62;                               // '+' or '-' -> 62
            is_valid = 1'b1;
        end else if ((!url_safe && char_in == 8'h2F) || (url_safe && char_in == 8'h5F)) begin
            tmp_val  = 8'd63;                               // '/' or '_' -> 63
            is_valid = 1'b1;
        end else if (char_in == 8'h3D) begin
            is_pad   = 1'b1;                                // '=' padding
        end

        val = tmp_val[5:0];
    end
endmodule

// ============================================================================
// Module: base64_core
// Description: Base64 Encode (3 bytes -> 4 chars) & Optional Decode (4 -> 3)
//
// Register interface:
//   ctrl[1:0]   : byte_len (00 or 11 = 3 bytes, 01 = 1 byte, 10 = 2 bytes)
//   ctrl[2]     : mode     (0 = Encode, 1 = Decode)
//   ctrl[3]     : url_safe (0 = Standard RFC 4648, 1 = URL-safe)
//
//   data_in     : Encode -> {8'h00, B0, B1, B2}  (B0 at [23:16], B1 at [15:8], B2 at [7:0])
//                 Decode -> {C0, C1, C2, C3}
//
//   data_out    : Encode -> {C0, C1, C2, C3}
//                 Decode -> {8'h00, B0, B1, B2}
//
//   status      : [31:16] = 16'hB641 (IP ID / Version)
//                 [15:4]  = 12'h000
//                 [3:2]   = out_bytes (valid data byte count: 1..3, or 0 on error)
//                 [1]     = err       (1 = decode error or disabled decode mode)
//                 [0]     = valid     (1 = output valid, !err)
// ============================================================================
module base64_core #(
    parameter integer C_ENABLE_DECODE = 1
) (
    input  wire        clk,
    input  wire        rst_n,
    input  wire [31:0] ctrl,
    input  wire [31:0] data_in,
    output reg  [31:0] data_out,
    output reg  [31:0] status
);
    localparam [15:0] IP_ID    = 16'hB641;
    localparam [7:0]  PAD_CHAR = 8'h3D; // '='

    wire [1:0] byte_len = ctrl[1:0];
    wire       mode_dec = ctrl[2];
    wire       url_safe = ctrl[3];

    // ------------------------------------------------------------------------
    // Encode datapath (3 bytes -> 4 Base64 ASCII characters)
    // ------------------------------------------------------------------------
    wire [7:0] b0_eff = data_in[23:16];
    wire [7:0] b1_eff = (byte_len == 2'd1) ? 8'h00 : data_in[15:8];
    wire [7:0] b2_eff = (byte_len == 2'd1 || byte_len == 2'd2) ? 8'h00 : data_in[7:0];

    wire [5:0] idx0 = b0_eff[7:2];
    wire [5:0] idx1 = {b0_eff[1:0], b1_eff[7:4]};
    wire [5:0] idx2 = {b1_eff[3:0], b2_eff[7:6]};
    wire [5:0] idx3 = b2_eff[5:0];

    wire [7:0] enc_c0, enc_c1, enc_c2, enc_c3;

    base64_enc_lut u_enc0 (.idx(idx0), .url_safe(url_safe), .char_out(enc_c0));
    base64_enc_lut u_enc1 (.idx(idx1), .url_safe(url_safe), .char_out(enc_c1));
    base64_enc_lut u_enc2 (.idx(idx2), .url_safe(url_safe), .char_out(enc_c2));
    base64_enc_lut u_enc3 (.idx(idx3), .url_safe(url_safe), .char_out(enc_c3));

    wire [7:0] enc_out_c2 = (byte_len == 2'd1) ? PAD_CHAR : enc_c2;
    wire [7:0] enc_out_c3 = (byte_len == 2'd1 || byte_len == 2'd2) ? PAD_CHAR : enc_c3;

    wire [31:0] enc_data_out  = {enc_c0, enc_c1, enc_out_c2, enc_out_c3};
    wire [1:0]  enc_out_bytes = (byte_len == 2'd0) ? 2'd3 : byte_len;

    // ------------------------------------------------------------------------
    // Optional Decode datapath (4 Base64 ASCII characters -> 3 bytes)
    // ------------------------------------------------------------------------
    wire [31:0] dec_data_out;
    wire [1:0]  dec_out_bytes;
    wire        dec_err;

    generate
        if (C_ENABLE_DECODE != 0) begin : gen_decode
            wire [5:0] d0, d1, d2, d3;
            wire       v0, v1, v2, v3;
            wire       p0, p1, p2, p3;

            base64_dec_lut u_dec0 (.char_in(data_in[31:24]), .url_safe(url_safe), .val(d0), .is_valid(v0), .is_pad(p0));
            base64_dec_lut u_dec1 (.char_in(data_in[23:16]), .url_safe(url_safe), .val(d1), .is_valid(v1), .is_pad(p1));
            base64_dec_lut u_dec2 (.char_in(data_in[15:8]),  .url_safe(url_safe), .val(d2), .is_valid(v2), .is_pad(p2));
            base64_dec_lut u_dec3 (.char_in(data_in[7:0]),   .url_safe(url_safe), .val(d3), .is_valid(v3), .is_pad(p3));

            reg [31:0] dec_data_r;
            reg [1:0]  dec_bytes_r;
            reg        dec_err_r;

            always @(*) begin
                dec_data_r  = 32'h0000_0000;
                dec_bytes_r = 2'd0;
                dec_err_r   = 1'b1;

                if (v0 && v1 && v2 && v3) begin
                    // Full 4 valid characters -> 3 output bytes
                    dec_data_r  = {8'h00, d0, d1[5:4], d1[3:0], d2[5:2], d2[1:0], d3};
                    dec_bytes_r = 2'd3;
                    dec_err_r   = 1'b0;
                end else if (v0 && v1 && v2 && p3) begin
                    // 1 padding '=' -> 2 output bytes
                    dec_data_r  = {8'h00, d0, d1[5:4], d1[3:0], d2[5:2], 8'h00};
                    dec_bytes_r = 2'd2;
                    dec_err_r   = 1'b0;
                end else if (v0 && v1 && p2 && p3) begin
                    // 2 padding '==' -> 1 output byte
                    dec_data_r  = {8'h00, d0, d1[5:4], 16'h0000};
                    dec_bytes_r = 2'd1;
                    dec_err_r   = 1'b0;
                end
            end

            assign dec_data_out  = dec_data_r;
            assign dec_out_bytes = dec_bytes_r;
            assign dec_err       = dec_err_r;
        end else begin : gen_no_decode
            assign dec_data_out  = 32'h0000_0000;
            assign dec_out_bytes = 2'd0;
            assign dec_err       = 1'b1;
        end
    endgenerate

    // ------------------------------------------------------------------------
    // Registered outputs (1-cycle latency, clean timing for AXI4-Lite reads)
    // ------------------------------------------------------------------------
    wire [31:0] next_data_out  = mode_dec ? dec_data_out  : enc_data_out;
    wire [1:0]  next_out_bytes = mode_dec ? dec_out_bytes : enc_out_bytes;
    wire        next_err       = mode_dec ? dec_err       : 1'b0;
    wire        next_valid     = ~next_err;

    always @(posedge clk) begin
        if (!rst_n) begin
            data_out <= 32'h0000_0000;
            status   <= {IP_ID, 12'h000, 2'd0, 1'b0, 1'b0};
        end else begin
            data_out <= next_data_out;
            status   <= {IP_ID, 12'h000, next_out_bytes, next_err, next_valid};
        end
    end

endmodule
