#include "video/video_decoder.h"
#include <cstring>

namespace video {

VideoDecoder::VideoDecoder()
    : width_(0)
    , height_(0)
    , initialized_(false)
{
#ifdef FFMPEG_AVAILABLE
    codec_context_ = nullptr;
    av_frame_ = nullptr;
    av_packet_ = nullptr;
    sws_context_ = nullptr;
#endif
}

VideoDecoder::~VideoDecoder() {
    cleanupFFmpeg();
}

bool VideoDecoder::initialize(const char* codec_name) {
#ifdef FFMPEG_AVAILABLE
    return initFFmpegDecoder(codec_name);
#else
    (void)codec_name;
    return false;
#endif
}

#ifdef FFMPEG_AVAILABLE
bool VideoDecoder::initFFmpegDecoder(const char* codec_name) {
    const AVCodec* codec = avcodec_find_decoder_by_name(codec_name);
    if (!codec) {
        codec = avcodec_find_decoder(AV_CODEC_ID_H264);
        if (!codec) {
            return false;
        }
    }
    
    codec_context_ = avcodec_alloc_context3(codec);
    if (!codec_context_) {
        return false;
    }
    
    codec_context_->flags |= AV_CODEC_FLAG_LOW_DELAY;
    codec_context_->flags2 |= AV_CODEC_FLAG2_FAST;
    
    if (avcodec_open2(codec_context_, codec, nullptr) < 0) {
        avcodec_free_context(&codec_context_);
        return false;
    }
    
    av_frame_ = av_frame_alloc();
    av_packet_ = av_packet_alloc();
    
    if (!av_frame_ || !av_packet_) {
        cleanupFFmpeg();
        return false;
    }
    
    codec_name_ = codec_name;
    initialized_ = true;
    return true;
}

void VideoDecoder::cleanupFFmpeg() {
    if (sws_context_) {
        sws_freeContext(sws_context_);
        sws_context_ = nullptr;
    }
    
    if (av_packet_) {
        av_packet_free(&av_packet_);
        av_packet_ = nullptr;
    }
    
    if (av_frame_) {
        av_frame_free(&av_frame_);
        av_frame_ = nullptr;
    }
    
    if (codec_context_) {
        avcodec_free_context(&codec_context_);
        codec_context_ = nullptr;
    }
    
    initialized_ = false;
}

bool VideoDecoder::decodeFrame(const uint8_t* data, size_t size, uint64_t timestamp) {
    if (!initialized_ || !data || size == 0) {
        return false;
    }
    
    av_packet_->data = const_cast<uint8_t*>(data);
    av_packet_->size = static_cast<int>(size);
    av_packet_->pts = timestamp;
    
    int ret = avcodec_send_packet(codec_context_, av_packet_);
    if (ret < 0) {
        return false;
    }
    
    ret = avcodec_receive_frame(codec_context_, av_frame_);
    if (ret == 0) {
        width_ = av_frame_->width;
        height_ = av_frame_->height;
        
        if (!sws_context_ || 
            last_frame_.width != width_ || 
            last_frame_.height != height_) {
            
            if (sws_context_) {
                sws_freeContext(sws_context_);
            }
            
            sws_context_ = sws_getContext(
                width_, height_, static_cast<AVPixelFormat>(av_frame_->format),
                width_, height_, AV_PIX_FMT_RGB24,
                SWS_BILINEAR, nullptr, nullptr, nullptr
            );
        }
        
        last_frame_.width = width_;
        last_frame_.height = height_;
        last_frame_.stride = width_ * 3;
        last_frame_.timestamp = timestamp;
        last_frame_.format = AV_PIX_FMT_RGB24;
        last_frame_.data.resize(height_ * last_frame_.stride);
        
        uint8_t* dst_data[1] = { last_frame_.data.data() };
        int dst_linesize[1] = { static_cast<int>(last_frame_.stride) };
        
        sws_scale(sws_context_, 
                  av_frame_->data, av_frame_->linesize, 0, height_,
                  dst_data, dst_linesize);
        
        if (decoded_callback_) {
            decoded_callback_(last_frame_);
        }
        
        return true;
    }
    
    return false;
}
#endif

bool VideoDecoder::decode(const network::VideoFrame& frame) {
#ifdef FFMPEG_AVAILABLE
    return decodeFrame(frame.data.data(), frame.data.size(), frame.timestamp);
#else
    (void)frame;
    return false;
#endif
}

void VideoDecoder::setDecodedCallback(DecodedCallback callback) {
    decoded_callback_ = std::move(callback);
}

DecodedFrame VideoDecoder::getDecodedFrame() {
    return last_frame_;
}

} // namespace video
