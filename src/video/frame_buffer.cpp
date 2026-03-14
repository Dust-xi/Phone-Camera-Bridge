#include "video/frame_buffer.h"

namespace video {

FrameBuffer::FrameBuffer(size_t max_size)
    : max_size_(max_size)
    , running_(true)
{
    memset(&stats_, 0, sizeof(stats_));
}

bool FrameBuffer::push(const DecodedFrame& frame) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (buffer_.size() >= max_size_) {
        buffer_.pop();
        stats_.total_dropped++;
    }
    
    buffer_.push(frame);
    stats_.total_pushed++;
    stats_.current_size = buffer_.size();
    cv_.notify_one();
    
    return true;
}

bool FrameBuffer::pop(DecodedFrame& frame) {
    std::unique_lock<std::mutex> lock(mutex_);
    
    cv_.wait(lock, [this] { return !buffer_.empty() || !running_; });
    
    if (buffer_.empty()) {
        return false;
    }
    
    frame = std::move(buffer_.front());
    buffer_.pop();
    stats_.total_popped++;
    stats_.current_size = buffer_.size();
    
    return true;
}

bool FrameBuffer::tryPop(DecodedFrame& frame) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (buffer_.empty()) {
        return false;
    }
    
    frame = std::move(buffer_.front());
    buffer_.pop();
    stats_.total_popped++;
    stats_.current_size = buffer_.size();
    
    return true;
}

bool FrameBuffer::waitForFrame(DecodedFrame& frame, uint32_t timeout_ms) {
    std::unique_lock<std::mutex> lock(mutex_);
    
    if (timeout_ms == 0) {
        cv_.wait(lock, [this] { return !buffer_.empty() || !running_; });
    } else {
        if (!cv_.wait_for(lock, std::chrono::milliseconds(timeout_ms),
                         [this] { return !buffer_.empty() || !running_; })) {
            return false;
        }
    }
    
    if (buffer_.empty()) {
        return false;
    }
    
    frame = std::move(buffer_.front());
    buffer_.pop();
    stats_.total_popped++;
    stats_.current_size = buffer_.size();
    
    return true;
}

void FrameBuffer::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    while (!buffer_.empty()) {
        buffer_.pop();
    }
    stats_.current_size = 0;
}

size_t FrameBuffer::size() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return buffer_.size();
}

bool FrameBuffer::empty() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return buffer_.empty();
}

bool FrameBuffer::full() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return buffer_.size() >= max_size_;
}

void FrameBuffer::setMaxSize(size_t max_size) {
    std::lock_guard<std::mutex> lock(mutex_);
    max_size_ = max_size;
}

FrameBuffer::Statistics FrameBuffer::getStatistics() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return stats_;
}

} // namespace video
