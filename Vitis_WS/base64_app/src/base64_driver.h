#ifndef BASE64_DRIVER_H
#define BASE64_DRIVER_H

#include "xil_types.h"
#include "xil_io.h"
#include "xparameters.h"

/* Base address from xparameters.h (Vitis 2025.2 SDT) */
#ifndef XPAR_BASE64_IP_0_BASEADDR
#define XPAR_BASE64_IP_0_BASEADDR  0x44A00000U
#endif

#define B64_BASEADDR        XPAR_BASE64_IP_0_BASEADDR

/* Register offsets */
#define B64_REG_CTRL        0x00U   /* R/W: [1:0]=LEN, [2]=MODE, [3]=URL_SAFE */
#define B64_REG_DATA_IN     0x04U   /* R/W: 24-bit raw bytes (Enc) / 32-bit ASCII (Dec) */
#define B64_REG_DATA_OUT    0x08U   /* RO : 32-bit ASCII (Enc) / 24-bit raw bytes (Dec) */
#define B64_REG_STATUS      0x0CU   /* RO : [31:16]=IP_ID, [3:2]=OUT_BYTES, [1]=ERR, [0]=VALID */

/* CTRL bit masks */
#define B64_CTRL_LEN_3B     0x03U
#define B64_CTRL_LEN_2B     0x02U
#define B64_CTRL_LEN_1B     0x01U
#define B64_CTRL_MODE_ENC   0x00U
#define B64_CTRL_MODE_DEC   0x04U
#define B64_CTRL_URL_SAFE   0x08U

/* STATUS helpers */
#define B64_EXPECTED_IP_ID  0xB641U
#define B64_ST_IP_ID(st)    (((st) >> 16) & 0xFFFFU)
#define B64_ST_OUT_BYTES(st) (((st) >> 2) & 0x03U)
#define B64_ST_ERR(st)      (((st) >> 1) & 0x01U)
#define B64_ST_VALID(st)    ((st) & 0x01U)

/* Low-level register read/write */
static inline void b64_write_reg(u32 offset, u32 val)
{
    Xil_Out32(B64_BASEADDR + offset, val);
}

static inline u32 b64_read_reg(u32 offset)
{
    return Xil_In32(B64_BASEADDR + offset);
}

/* Encode 1..3 bytes into 4 Base64 ASCII characters (packed in u32) */
static inline u32 b64_hw_encode_block(u8 b0, u8 b1, u8 b2, u8 len, u8 url_safe, u32 *status_out)
{
    u32 ctrl = (u32)(len & 0x03U) | B64_CTRL_MODE_ENC | (url_safe ? B64_CTRL_URL_SAFE : 0U);
    u32 din  = ((u32)b0 << 16) | ((u32)b1 << 8) | (u32)b2;
    u32 dout;

    b64_write_reg(B64_REG_CTRL, ctrl);
    b64_write_reg(B64_REG_DATA_IN, din);

    dout = b64_read_reg(B64_REG_DATA_OUT);
    if (status_out != NULL) {
        *status_out = b64_read_reg(B64_REG_STATUS);
    }
    return dout;
}

/* Decode 4 Base64 ASCII characters into 1..3 raw bytes (packed in [23:0] of u32) */
static inline u32 b64_hw_decode_block(u8 c0, u8 c1, u8 c2, u8 c3, u8 url_safe, u32 *status_out)
{
    u32 ctrl = B64_CTRL_MODE_DEC | (url_safe ? B64_CTRL_URL_SAFE : 0U);
    u32 din  = ((u32)c0 << 24) | ((u32)c1 << 16) | ((u32)c2 << 8) | (u32)c3;
    u32 dout;

    b64_write_reg(B64_REG_CTRL, ctrl);
    b64_write_reg(B64_REG_DATA_IN, din);

    dout = b64_read_reg(B64_REG_DATA_OUT);
    if (status_out != NULL) {
        *status_out = b64_read_reg(B64_REG_STATUS);
    }
    return dout;
}

#endif /* BASE64_DRIVER_H */
