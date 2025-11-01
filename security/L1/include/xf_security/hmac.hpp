/*
 * Copyright 2019 Xilinx, Inc.
 * Fixed and Optimized for minimum latency
 */

#ifndef _XF_SECURITY_HMAC_HPP_
#define _XF_SECURITY_HMAC_HPP_

#include <ap_int.h>
#include <hls_stream.h>
#include <xf_security/types.hpp>

#if !defined(__SYNTHESIS__) && XF_SECURITY_DECRYPT_DEBUG == 1
#include <iostream>
#endif

namespace xf {
namespace security {
namespace internal {

// 修复1: expandStrm需要处理循环
template <int lW, int keyLen>
void expandStrm(hls::stream<bool>& eInStrm, hls::stream<bool>& eOutStrm, hls::stream<ap_uint<lW> >& lenStrm) {
#pragma HLS INLINE off
    while (true) {
#pragma HLS PIPELINE II=1
        bool e = eInStrm.read();
        if (e) {
            eOutStrm.write(true);
            break;
        }
        eOutStrm.write(false);
        lenStrm.write(ap_uint<lW>(keyLen));
    }
}

// 修复2: genPad需要处理循环
template <int dataW, int hshW, int blockSize>
void genPad(hls::stream<ap_uint<hshW> >& keyHashStrm,
            hls::stream<bool>& ekeyHashStrm,
            hls::stream<ap_uint<blockSize * 8> >& kipadStrm,
            hls::stream<ap_uint<blockSize * 8> >& kopadStrm,
            hls::stream<bool>& eKipadStrm) {
#pragma HLS INLINE off
    
    while (true) {
        bool end = ekeyHashStrm.read();
        if (end) {
            eKipadStrm.write(true);
            break;
        }
        
#pragma HLS PIPELINE II=1
        ap_uint<hshW> keyHash = keyHashStrm.read();
        
        ap_uint<blockSize * 8> kipad;
        ap_uint<blockSize * 8> kopad;
        ap_uint<blockSize * 8> k1 = 0;
        
        // 重排序哈希值
        for (int i = 0; i < hshW / dataW; i++) {
#pragma HLS UNROLL
            k1.range(blockSize * 8 - i * dataW - 1, blockSize * 8 - (i + 1) * dataW) =
                keyHash.range(i * dataW + dataW - 1, i * dataW);
        }
        
        // 完全展开XOR操作
        for (int i = 0; i < blockSize; i++) {
#pragma HLS UNROLL
            kipad.range(i * 8 + 7, i * 8) = k1.range(i * 8 + 7, i * 8) ^ 0x36;
            kopad.range(i * 8 + 7, i * 8) = k1.range(i * 8 + 7, i * 8) ^ 0x5c;
        }
        
        kipadStrm.write(kipad);
        kopadStrm.write(kopad);
        eKipadStrm.write(false);
    }
}

// 修复3: kpadHash需要正确的dataflow
template <int dataW, int lW, int hshW, int keyLen, int blockSize, template <int iW, int ilW, int oW> class F>
void kpadHash(hls::stream<ap_uint<dataW> >& keyStrm,
              hls::stream<bool>& eStrm,
              hls::stream<ap_uint<blockSize * 8> >& kipadStrm,
              hls::stream<ap_uint<blockSize * 8> >& kopadStrm,
              hls::stream<bool>& eKipadStrm) {
#pragma HLS INLINE off
#pragma HLS dataflow

    hls::stream<bool> eKeyStrm("eKeyStrm");
#pragma HLS STREAM variable=eKeyStrm depth=2
    hls::stream<ap_uint<lW> > keyLenStrm("keyLenStrm");
#pragma HLS STREAM variable=keyLenStrm depth=2
    hls::stream<ap_uint<hshW> > keyHashStrm("keyHashStrm");
#pragma HLS STREAM variable=keyHashStrm depth=2
    hls::stream<bool> ekeyHashStrm("ekeyHashStrm");
#pragma HLS STREAM variable=ekeyHashStrm depth=2

    expandStrm<lW, keyLen>(eStrm, eKeyStrm, keyLenStrm);
    F<dataW, lW, hshW>::hash(keyStrm, keyLenStrm, eKeyStrm, keyHashStrm, ekeyHashStrm);
    genPad<dataW, hshW, blockSize>(keyHashStrm, ekeyHashStrm, kipadStrm, kopadStrm, eKipadStrm);
}

// 修复4: kpad小key分支的循环处理
template <int dataW, int lW, int hshW, int keyLen, int blockSize, template <int iW, int ilW, int oW> class F>
void kpad(hls::stream<ap_uint<dataW> >& keyStrm,
          hls::stream<bool>& eStrm,
          hls::stream<ap_uint<blockSize * 8> >& kipadStrm,
          hls::stream<ap_uint<blockSize * 8> >& kopadStrm,
          hls::stream<bool>& eKipadStrm) {
#pragma HLS INLINE off
    
    if (keyLen > blockSize) {
        kpadHash<dataW, lW, hshW, keyLen, blockSize, F>(keyStrm, eStrm, kipadStrm, kopadStrm, eKipadStrm);
    } else {
        // 小key直接处理
        while (true) {
            bool end = eStrm.read();
            if (end) {
                eKipadStrm.write(true);
                break;
            }
            
            ap_uint<blockSize * 8> k1 = 0;
            
            // 读取key - 保持原有逻辑但优化pipeline
            constexpr int NUM_WORDS = (keyLen * 8 + dataW - 1) / dataW;
            for (int i = 0; i < NUM_WORDS; i++) {
#pragma HLS PIPELINE II=1
                ap_uint<dataW> tmp = keyStrm.read();
                k1 <<= dataW;
                k1.range(dataW - 1 + ((blockSize - keyLen) * 8), ((blockSize - keyLen) * 8)) = tmp;
            }
            
            // 完全展开pad计算
            ap_uint<blockSize * 8> kipad;
            ap_uint<blockSize * 8> kopad;
            
            for (int i = 0; i < blockSize; i++) {
#pragma HLS UNROLL
                kipad(i * 8 + 7, i * 8) = 0x36 ^ k1.range(i * 8 + 7, i * 8);
                kopad(i * 8 + 7, i * 8) = 0x5c ^ k1.range(i * 8 + 7, i * 8);
            }
            
            kipadStrm.write(kipad);
            kopadStrm.write(kopad);
            eKipadStrm.write(false);
        }
    }
}

// 修复5: mergeKipad循环处理
template <int dataW, int lW, int hshW, int blockSize>
void mergeKipad(hls::stream<ap_uint<blockSize * 8> >& kipadStrm,
                hls::stream<ap_uint<blockSize * 8> >& kopadInStrm,
                hls::stream<ap_uint<dataW> >& msgStrm,
                hls::stream<ap_uint<lW> >& msgLenStrm,
                hls::stream<bool>& eLenStrm2,
                hls::stream<ap_uint<dataW> >& mergeKipadStrm,
                hls::stream<ap_uint<lW> >& mergeKipadLenStrm,
                hls::stream<bool>& eMergeKipadLenStrm,
                hls::stream<ap_uint<blockSize * 8> >& kopadOutStrm) {
#pragma HLS INLINE off
    
    while (true) {
        bool end = eLenStrm2.read();
        if (end) {
            eMergeKipadLenStrm.write(true);
            break;
        }
        
        eMergeKipadLenStrm.write(false);
        
        ap_uint<lW> ml = msgLenStrm.read();
        ap_uint<lW> mergeKipadLen = ml + blockSize;
        mergeKipadLenStrm.write(mergeKipadLen);
        
        ap_uint<blockSize * 8> kipad = kipadStrm.read();
        kopadOutStrm.write(kopadInStrm.read());
        
        // 输出kipad
        constexpr int KIPAD_WORDS = (blockSize * 8 + dataW - 1) / dataW;
        for (int i = 0; i < KIPAD_WORDS; i++) {
#pragma HLS PIPELINE II=1
            mergeKipadStrm.write(kipad.range(blockSize * 8 - 1, blockSize * 8 - dataW));
            kipad <<= dataW;
        }
        
        // 输出消息
        ap_uint<lW> msg_words = (ml * 8 + dataW - 1) / dataW;
        for (ap_uint<lW> i = 0; i < msg_words; i++) {
#pragma HLS PIPELINE II=1
            mergeKipadStrm.write(msgStrm.read());
        }
    }
}

// msgHash保持不变
template <int dataW, int lW, int hshW, int keyLen, int blockSize, template <int iW, int ilW, int oW> class F>
void msgHash(hls::stream<ap_uint<blockSize * 8> >& kipadStrm,
             hls::stream<ap_uint<blockSize * 8> >& kopadInStrm,
             hls::stream<ap_uint<dataW> >& msgStrm,
             hls::stream<ap_uint<lW> >& msgLenStrm,
             hls::stream<bool>& eLenStrm,
             hls::stream<ap_uint<blockSize * 8> >& kopadOutStrm,
             hls::stream<ap_uint<hshW> >& msgHashStrm,
             hls::stream<bool>& eMsgHashStrm) {
#pragma HLS INLINE off
#pragma HLS dataflow

    hls::stream<ap_uint<dataW> > mergeKipadStrm("mergeKipadStrm");
#pragma HLS STREAM variable=mergeKipadStrm depth=32
    hls::stream<ap_uint<lW> > mergeKipadLenStrm("mergeKipadLenStrm");
#pragma HLS STREAM variable=mergeKipadLenStrm depth=2
    hls::stream<bool> eMergeKipadLenStrm("eMergeKipadLenStrm");
#pragma HLS STREAM variable=eMergeKipadLenStrm depth=2

    mergeKipad<dataW, lW, hshW, blockSize>(kipadStrm, kopadInStrm, msgStrm, msgLenStrm, eLenStrm, 
                                           mergeKipadStrm, mergeKipadLenStrm, eMergeKipadLenStrm, kopadOutStrm);

    F<dataW, lW, hshW>::hash(mergeKipadStrm, mergeKipadLenStrm, eMergeKipadLenStrm, msgHashStrm, eMsgHashStrm);
}

// 修复6: mergeKopad循环处理
template <int dataW, int lW, int hshW, int keyLen, int blockSize>
void mergeKopad(hls::stream<ap_uint<blockSize * 8> >& kopadStrm,
                hls::stream<ap_uint<hshW> >& msgHashStrm,
                hls::stream<bool>& eMsgHashStrm,
                hls::stream<ap_uint<dataW> >& mergeKopadStrm,
                hls::stream<ap_uint<lW> >& mergeKopadLenStrm,
                hls::stream<bool>& eMergeKopadLenStrm) {
#pragma HLS INLINE off
    
    while (true) {
        bool end = eMsgHashStrm.read();
        if (end) {
            eMergeKopadLenStrm.write(true);
            break;
        }
        
        eMergeKopadLenStrm.write(false);
        mergeKopadLenStrm.write(ap_uint<lW>(blockSize + hshW / 8));

        ap_uint<blockSize * 8> kopad = kopadStrm.read();
        ap_uint<hshW> msgHash = msgHashStrm.read();

        // 输出kopad
        constexpr int KOPAD_WORDS = (blockSize * 8 + dataW - 1) / dataW;
        for (int i = 0; i < KOPAD_WORDS; i++) {
#pragma HLS PIPELINE II=1
            mergeKopadStrm.write(kopad.range(blockSize * 8 - 1, blockSize * 8 - dataW));
            kopad <<= dataW;
        }

        // 输出hash - 注意字节序
        for (int i = 0; i < ((hshW + dataW - 1) / dataW); i++) {
#pragma HLS PIPELINE II=1
            mergeKopadStrm.write(msgHash.range(dataW - 1, 0));
            msgHash >>= dataW;
        }
    }
}

// resHash保持不变
template <int dataW, int lW, int hshW, int keyLen, int blockSize, template <int iW, int ilW, int oW> class F>
void resHash(hls::stream<ap_uint<blockSize * 8> >& kopadStrm,
             hls::stream<ap_uint<hshW> >& msgHashStrm,
             hls::stream<bool>& eMsgHashStrm,
             hls::stream<ap_uint<hshW> >& hshStrm,
             hls::stream<bool>& eHshStrm) {
#pragma HLS INLINE off
#pragma HLS dataflow

    hls::stream<ap_uint<dataW> > mergeKopadStrm("mergeKopadStrm");
#pragma HLS STREAM variable=mergeKopadStrm depth=16
    hls::stream<ap_uint<lW> > mergeKopadLenStrm("mergeKopadLenStrm");
#pragma HLS STREAM variable=mergeKopadLenStrm depth=2
    hls::stream<bool> eMergeKopadLenStrm("eMergeKopadLenStrm");
#pragma HLS STREAM variable=eMergeKopadLenStrm depth=2

    mergeKopad<dataW, lW, hshW, keyLen, blockSize>(kopadStrm, msgHashStrm, eMsgHashStrm, 
                                                   mergeKopadStrm, mergeKopadLenStrm, eMergeKopadLenStrm);

    F<dataW, lW, hshW>::hash(mergeKopadStrm, mergeKopadLenStrm, eMergeKopadLenStrm, hshStrm, eHshStrm);
}

// hmacDataflow保持不变
template <int dataW, int lW, int hshW, int keyLen, int blockSize, template <int iW, int ilW, int oW> class F>
void hmacDataflow(hls::stream<ap_uint<dataW> >& keyStrm,
                  hls::stream<ap_uint<dataW> >& msgStrm,
                  hls::stream<ap_uint<lW> >& msgLenStrm,
                  hls::stream<bool>& eLenStrm,
                  hls::stream<ap_uint<hshW> >& hshStrm,
                  hls::stream<bool>& eHshStrm) {
#pragma HLS INLINE off
#pragma HLS dataflow

    hls::stream<bool> eKipadStrm("eKipadStrm");
#pragma HLS STREAM variable=eKipadStrm depth=2
    hls::stream<ap_uint<blockSize * 8> > kipadStrm("kipadStrm");
#pragma HLS STREAM variable=kipadStrm depth=2
    hls::stream<ap_uint<blockSize * 8> > kopadStrm("kopadStrm");
#pragma HLS STREAM variable=kopadStrm depth=2
    hls::stream<ap_uint<blockSize * 8> > kopad2Strm("kopad2Strm");
#pragma HLS STREAM variable=kopad2Strm depth=2
    hls::stream<ap_uint<hshW> > msgHashStrm("msgHashStrm");
#pragma HLS STREAM variable=msgHashStrm depth=2
    hls::stream<bool> eMsgHashStrm("eMsgHashStrm");
#pragma HLS STREAM variable=eMsgHashStrm depth=2

    kpad<dataW, lW, hshW, keyLen, blockSize, F>(keyStrm, eLenStrm, kipadStrm, kopadStrm, eKipadStrm);

    msgHash<dataW, lW, hshW, keyLen, blockSize, F>(kipadStrm, kopadStrm, msgStrm, msgLenStrm, eKipadStrm, 
                                                   kopad2Strm, msgHashStrm, eMsgHashStrm);

    resHash<dataW, lW, hshW, keyLen, blockSize, F>(kopad2Strm, msgHashStrm, eMsgHashStrm, hshStrm, eHshStrm);
}

} // end of namespace internal

/**
 * @brief Compute HMAC - Optimized for minimum latency
 */
template <int dataW, int lW, int hshW, int keyLen, int blockSize, template <int iW, int ilW, int oW> class F>
void hmac(hls::stream<ap_uint<dataW> >& keyStrm,
          hls::stream<ap_uint<dataW> >& msgStrm,
          hls::stream<ap_uint<lW> >& msgLenStrm,
          hls::stream<bool>& eLenStrm,
          hls::stream<ap_uint<hshW> >& hshStrm,
          hls::stream<bool>& eHshStrm) {
#pragma HLS INLINE
    
    internal::hmacDataflow<dataW, lW, hshW, keyLen, blockSize, F>(
        keyStrm, msgStrm, msgLenStrm, eLenStrm, hshStrm, eHshStrm);
}

} // end of namespace security
} // end of namespace xf

#endif // _XF_SECURITY_HMAC_HPP_
