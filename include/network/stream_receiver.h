#ifndef NETWORK_STREAM_RECEIVER_H
#define NETWORK_STREAM_RECEIVER_H

#ifdef _WIN32
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #pragma comment(lib, "ws2_32.lib")
    typedef SOCKET socket_t;
    #define INVALID_SOCKET_VALUE INVALID_SOCKET
    #define CLOSE_SOCKET closesocket
#else
    #include <sys/socket.h>
    #include <netinet/in.h>
    #include <arpa/inet.h>
    #include <unistd.h>
    typedef int socket_t;
    #define INVALID_SOCKET_VALUE -1
    #define CLOSE_SOCKET close
#endif

#include <cstdint>
#include <vector>
#include <functional>
#include <thread>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <queue>
#include <cstring>

namespace network {

/**
 * @brief 视频帧数据结构
 * 
 * 存储从网络接收的原始视频帧数据
 */
struct VideoFrame {
    std::vector<uint8_t> data;
    uint64_t timestamp;
    uint32_t width;
    uint32_t height;
    uint32_t frame_type;
    
    VideoFrame() : timestamp(0), width(0), height(0), frame_type(0) {}
    
    VideoFrame(const uint8_t* frame_data, size_t size, uint64_t ts)
        : timestamp(ts), width(0), height(0), frame_type(0) {
        if (frame_data && size > 0) {
            data.assign(frame_data, frame_data + size);
        }
    }
};

/**
 * @brief 网络数据包头部结构
 * 
 * 定义了视频流传输协议的数据包格式
 */
#pragma pack(push, 1)
struct PacketHeader {
    uint32_t magic;           // 魔数，用于识别数据包
    uint32_t version;         // 协议版本
    uint32_t payload_size;    // 负载数据大小
    uint32_t frame_type;      // 帧类型（I帧/P帧等）
    uint64_t timestamp;       // 时间戳
    uint32_t width;           // 视频宽度
    uint32_t height;          // 视频高度
    uint32_t reserved;        // 保留字段
};
#pragma pack(pop)

constexpr uint32_t PACKET_MAGIC = 0x50484341; // "PHCA" - Phone Camera
constexpr uint32_t PROTOCOL_VERSION = 1;

/**
 * @brief 视频流接收器类
 * 
 * 负责从网络接收移动设备传输的视频流数据
 * 支持 TCP 和 UDP 两种传输模式
 */
class StreamReceiver {
public:
    using FrameCallback = std::function<void(const VideoFrame&)>;

    /**
     * @brief 构造函数
     * @param port 监听端口号
     */
    explicit StreamReceiver(uint16_t port);
    
    /**
     * @brief 析构函数
     */
    ~StreamReceiver();
    
    /**
     * @brief 启动接收器
     * @return 成功返回 true，失败返回 false
     */
    bool start();
    
    /**
     * @brief 停止接收器
     */
    void stop();
    
    /**
     * @brief 设置帧回调函数
     * @param callback 接收到新帧时调用的回调函数
     */
    void setFrameCallback(FrameCallback callback);
    
    /**
     * @brief 检查是否正在运行
     * @return 运行中返回 true
     */
    bool isRunning() const { return running_.load(); }
    
    /**
     * @brief 获取统计信息
     */
    struct Statistics {
        uint64_t total_frames;
        uint64_t total_bytes;
        uint64_t dropped_frames;
        uint32_t current_bitrate;
    };
    
    Statistics getStatistics() const;

private:
    void receiveThread();
    void processThread();
    bool initSocket();
    void cleanupSocket();
    bool receivePacket(std::vector<uint8_t>& buffer);
    bool parsePacketHeader(const uint8_t* data, PacketHeader& header);

    uint16_t port_;
    socket_t server_socket_;
    socket_t client_socket_;
    std::atomic<bool> running_;
    std::atomic<bool> connected_;
    
    std::thread receive_thread_;
    std::thread process_thread_;
    
    FrameCallback frame_callback_;
    
    std::queue<VideoFrame> frame_queue_;
    std::mutex queue_mutex_;
    std::condition_variable queue_cv_;
    
    Statistics stats_;
    mutable std::mutex stats_mutex_;
};

} // namespace network

#endif // NETWORK_STREAM_RECEIVER_H
