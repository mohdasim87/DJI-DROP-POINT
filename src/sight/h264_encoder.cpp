// sight/h264_encoder.cpp
//
// DJI-H264 constraints met here: Baseline profile, level 3.1, one spatial +
// one temporal layer, single reference frame, CAVLC, no frame skip, single
// slice per frame, CONSTANT_ID so SPS+PPS precede every IDR, uiIntraPeriod
// = fps for one IDR per second.
#include "h264_encoder.h"

#include <cstring>
#include <stdexcept>

#include <codec_api.h>
#include <codec_app_def.h>
#include <codec_def.h>

namespace droppoint::sight {

struct H264Encoder::Impl {
    ISVCEncoder* enc = nullptr;
    H264Config cfg;
    std::uint64_t frames_encoded = 0;

    ~Impl() {
        if (enc) {
            enc->Uninitialize();
            WelsDestroySVCEncoder(enc);
        }
    }
};

H264Encoder::H264Encoder(const H264Config& cfg) : impl_(new Impl) {
    impl_->cfg = cfg;
    if (cfg.width <= 0 || cfg.height <= 0 || (cfg.width % 2) || (cfg.height % 2)) {
        throw std::runtime_error("sight h264: dimensions must be positive and even");
    }
    // DJI-H264: > 640x360 and < 1920x1080.
    if (cfg.width * cfg.height <= 640 * 360 || cfg.width * cfg.height >= 1920 * 1080) {
        throw std::runtime_error("sight h264: resolution outside the DJI-H264 window");
    }
    if (cfg.fps <= 0 || cfg.fps > 30 || cfg.bitrate_kbps <= 0) {
        throw std::runtime_error("sight h264: bad fps or bitrate");
    }

    if (WelsCreateSVCEncoder(&impl_->enc) != 0 || impl_->enc == nullptr) {
        delete impl_;
        impl_ = nullptr;
        throw std::runtime_error("sight h264: WelsCreateSVCEncoder failed");
    }

    SEncParamExt p;
    std::memset(&p, 0, sizeof(p));
    impl_->enc->GetDefaultParams(&p);
    p.iUsageType = CAMERA_VIDEO_REAL_TIME;
    p.iPicWidth = cfg.width;
    p.iPicHeight = cfg.height;
    p.fMaxFrameRate = static_cast<float>(cfg.fps);
    p.iTargetBitrate = cfg.bitrate_kbps * 1000;
    p.iMaxBitrate = cfg.bitrate_kbps * 2000;
    p.iRCMode = RC_BITRATE_MODE;
    p.bEnableFrameSkip = false;
    p.uiIntraPeriod = static_cast<unsigned int>(cfg.fps);
    p.iNumRefFrame = 1;
    p.iTemporalLayerNum = 1;
    p.iSpatialLayerNum = 1;
    p.bEnableLongTermReference = false;
    p.iLTRRefNum = 0;
    p.iEntropyCodingModeFlag = 0;  // CAVLC
    p.eSpsPpsIdStrategy = CONSTANT_ID;
    p.bPrefixNalAddingCtrl = false;
    p.bEnableSSEI = false;
    p.iMultipleThreadIdc = 1;
    p.bSimulcastAVC = false;
    p.iPaddingFlag = 0;
    p.bEnableDenoise = false;
    p.bEnableBackgroundDetection = false;
    p.bEnableAdaptiveQuant = false;
    p.bEnableSceneChangeDetect = false;
    p.bIsLosslessLink = false;

    SSpatialLayerConfig& L = p.sSpatialLayers[0];
    L.iVideoWidth = cfg.width;
    L.iVideoHeight = cfg.height;
    L.fFrameRate = static_cast<float>(cfg.fps);
    L.iSpatialBitrate = p.iTargetBitrate;
    L.iMaxSpatialBitrate = p.iMaxBitrate;
    L.uiProfileIdc = PRO_BASELINE;
    L.uiLevelIdc = LEVEL_3_1;  // covers 1280x720@30 easily
    L.iDLayerQp = 0;
    L.sSliceArgument.uiSliceMode = SM_SINGLE_SLICE;
    L.sSliceArgument.uiSliceNum = 1;
    L.sSliceArgument.uiSliceSizeConstraint = 0;

    if (impl_->enc->InitializeExt(&p) != cmResultSuccess) {
        delete impl_;
        impl_ = nullptr;
        throw std::runtime_error("sight h264: InitializeExt failed");
    }
    int format = videoFormatI420;
    impl_->enc->SetOption(ENCODER_OPTION_DATAFORMAT, &format);
}

H264Encoder::~H264Encoder() { delete impl_; }

void H264Encoder::ForceIdr() {
    if (impl_ && impl_->enc) impl_->enc->ForceIntraFrame(true);
}

std::vector<std::uint8_t> H264Encoder::Encode(const Frame& frame, bool* is_idr) {
    if (frame.width != impl_->cfg.width || frame.height != impl_->cfg.height ||
        frame.y.size() != static_cast<std::size_t>(frame.width) * frame.height) {
        throw std::runtime_error("sight h264: frame size mismatch");
    }

    SSourcePicture src;
    std::memset(&src, 0, sizeof(src));
    src.iColorFormat = videoFormatI420;
    src.iPicWidth = frame.width;
    src.iPicHeight = frame.height;
    src.iStride[0] = frame.width;
    src.iStride[1] = frame.width / 2;
    src.iStride[2] = frame.width / 2;
    src.pData[0] = const_cast<unsigned char*>(frame.y.data());
    src.pData[1] = const_cast<unsigned char*>(frame.u.data());
    src.pData[2] = const_cast<unsigned char*>(frame.v.data());
    // Milliseconds. Rate control starves without real frame timing.
    src.uiTimeStamp = impl_->frames_encoded * 1000 /
                      static_cast<std::uint64_t>(impl_->cfg.fps);

    for (int attempt = 0; attempt < 2; ++attempt) {
        SFrameBSInfo fbi;
        std::memset(&fbi, 0, sizeof(fbi));
        if (impl_->enc->EncodeFrame(&src, &fbi) != cmResultSuccess) {
            throw std::runtime_error("sight h264: EncodeFrame failed");
        }
        if (fbi.eFrameType == videoFrameTypeSkip) {
            // Never return an empty access unit: force an IDR and retry once.
            impl_->enc->ForceIntraFrame(true);
            continue;
        }
        // Concatenate every NAL in every layer into the access unit.
        std::vector<std::uint8_t> out;
        for (int layer = 0; layer < fbi.iLayerNum; ++layer) {
            const SLayerBSInfo& li = fbi.sLayerInfo[layer];
            const int* lens = li.pNalLengthInByte;
            for (int n = 0, off = 0; n < li.iNalCount; ++n) {
                const int len = lens ? lens[n] : (fbi.iFrameSizeInBytes - off);
                out.insert(out.end(), li.pBsBuf + off, li.pBsBuf + off + len);
                off += len;
            }
        }
        if (out.empty()) {
            impl_->enc->ForceIntraFrame(true);
            continue;
        }
        if (is_idr) *is_idr = fbi.eFrameType == videoFrameTypeIDR;
        ++impl_->frames_encoded;
        return out;
    }
    throw std::runtime_error("sight h264: encoder kept skipping frames");
}

}  // namespace droppoint::sight
