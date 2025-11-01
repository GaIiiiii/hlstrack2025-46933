#ifndef _XF_SECURITY_SHA224_256_HPP_
#define _XF_SECURITY_SHA224_256_HPP_

#include <ap_int.h>
#include <hls_stream.h>

#include "xf_security/types.hpp"
#include "xf_security/utils.hpp"

// 宏定义
#define ROTR(n, x) ((x >> n) | (x << (32 - n)))
#define SHR(n, x) (x >> n)
#define CH(x, y, z) ((x & y) ^ ((~x) & z))
#define MAJ(x, y, z) ((x & y) ^ (x & z) ^ (y & z))
#define BSIG0(x) (ROTR(2, x) ^ ROTR(13, x) ^ ROTR(22, x))
#define BSIG1(x) (ROTR(6, x) ^ ROTR(11, x) ^ ROTR(25, x))
#define SSIG0(x) (ROTR(7, x) ^ ROTR(18, x) ^ SHR(3, x))
#define SSIG1(x) (ROTR(17, x) ^ ROTR(19, x) ^ SHR(10, x))

namespace xf {
namespace security {
namespace internal {

inline uint32_t swap_endian(uint32_t l) {
#pragma HLS INLINE
    return ((l & 0x000000ffUL) << 24) | ((l & 0x0000ff00UL) << 8) | 
           ((l & 0x00ff0000UL) >> 8) | ((l & 0xff000000UL) >> 24);
}

// 策略：8路展开W生成 - 最佳性能/资源平衡点
inline void generateW_Optimized(uint32_t W_in[16], uint32_t W_out[64]) {
#pragma HLS INLINE
#pragma HLS ARRAY_PARTITION variable=W_in complete
#pragma HLS ARRAY_PARTITION variable=W_out cyclic factor=16

    // 前16个直接复制
    for (int i = 0; i < 16; ++i) {
#pragma HLS UNROLL
        W_out[i] = W_in[i];
    }
    
    // 8路展开：每次处理8个，共6组迭代
    for (int i = 16; i < 64; i += 8) {
#pragma HLS UNROLL factor=8
        W_out[i]   = SSIG1(W_out[i-2])   + W_out[i-7]   + SSIG0(W_out[i-15])   + W_out[i-16];
        W_out[i+1] = SSIG1(W_out[i-1])   + W_out[i-6]   + SSIG0(W_out[i-14])   + W_out[i-15];
        W_out[i+2] = SSIG1(W_out[i])     + W_out[i-5]   + SSIG0(W_out[i-13])   + W_out[i-14];
        W_out[i+3] = SSIG1(W_out[i+1])   + W_out[i-4]   + SSIG0(W_out[i-12])   + W_out[i-13];
        W_out[i+4] = SSIG1(W_out[i+2])   + W_out[i-3]   + SSIG0(W_out[i-11])   + W_out[i-12];
        W_out[i+5] = SSIG1(W_out[i+3])   + W_out[i-2]   + SSIG0(W_out[i-10])   + W_out[i-11];
        W_out[i+6] = SSIG1(W_out[i+4])   + W_out[i-1]   + SSIG0(W_out[i-9])    + W_out[i-10];
        W_out[i+7] = SSIG1(W_out[i+5])   + W_out[i]     + SSIG0(W_out[i-8])    + W_out[i-9];
    }
}

// 策略：8路展开压缩函数 - 最佳性能/资源平衡点
inline void sha256Compress_Optimized(uint32_t H[8], uint32_t W[64], const uint32_t K[64]) {
#pragma HLS INLINE
#pragma HLS ARRAY_PARTITION variable=H complete
#pragma HLS ARRAY_PARTITION variable=W cyclic factor=16
#pragma HLS ARRAY_PARTITION variable=K cyclic factor=16

    uint32_t a = H[0], b = H[1], c = H[2], d = H[3];
    uint32_t e = H[4], f = H[5], g = H[6], h = H[7];
    
    // 8路展开：每次处理8轮，共8组迭代
    for (int t = 0; t < 64; t += 8) {
#pragma HLS UNROLL factor=8
        // 轮1
        {
            uint32_t T1 = h + BSIG1(e) + CH(e,f,g) + K[t] + W[t];
            uint32_t T2 = BSIG0(a) + MAJ(a,b,c);
            h = g; g = f; f = e; e = d + T1; d = c; c = b; b = a; a = T1 + T2;
        }
        // 轮2
        {
            uint32_t T1 = h + BSIG1(e) + CH(e,f,g) + K[t+1] + W[t+1];
            uint32_t T2 = BSIG0(a) + MAJ(a,b,c);
            h = g; g = f; f = e; e = d + T1; d = c; c = b; b = a; a = T1 + T2;
        }
        // 轮3
        {
            uint32_t T1 = h + BSIG1(e) + CH(e,f,g) + K[t+2] + W[t+2];
            uint32_t T2 = BSIG0(a) + MAJ(a,b,c);
            h = g; g = f; f = e; e = d + T1; d = c; c = b; b = a; a = T1 + T2;
        }
        // 轮4
        {
            uint32_t T1 = h + BSIG1(e) + CH(e,f,g) + K[t+3] + W[t+3];
            uint32_t T2 = BSIG0(a) + MAJ(a,b,c);
            h = g; g = f; f = e; e = d + T1; d = c; c = b; b = a; a = T1 + T2;
        }
        // 轮5
        {
            uint32_t T1 = h + BSIG1(e) + CH(e,f,g) + K[t+4] + W[t+4];
            uint32_t T2 = BSIG0(a) + MAJ(a,b,c);
            h = g; g = f; f = e; e = d + T1; d = c; c = b; b = a; a = T1 + T2;
        }
        // 轮6
        {
            uint32_t T1 = h + BSIG1(e) + CH(e,f,g) + K[t+5] + W[t+5];
            uint32_t T2 = BSIG0(a) + MAJ(a,b,c);
            h = g; g = f; f = e; e = d + T1; d = c; c = b; b = a; a = T1 + T2;
        }
        // 轮7
        {
            uint32_t T1 = h + BSIG1(e) + CH(e,f,g) + K[t+6] + W[t+6];
            uint32_t T2 = BSIG0(a) + MAJ(a,b,c);
            h = g; g = f; f = e; e = d + T1; d = c; c = b; b = a; a = T1 + T2;
        }
        // 轮8
        {
            uint32_t T1 = h + BSIG1(e) + CH(e,f,g) + K[t+7] + W[t+7];
            uint32_t T2 = BSIG0(a) + MAJ(a,b,c);
            h = g; g = f; f = e; e = d + T1; d = c; c = b; b = a; a = T1 + T2;
        }
    }
    
    H[0] += a; H[1] += b; H[2] += c; H[3] += d;
    H[4] += e; H[5] += f; H[6] += g; H[7] += h;
}

template <int h_width>
void sha256Core(hls::stream<ap_uint<32> >& msg_strm,
                hls::stream<ap_uint<64> >& len_strm,
                hls::stream<bool>& end_len_strm,
                hls::stream<ap_uint<h_width> >& hash_strm,
                hls::stream<bool>& end_hash_strm) {
#pragma HLS INLINE off
    
    static const uint32_t K[64] = {
        0x428a2f98UL, 0x71374491UL, 0xb5c0fbcfUL, 0xe9b5dba5UL, 0x3956c25bUL, 0x59f111f1UL, 0x923f82a4UL, 0xab1c5ed5UL,
        0xd807aa98UL, 0x12835b01UL, 0x243185beUL, 0x550c7dc3UL, 0x72be5d74UL, 0x80deb1feUL, 0x9bdc06a7UL, 0xc19bf174UL,
        0xe49b69c1UL, 0xefbe4786UL, 0x0fc19dc6UL, 0x240ca1ccUL, 0x2de92c6fUL, 0x4a7484aaUL, 0x5cb0a9dcUL, 0x76f988daUL,
        0x983e5152UL, 0xa831c66dUL, 0xb00327c8UL, 0xbf597fc7UL, 0xc6e00bf3UL, 0xd5a79147UL, 0x06ca6351UL, 0x14292967UL,
        0x27b70a85UL, 0x2e1b2138UL, 0x4d2c6dfcUL, 0x53380d13UL, 0x650a7354UL, 0x766a0abbUL, 0x81c2c92eUL, 0x92722c85UL,
        0xa2bfe8a1UL, 0xa81a664bUL, 0xc24b8b70UL, 0xc76c51a3UL, 0xd192e819UL, 0xd6990624UL, 0xf40e3585UL, 0x106aa070UL,
        0x19a4c116UL, 0x1e376c08UL, 0x2748774cUL, 0x34b0bcb5UL, 0x391c0cb3UL, 0x4ed8aa4aUL, 0x5b9cca4fUL, 0x682e6ff3UL,
        0x748f82eeUL, 0x78a5636fUL, 0x84c87814UL, 0x8cc70208UL, 0x90befffaUL, 0xa4506cebUL, 0xbef9a3f7UL, 0xc67178f2UL};
#pragma HLS ARRAY_PARTITION variable=K cyclic factor=16
#pragma HLS BIND_STORAGE variable=K type=rom_1p impl=lutram

LOOP_MESSAGES:
    for (bool end_flag = end_len_strm.read(); !end_flag; end_flag = end_len_strm.read()) {
#pragma HLS LOOP_TRIPCOUNT min=1 max=1
        
        uint64_t len = len_strm.read();
        uint64_t L = 8 * len;
        uint64_t blk_num = (len >> 6) + 1 + ((len & 0x3f) > 55);
        
        // 初始化H
        uint32_t H[8];
#pragma HLS ARRAY_PARTITION variable=H complete
        
        if (h_width == 224) {
            H[0] = 0xc1059ed8UL; H[1] = 0x367cd507UL;
            H[2] = 0x3070dd17UL; H[3] = 0xf70e5939UL;
            H[4] = 0xffc00b31UL; H[5] = 0x68581511UL;
            H[6] = 0x64f98fa7UL; H[7] = 0xbefa4fa4UL;
        } else {
            H[0] = 0x6a09e667UL; H[1] = 0xbb67ae85UL;
            H[2] = 0x3c6ef372UL; H[3] = 0xa54ff53aUL;
            H[4] = 0x510e527fUL; H[5] = 0x9b05688cUL;
            H[6] = 0x1f83d9abUL; H[7] = 0x5be0cd19UL;
        }
        
    LOOP_BLOCKS:
        for (uint64_t blk = 0; blk < blk_num; ++blk) {
#pragma HLS LOOP_TRIPCOUNT min=1 max=2
            
            uint32_t W_in[16];
            uint32_t W[64];
#pragma HLS ARRAY_PARTITION variable=W_in complete
#pragma HLS ARRAY_PARTITION variable=W cyclic factor=16
            
            uint64_t bytes_processed = blk * 64;
            ap_uint<6> left = len - bytes_processed;
            bool is_full_block = (blk < (len >> 6));
            
            if (is_full_block) {
                // 完整块 - 直接读取
                for (int i = 0; i < 16; ++i) {
#pragma HLS UNROLL
                    W_in[i] = swap_endian(msg_strm.read());
                }
            } else {
                // Padding块
                ap_uint<4> full_words = left >> 2;
                ap_uint<2> remain_bytes = left & 3;
                bool is_single_pad = (left < 56);
                
                for (int i = 0; i < 16; ++i) {
#pragma HLS UNROLL
                    if (i < full_words) {
                        W_in[i] = swap_endian(msg_strm.read());
                    } else if (i == full_words && remain_bytes > 0) {
                        uint32_t l = msg_strm.read();
                        uint32_t swapped = swap_endian(l);
                        uint32_t mask = (0xFFFFFFFFUL << (8 * (4 - remain_bytes)));
                        uint32_t pad = (0x80UL << (8 * (3 - remain_bytes)));
                        W_in[i] = (swapped & mask) | pad;
                    } else if (i == full_words && remain_bytes == 0) {
                        W_in[i] = 0x80000000UL;
                    } else if (is_single_pad && i == 14) {
                        W_in[i] = (uint32_t)(L >> 32);
                    } else if (is_single_pad && i == 15) {
                        W_in[i] = (uint32_t)(L);
                    } else if (!is_single_pad && blk == blk_num - 1 && i == 14) {
                        W_in[i] = (uint32_t)(L >> 32);
                    } else if (!is_single_pad && blk == blk_num - 1 && i == 15) {
                        W_in[i] = (uint32_t)(L);
                    } else {
                        W_in[i] = 0;
                    }
                }
            }
            
            generateW_Optimized(W_in, W);
            sha256Compress_Optimized(H, W, K);
        }
        
        // 输出结果
        if (h_width == 224) {
            ap_uint<224> result;
            for (int i = 0; i < 7; ++i) {
#pragma HLS UNROLL
                result.range(32*i+31, 32*i) = swap_endian(H[i]);
            }
            hash_strm.write(result);
        } else {
            ap_uint<256> result;
            for (int i = 0; i < 8; ++i) {
#pragma HLS UNROLL
                result.range(32*i+31, 32*i) = swap_endian(H[i]);
            }
            hash_strm.write(result);
        }
        end_hash_strm.write(false);
    }
    end_hash_strm.write(true);
}

} // namespace internal

template <int m_width>
void sha224(hls::stream<ap_uint<m_width> >& msg_strm,
            hls::stream<ap_uint<64> >& len_strm,
            hls::stream<bool>& end_len_strm,
            hls::stream<ap_uint<224> >& hash_strm,
            hls::stream<bool>& end_hash_strm) {
#pragma HLS INTERFACE mode=ap_ctrl_none port=return
#pragma HLS INTERFACE mode=axis port=msg_strm
#pragma HLS INTERFACE mode=axis port=len_strm
#pragma HLS INTERFACE mode=axis port=end_len_strm
#pragma HLS INTERFACE mode=axis port=hash_strm
#pragma HLS INTERFACE mode=axis port=end_hash_strm
    
    internal::sha256Core<224>(msg_strm, len_strm, end_len_strm,
                              hash_strm, end_hash_strm);
}

template <int m_width>
void sha256(hls::stream<ap_uint<m_width> >& msg_strm,
            hls::stream<ap_uint<64> >& len_strm,
            hls::stream<bool>& end_len_strm,
            hls::stream<ap_uint<256> >& hash_strm,
            hls::stream<bool>& end_hash_strm) {
#pragma HLS INTERFACE mode=ap_ctrl_none port=return
#pragma HLS INTERFACE mode=axis port=msg_strm
#pragma HLS INTERFACE mode=axis port=len_strm
#pragma HLS INTERFACE mode=axis port=end_len_strm
#pragma HLS INTERFACE mode=axis port=hash_strm
#pragma HLS INTERFACE mode=axis port=end_hash_strm
    
    internal::sha256Core<256>(msg_strm, len_strm, end_len_strm,
                              hash_strm, end_hash_strm);
}

} // namespace security
} // namespace xf

#undef ROTR
#undef SHR
#undef CH
#undef MAJ
#undef BSIG0
#undef BSIG1
#undef SSIG0
#undef SSIG1

#endif
