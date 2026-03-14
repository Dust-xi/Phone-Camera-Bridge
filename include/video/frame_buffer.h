#ifndef VIDEO_FRAME_BUFFER_H
#define VIDEO_FRAME_BUFFER_H

#include <cstdint>
#include <vector>
#include <mutex>
#include <condition_variable>
#include <queue>
#include <atomic>
#include "video_decoder.h"

namespace video {

/**
 * @brief 线程安全的帧缓冲区类
 * 
 * 用于在接收线程和渲染线程之间传递视频帧
 * 支持多消费者模式
 */
class FrameBuffer {
public:
    /**
     * @brief 构造函数
     * @param max_size 最大缓冲帧数
     */
    explicit FrameBuffer(size_t max_size = 3);
    
    /**
     * @brief 析构函数
     */
    ~FrameBuffer() = default;
    
    /**
     * @brief 推入新帧
     * @param frame 解码后的视频帧
     * @return 成功返回 true，缓冲区满返回 false
     */
    bool push(const DecodedFrame& frame);
    
    /**
     * @brief 获取最新帧
     * @param frame 输出帧数据
     * @return 成功返回 true，缓冲区空返回 false
     */
    bool pop(DecodedFrame& frame);
    
    /**
     * @brief 获取最新帧（非阻塞）
     * @param frame 输出帧数据
     * @return 成功返回 true，缓冲区空返回 false
     */
    bool tryPop(DecodedFrame& frame);
    
    /**
     * @brief 等待新帧
     * @param frame 输出帧数据
     * @param timeout_ms 超时时间（毫秒），0 表示无限等待
     * @return 成功返回 true，超时返回 false
     */
    bool waitForFrame(DecodedFrame& frame, uint32_t timeout_ms = 0);
    
    /**
     * @brief 清空缓冲区
     */
    void clear();
    
    /**
     * @brief 获取当前缓冲帧数
     */
    size_t size() const;
    
    /**
     * @brief 检查缓冲区是否为空
     */
    bool empty() const;
    
    /**
     * @brief 检查缓冲区是否已满
     */
    bool full() const;
    
    /**
     * @brief 设置最大缓冲大小
     */
    void setMaxSize(size_t max_size);
    
    /**
     * @brief 获取统计信息
     */
    struct Statistics {
        uint64_t total_pushed;
        uint64_t total_popped;
        uint64_t total_dropped;
        size_t current_size;
    };
    
    Statistics getStatistics() const;

private:
    std::queue<DecodedFrame> buffer_;
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    
    size_t max_size_;
    std::atomic<bool> running_;
    
    Statistics stats_;
};

} // namespace video

#endif // VIDEO_FRAME_BUFFER_H
