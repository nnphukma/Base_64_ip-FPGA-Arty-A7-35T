#include "xil_printf.h"
#include "xil_types.h"
#include "xil_io.h"
#include "xuartlite_l.h"
#include "xparameters.h"
#include "base64_driver.h"

/* Peripheral base addresses (Vitis 2025.2 SDT) */
#define UART_BASEADDR   XPAR_XUARTLITE_0_BASEADDR
#define BTN_BASEADDR    XPAR_XGPIO_0_BASEADDR

#define MAX_IN_LEN      120
#define MAX_OUT_LEN     164

/* Set 0 for Vitis Serial Monitor (which already has Local Echo enabled).
 * Set 1 if using a terminal with Local Echo OFF (e.g. default PuTTY). */
#define UART_REMOTE_ECHO 0

/* Static buffers to keep MicroBlaze stack usage minimal (32KB BRAM) */
static u8   g_in_buf[MAX_IN_LEN + 4];
static char g_out_buf[MAX_OUT_LEN + 4];
static char g_sw_buf[MAX_OUT_LEN + 4];

/* ============================================================================
 * UART Helper Functions (115200 baud, 8N1 - works with PuTTY/TeraTerm/Vitis)
 * ============================================================================ */
static char uart_getc(void)
{
    return (char)XUartLite_RecvByte(UART_BASEADDR);
}

static void uart_putc(char c)
{
    XUartLite_SendByte(UART_BASEADDR, (u8)c);
}

/* Read a line from Serial Monitor with echo & backspace support */
static int uart_read_line(char *buf, int max_len)
{
    static int prev_was_cr = 0;
    int len = 0;

    while (1) {
        char c = uart_getc();

        /* Ignore LF right after CR (CRLF line endings) */
        if (c == '\n' && prev_was_cr) {
            prev_was_cr = 0;
            continue;
        }
        prev_was_cr = 0;

        if (c == '\r' || c == '\n') {
            if (c == '\r') {
                prev_was_cr = 1;
            }
            xil_printf("\r\n");
            buf[len] = '\0';
            return len;
        } else if (c == '\b' || c == 0x7F) {
            if (len > 0) {
                len--;
#if UART_REMOTE_ECHO
                xil_printf("\b \b");
#endif
            }
        } else if (c >= 0x20 && c <= 0x7E) {
            if (len < max_len) {
                buf[len++] = c;
#if UART_REMOTE_ECHO
                uart_putc(c);
#endif
            }
        }
    }
}

/* ============================================================================
 * High-Level HW Base64 Buffer Encode / Decode (Arbitrary Length)
 * ============================================================================ */
static int hw_base64_encode_buf(const u8 *src, int src_len, char *dst, u8 url_safe)
{
    int i = 0;
    int out_idx = 0;

    while (i < src_len) {
        int rem = src_len - i;
        u8 len = (rem >= 3) ? 3U : (u8)rem;
        u8 b0  = src[i];
        u8 b1  = (len >= 2U) ? src[i + 1] : 0U;
        u8 b2  = (len >= 3U) ? src[i + 2] : 0U;
        u32 dout = b64_hw_encode_block(b0, b1, b2, len, url_safe, NULL);

        dst[out_idx++] = (char)((dout >> 24) & 0xFFU);
        dst[out_idx++] = (char)((dout >> 16) & 0xFFU);
        dst[out_idx++] = (char)((dout >> 8)  & 0xFFU);
        dst[out_idx++] = (char)(dout & 0xFFU);

        i += len;
    }

    dst[out_idx] = '\0';
    return out_idx;
}

/* Returns decoded byte length >= 0 on success, or -1 on decode/padding error */
static int hw_base64_decode_buf(const char *src, int src_len, u8 *dst, u8 url_safe)
{
    int i = 0;
    int out_idx = 0;

    if ((src_len == 0) || ((src_len % 4) != 0)) {
        return -1;
    }

    while (i < src_len) {
        u32 st = 0;
        u32 dout = b64_hw_decode_block((u8)src[i], (u8)src[i + 1],
                                       (u8)src[i + 2], (u8)src[i + 3],
                                       url_safe, &st);
        u8 nbytes;

        if (B64_ST_ERR(st) || !B64_ST_VALID(st)) {
            return -1;
        }

        nbytes = (u8)B64_ST_OUT_BYTES(st);

        /* Padding can only appear in the final 4-char block */
        if ((nbytes < 3U) && ((i + 4) < src_len)) {
            return -1;
        }

        if (nbytes >= 1U) {
            dst[out_idx++] = (u8)((dout >> 16) & 0xFFU);
        }
        if (nbytes >= 2U) {
            dst[out_idx++] = (u8)((dout >> 8) & 0xFFU);
        }
        if (nbytes >= 3U) {
            dst[out_idx++] = (u8)(dout & 0xFFU);
        }

        i += 4;
    }

    dst[out_idx] = '\0';
    return out_idx;
}

/* ============================================================================
 * Software Reference Base64 Encoder (for HW vs SW verification)
 * ============================================================================ */
static int sw_base64_encode_buf(const u8 *src, int src_len, char *dst, u8 url_safe)
{
    static const char tbl_std[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    static const char tbl_url[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    const char *tbl = url_safe ? tbl_url : tbl_std;
    int i = 0;
    int out_idx = 0;

    while (i < src_len) {
        int rem = src_len - i;
        u8 b0 = src[i];
        u8 b1 = (rem >= 2) ? src[i + 1] : 0U;
        u8 b2 = (rem >= 3) ? src[i + 2] : 0U;

        dst[out_idx++] = tbl[(b0 >> 2) & 0x3FU];
        dst[out_idx++] = tbl[((b0 & 0x03U) << 4) | ((b1 >> 4) & 0x0FU)];
        dst[out_idx++] = (rem >= 2) ? tbl[((b1 & 0x0FU) << 2) | ((b2 >> 6) & 0x03U)] : '=';
        dst[out_idx++] = (rem >= 3) ? tbl[b2 & 0x3FU] : '=';

        i += (rem >= 3) ? 3 : rem;
    }

    dst[out_idx] = '\0';
    return out_idx;
}

static int str_equal(const char *a, const char *b)
{
    int i = 0;
    while (a[i] != '\0' && b[i] != '\0') {
        if (a[i] != b[i]) {
            return 0;
        }
        i++;
    }
    return (a[i] == b[i]);
}

static int hex_nibble(char c)
{
    if (c >= '0' && c <= '9') return (c - '0');
    if (c >= 'a' && c <= 'f') return (c - 'a' + 10);
    if (c >= 'A' && c <= 'F') return (c - 'A' + 10);
    return -1;
}

/* ============================================================================
 * Automated RFC 4648 & Extension Self-Test Suite (matches XSim testbench)
 * ============================================================================ */
static int check_block_case(const char *name, u32 ctrl, u32 din,
                            u32 exp_dout, u8 exp_bytes, u8 exp_err)
{
    u32 dout, st, exp_st;

    b64_write_reg(B64_REG_CTRL, ctrl);
    b64_write_reg(B64_REG_DATA_IN, din);
    dout = b64_read_reg(B64_REG_DATA_OUT);
    st   = b64_read_reg(B64_REG_STATUS);

    exp_st = ((u32)B64_EXPECTED_IP_ID << 16) |
             ((u32)(exp_bytes & 0x03U) << 2) |
             ((u32)(exp_err & 0x01U) << 1) |
             ((u32)(!exp_err));

    if (dout == exp_dout && st == exp_st) {
        xil_printf("  [PASS] %-24s | DIN=0x%08X -> DOUT=0x%08X | ST=0x%08X\r\n",
                   name, din, dout, st);
        return 1;
    } else {
        xil_printf("  [FAIL] %-24s | GOT DOUT=0x%08X (EXP 0x%08X) ST=0x%08X (EXP 0x%08X)\r\n",
                   name, dout, exp_dout, st, exp_st);
        return 0;
    }
}

static void run_self_test(void)
{
    int pass = 0;
    int total = 0;

    xil_printf("\r\n--- CHAY BO KIEM THU TU DONG RFC 4648 & MO RONG ---\r\n");

    total++; pass += check_block_case("ENC Default 3B 'Man'",    0x00U, 0x004D616EU, 0x54574675U, 3U, 0U);
    total++; pass += check_block_case("ENC RFC4648 1B 'f'",      0x01U, 0x00660000U, 0x5A673D3DU, 1U, 0U);
    total++; pass += check_block_case("ENC RFC4648 2B 'fo'",     0x02U, 0x00666F00U, 0x5A6D383DU, 2U, 0U);
    total++; pass += check_block_case("ENC RFC4648 3B 'foo'",    0x03U, 0x00666F6FU, 0x5A6D3976U, 3U, 0U);
    total++; pass += check_block_case("ENC RFC4648 3B 'bar'",    0x03U, 0x00626172U, 0x596D4679U, 3U, 0U);
    total++; pass += check_block_case("ENC All-Zero 0x000000",   0x03U, 0x00000000U, 0x41414141U, 3U, 0U);
    total++; pass += check_block_case("ENC All-One  0xFFFFFF",   0x03U, 0x00FFFFFFU, 0x2F2F2F2FU, 3U, 0U);
    total++; pass += check_block_case("ENC Std idx 62/63 +/+/",  0x03U, 0x00FBFFBFU, 0x2B2F2B2FU, 3U, 0U);
    total++; pass += check_block_case("ENC URL idx 62/63 -_-_",  0x0BU, 0x00FBFFBFU, 0x2D5F2D5FU, 3U, 0U);
    total++; pass += check_block_case("DEC 3B 'TWFu' -> 'Man'",  0x04U, 0x54574675U, 0x004D616EU, 3U, 0U);
    total++; pass += check_block_case("DEC 2B 'Zm8=' -> 'fo'",   0x04U, 0x5A6D383DU, 0x00666F00U, 2U, 0U);
    total++; pass += check_block_case("DEC 1B 'Zg==' -> 'f'",    0x04U, 0x5A673D3DU, 0x00660000U, 1U, 0U);
    total++; pass += check_block_case("DEC URL '-_-_' -> FBFFBF",0x0CU, 0x2D5F2D5FU, 0x00FBFFBFU, 3U, 0U);
    total++; pass += check_block_case("DEC ERR Invalid '@!#?'",  0x04U, 0x4021233FU, 0x00000000U, 0U, 1U);
    total++; pass += check_block_case("DEC ERR Bad Pad 'AA=A'",  0x04U, 0x41413D41U, 0x00000000U, 0U, 1U);

    xil_printf("=> KET QUA: %d / %d PASS (%s)\r\n",
               pass, total, (pass == total) ? "ALL PASSED!" : "FAILED!");
}

/* ============================================================================
 * Interactive Menu Actions
 * ============================================================================ */
static void do_interactive_encode(u8 url_safe)
{
    int in_len, out_len;

    xil_printf("\r\n[%s] Nhap chuoi can ma hoa (toi da %d ky tu, nhan Enter):\r\n> ",
               url_safe ? "ENCODE URL-SAFE" : "ENCODE STANDARD", MAX_IN_LEN);
    in_len = uart_read_line((char *)g_in_buf, MAX_IN_LEN);

    out_len = hw_base64_encode_buf(g_in_buf, in_len, g_out_buf, url_safe);
    sw_base64_encode_buf(g_in_buf, in_len, g_sw_buf, url_safe);

    xil_printf("  Input  (%d byte) : \"%s\"\r\n", in_len, (char *)g_in_buf);
    xil_printf("  HW Out (%d char) : %s\r\n", out_len, g_out_buf);
    xil_printf("  SW Ref (%d char) : %s\r\n", out_len, g_sw_buf);
    xil_printf("  Doi chieu HW==SW : %s\r\n", str_equal(g_out_buf, g_sw_buf) ? "MATCH [OK]" : "MISMATCH [ERR]");
}

static void do_interactive_decode(u8 url_safe)
{
    int in_len, dec_len, i;

    xil_printf("\r\n[%s] Nhap chuoi Base64 can giai ma (boi so cua 4 ky tu):\r\n> ",
               url_safe ? "DECODE URL-SAFE" : "DECODE STANDARD");
    in_len = uart_read_line(g_out_buf, MAX_OUT_LEN);

    dec_len = hw_base64_decode_buf(g_out_buf, in_len, g_in_buf, url_safe);
    if (dec_len < 0) {
        xil_printf("  [LOI] Chuoi Base64 khong hop le (sai do dai, ky tu la, hoac padding '=' sai)!\r\n");
        return;
    }

    xil_printf("  Input  (%d char) : %s\r\n", in_len, g_out_buf);
    xil_printf("  HW Dec (%d byte) : \"", dec_len);
    for (i = 0; i < dec_len; i++) {
        char ch = (char)g_in_buf[i];
        uart_putc((ch >= 0x20 && ch <= 0x7E) ? ch : '.');
    }
    xil_printf("\"\r\n  Dang Hex         : ");
    for (i = 0; i < dec_len; i++) {
        xil_printf("%02X ", g_in_buf[i]);
    }
    xil_printf("\r\n");
}

static void do_raw_hex_test(void)
{
    char line[32];
    int len_str, i;
    u8 bytes[3] = {0, 0, 0};
    u8 nbytes = 0;
    u32 dout, st;

    xil_printf("\r\n[RAW HEX ENCODE] Nhap 1, 2 hoac 3 byte dang Hex (vd: 4D616E hoac 666F hoac 66):\r\n> ");
    len_str = uart_read_line(line, 16);

    if (len_str != 2 && len_str != 4 && len_str != 6) {
        xil_printf("  [LOI] Can nhap dung 2, 4 hoac 6 ky tu Hex (1, 2 hoac 3 byte)!\r\n");
        return;
    }

    nbytes = (u8)(len_str / 2);
    for (i = 0; i < (int)nbytes; i++) {
        int hi = hex_nibble(line[i * 2]);
        int lo = hex_nibble(line[i * 2 + 1]);
        if (hi < 0 || lo < 0) {
            xil_printf("  [LOI] Ky tu Hex khong hop le!\r\n");
            return;
        }
        bytes[i] = (u8)((hi << 4) | lo);
    }

    dout = b64_hw_encode_block(bytes[0], bytes[1], bytes[2], nbytes, 0U, &st);
    xil_printf("  CTRL     = 0x%08X (LEN=%d)\r\n", (u32)nbytes, (int)nbytes);
    xil_printf("  DATA_IN  = 0x00%02X%02X%02X\r\n", bytes[0], bytes[1], bytes[2]);
    xil_printf("  DATA_OUT = 0x%08X -> \"%c%c%c%c\"\r\n",
               dout,
               (char)((dout >> 24) & 0xFFU),
               (char)((dout >> 16) & 0xFFU),
               (char)((dout >> 8)  & 0xFFU),
               (char)(dout & 0xFFU));
    xil_printf("  STATUS   = 0x%08X (IP_ID=0x%04X, OUT_BYTES=%d, ERR=%d, VALID=%d)\r\n",
               st, B64_ST_IP_ID(st), B64_ST_OUT_BYTES(st), B64_ST_ERR(st), B64_ST_VALID(st));
}

static void do_push_button_demo(void)
{
    u32 btn_val = Xil_In32(BTN_BASEADDR) & 0x0FU;
    char msg[16];
    int msg_len;

    /* Format "BTN=0xX" and encode via base64_ip */
    msg[0] = 'B'; msg[1] = 'T'; msg[2] = 'N'; msg[3] = '=';
    msg[4] = '0'; msg[5] = 'x';
    msg[6] = (btn_val < 10U) ? (char)('0' + btn_val) : (char)('A' + (btn_val - 10U));
    msg[7] = '\0';
    msg_len = 7;

    hw_base64_encode_buf((const u8 *)msg, msg_len, g_out_buf, 0U);
    xil_printf("\r\n[PUSH BUTTONS DEMO] Trang thai BTN[3:0] = 0x%X (bit: %d%d%d%d)\r\n",
               btn_val,
               (int)((btn_val >> 3) & 1U), (int)((btn_val >> 2) & 1U),
               (int)((btn_val >> 1) & 1U), (int)(btn_val & 1U));
    xil_printf("  Chuoi goc : \"%s\" -> Base64 HW : %s\r\n", msg, g_out_buf);
}

static void print_menu(void)
{
    xil_printf("\r\n=================== MENU DIEU KHIEN BASE64_IP ===================\r\n");
    xil_printf("  [1] Ma hoa chuoi (Encode - RFC 4648 Standard: '+', '/')\r\n");
    xil_printf("  [2] Giai ma Base64 (Decode - RFC 4648 Standard)\r\n");
    xil_printf("  [3] Ma hoa chuoi (Encode - URL-Safe: '-', '_')\r\n");
    xil_printf("  [4] Giai ma Base64 (Decode - URL-Safe)\r\n");
    xil_printf("  [5] Chay bo kiem thu tu dong 15 Test Vectors (RFC 4648)\r\n");
    xil_printf("  [6] Test truc tiep thanh ghi 1..3 byte Hex (DATA_IN/DATA_OUT)\r\n");
    xil_printf("  [7] Doc nut nhan Arty A7 (Push Buttons) va ma hoa Base64\r\n");
    xil_printf("  [0] Hien lai Menu\r\n");
    xil_printf("=================================================================\r\n");
}

/* ============================================================================
 * Main Entry Point
 * ============================================================================ */
int main(void)
{
    u32 st;
    u32 ip_id;
    char cmd[8];

    /* Flush any stale bytes from UART RX FIFO on startup */
    while (!XUartLite_IsReceiveEmpty(UART_BASEADDR)) {
        (void)XUartLite_RecvByte(UART_BASEADDR);
    }

    /* Trigger initial read of STATUS to check IP_ID */
    b64_write_reg(B64_REG_CTRL, 0x00U);
    b64_write_reg(B64_REG_DATA_IN, 0x004D616EU);
    st = b64_read_reg(B64_REG_STATUS);
    ip_id = B64_ST_IP_ID(st);

    xil_printf("\r\n\r\n");
    xil_printf("=================================================================\r\n");
    xil_printf("   DE TAI NHOM B: BASE64_IP (3 BYTE VAO -> 4 KY TU RA)\r\n");
    xil_printf("   Board: Arty A7-35 | CPU: MicroBlaze 100MHz | UART: 115200\r\n");
    xil_printf("   IP BaseAddr: 0x%08X | IP_ID: 0x%04X [%s]\r\n",
               B64_BASEADDR, ip_id,
               (ip_id == B64_EXPECTED_IP_ID) ? "OK" : "CHECK HW");
    xil_printf("=================================================================\r\n");

    /* Run quick automated self-test on boot */
    run_self_test();
    print_menu();

    while (1) {
        int idx = 0;
        xil_printf("\r\nChon chuc nang [0-7]: ");
        uart_read_line(cmd, 4);

        /* Skip any accidental leading spaces */
        while (cmd[idx] == ' ') {
            idx++;
        }

        switch (cmd[idx]) {
            case '1': do_interactive_encode(0U); break;
            case '2': do_interactive_decode(0U); break;
            case '3': do_interactive_encode(1U); break;
            case '4': do_interactive_decode(1U); break;
            case '5': run_self_test();           break;
            case '6': do_raw_hex_test();         break;
            case '7': do_push_button_demo();     break;
            case '0': print_menu();              break;
            default:
                xil_printf("  Lua chon khong hop le! Nhap 0..7 (0 de xem lai Menu).\r\n");
                break;
        }
    }

    return 0;
}
