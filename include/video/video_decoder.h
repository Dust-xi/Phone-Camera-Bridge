#ifndef VIDEO_VIDEO_DECODER_H
#define VIDEO_VIDEO_DECODER_H

#ifdef FFMPEG_AVAILABLE
extern "C" {
    #include <libavcodec/avcodec.h>
    #include <libavformat/avformat.h>
    #include <libavutil/imgutils.h>
    #include <libswscale/swscale.h>
}
#endif

#include <cstdint>
#include <vector>
#include <memory>
#include <functional>
#include "network/stream_receiver.h"

namespace video {

/**
 * @brief 解码后的视频帧结构
 * 
 * 存储解码后的原始像素数据
 */
struct DecodedFrame {
    std::vector<uint8_t> data;
    uint32_t width;
    uint32_t height;
    uint32_t stride;
    uint64_t timestamp;
    int format; // 像素格式
    
    DecodedFrame() : width(0), height(0), stride(0), timestamp(0), format(0) {}
    
    bool isValid() const { return !data.empty() && width > 0 && height > 0; }
};

/**
 * @brief 视频解码器类
 * 
 * 使用 FFmpeg 解码 H.264/H.265 等格式的视频流
 */
class VideoDecoder {
public:
    using DecodedCallback = std::function<void(const DecodedFrame&)>;
    
    /**
     * @brief 构造函数
     */
    VideoDecoder();
    
    /**
     * @brief 析构函数
     */
    ~VideoDecoder();
    
    /**
     * @brief 初始化解码器
     * @param codec_name 编码器名称（如 "h264", "hevc"）
     * @return 成功返回 true
     */
    bool initialize(const char* codec_name = "h264");
    
    /**
     * @brief 解码视频帧
     * @param frame 原始视频帧数据
     * @return 解码成功返回 true
     */
    bool decode(const network::VideoFrame& frame);
    
    /**
     * @brief 设置解码完成回调
     * @param callback 解码完成时调用的回调函数
     */
    void setDecodedCallback(DecodedCallback callback);
    
    /**
     * @brief 获取解码后的帧
     * @return 解码后的帧数据
     */
    DecodedFrame getDecodedFrame();
    
    /**
     * @brief 获取视频宽度
     */
    uint32_t getWidth() const { return width_; }
    
    /**
     * @brief 获取视频高度
     */
    uint32_t getHeight() const { return height_; }
    
    /**
     * @brief 检查是否已初始化
     */
    bool isInitialized() const { return initialized_; }

private:
    bool initFFmpegDecoder(const char* codec_name);
    void cleanupFFmpeg();
    bool decodeFrame(const uint8_t* data, size_t size, uint64_t timestamp);

#ifdef FFMPEG_AVAILABLE
    AVCodecContext* codec_context_;
    AVFrame* av_frame_;
    AVPacket* av_packet_;
    SwsContext* sws_context_;
#endif
    
    DecodedCallback decoded_callback_;
    DecodedFrame last_frame_;
    
    uint32_t width_;
    uint32_t height_;
    bool initialized_;
    std::string codec_name_;
};

} // namespace video

#endif // VIDEO_VIDEO_DECODER_H
