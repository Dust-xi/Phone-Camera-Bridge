#include "network/stream_receiver.h"
#include <iostream>
#include <chrono>

namespace network {

StreamReceiver::StreamReceiver(uint16_t port)
    : port_(port)
    , server_socket_(INVALID_SOCKET_VALUE)
    , client_socket_(INVALID_SOCKET_VALUE)
    , running_(false)
    , connected_(false)
{
    memset(&stats_, 0, sizeof(stats_));
}

StreamReceiver::~StreamReceiver() {
    stop();
}

bool StreamReceiver::initSocket() {
#ifdef _WIN32
    WSADATA wsa_data;
    if (WSAStartup(MAKEWORD(2, 2), &wsa_data) != 0) {
        return false;
    }
#endif

    server_socket_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (server_socket_ == INVALID_SOCKET_VALUE) {
        return false;
    }

    int reuse = 1;
    setsockopt(server_socket_, SOL_SOCKET, SO_REUSEADDR, 
               reinterpret_cast<const char*>(&reuse), sizeof(reuse));

    sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(port_);

    if (bind(server_socket_, reinterpret_cast<sockaddr*>(&server_addr), 
             sizeof(server_addr)) == SOCKET_ERROR) {
        CLOSE_SOCKET(server_socket_);
        server_socket_ = INVALID_SOCKET_VALUE;
        return false;
    }

    if (listen(server_socket_, 1) == SOCKET_ERROR) {
        CLOSE_SOCKET(server_socket_);
        server_socket_ = INVALID_SOCKET_VALUE;
        return false;
    }

    return true;
}

void StreamReceiver::cleanupSocket() {
    if (client_socket_ != INVALID_SOCKET_VALUE) {
        CLOSE_SOCKET(client_socket_);
        client_socket_ = INVALID_SOCKET_VALUE;
    }
    if (server_socket_ != INVALID_SOCKET_VALUE) {
        CLOSE_SOCKET(server_socket_);
        server_socket_ = INVALID_SOCKET_VALUE;
    }
#ifdef _WIN32
    WSACleanup();
#endif
}

bool StreamReceiver::start() {
    if (running_.load()) {
        return true;
    }

    if (!initSocket()) {
        return false;
    }

    running_.store(true);
    receive_thread_ = std::thread(&StreamReceiver::receiveThread, this);
    process_thread_ = std::thread(&StreamReceiver::processThread, this);

    return true;
}

void StreamReceiver::stop() {
    if (!running_.load()) {
        return;
    }

    running_.store(false);
    queue_cv_.notify_all();

    if (receive_thread_.joinable()) {
        receive_thread_.join();
    }
    if (process_thread_.joinable()) {
        process_thread_.join();
    }

    cleanupSocket();
    connected_.store(false);
}

void StreamReceiver::setFrameCallback(FrameCallback callback) {
    frame_callback_ = std::move(callback);
}

void StreamReceiver::receiveThread() {
    std::cout << "等待移动设备连接... (端口: " << port_ << ")" << std::endl;

    while (running_.load()) {
        fd_set read_fds;
        FD_ZERO(&read_fds);
        FD_SET(server_socket_, &read_fds);

        timeval timeout;
        timeout.tv_sec = 1;
        timeout.tv_usec = 0;

        int select_result = select(static_cast<int>(server_socket_) + 1, 
                                   &read_fds, nullptr, nullptr, &timeout);
        
        if (select_result > 0 && FD_ISSET(server_socket_, &read_fds)) {
            sockaddr_in client_addr;
            int addr_len = sizeof(client_addr);
            client_socket_ = accept(server_socket_, 
                                    reinterpret_cast<sockaddr*>(&client_addr), 
                                    &addr_len);
            
            if (client_socket_ != INVALID_SOCKET_VALUE) {
                connected_.store(true);
                char client_ip[INET_ADDRSTRLEN];
                inet_ntop(AF_INET, &client_addr.sin_addr, client_ip, sizeof(client_ip));
                std::cout << "设备已连接: " << client_ip << std::endl;
                
                std::vector<uint8_t> buffer;
                while (running_.load() && connected_.load()) {
                    if (receivePacket(buffer)) {
                        std::lock_guard<std::mutex> lock(queue_mutex_);
                        if (frame_queue_.size() < 10) {
                            PacketHeader header;
                            if (parsePacketHeader(buffer.data(), header)) {
                                VideoFrame frame;
                                frame.timestamp = header.timestamp;
                                frame.width = header.width;
                                frame.height = header.height;
                                frame.frame_type = header.frame_type;
                                
                                size_t payload_offset = sizeof(PacketHeader);
                                frame.data.assign(buffer.begin() + payload_offset, 
                                                  buffer.begin() + payload_offset + header.payload_size);
                                
                                frame_queue_.push(std::move(frame));
                                queue_cv_.notify_one();
                                
                                std::lock_guard<std::mutex> stats_lock(stats_mutex_);
                                stats_.total_frames++;
                                stats_.total_bytes += buffer.size();
                            }
                        } else {
                            std::lock_guard<std::mutex> stats_lock(stats_mutex_);
                            stats_.dropped_frames++;
                        }
                    } else {
                        connected_.store(false);
                        std::cout << "设备已断开连接" << std::endl;
                        break;
                    }
                }
            }
        }
    }
}

void StreamReceiver::processThread() {
    while (running_.load()) {
        VideoFrame frame;
        {
            std::unique_lock<std::mutex> lock(queue_mutex_);
            queue_cv_.wait_for(lock, std::chrono::milliseconds(100), 
                              [this] { return !frame_queue_.empty() || !running_.load(); });
            
            if (!running_.load()) {
                break;
            }
            
            if (frame_queue_.empty()) {
                continue;
            }
            
            frame = std::move(frame_queue_.front());
            frame_queue_.pop();
        }
        
        if (frame_callback_ && !frame.data.empty()) {
            frame_callback_(frame);
        }
    }
}

bool StreamReceiver::receivePacket(std::vector<uint8_t>& buffer) {
    PacketHeader header;
    int received = recv(client_socket_, reinterpret_cast<char*>(&header), 
                        sizeof(PacketHeader), MSG_WAITALL);
    
    if (received != sizeof(PacketHeader)) {
        return false;
    }
    
    if (header.magic != PACKET_MAGIC) {
        return false;
    }
    
    buffer.resize(sizeof(PacketHeader) + header.payload_size);
    memcpy(buffer.data(), &header, sizeof(PacketHeader));
    
    if (header.payload_size > 0) {
        received = recv(client_socket_, 
                        reinterpret_cast<char*>(buffer.data() + sizeof(PacketHeader)),
                        header.payload_size, MSG_WAITALL);
        
        if (received != static_cast<int>(header.payload_size)) {
            return false;
        }
    }
    
    return true;
}

bool StreamReceiver::parsePacketHeader(const uint8_t* data, PacketHeader& header) {
    if (!data) {
        return false;
    }
    
    memcpy(&header, data, sizeof(PacketHeader));
    return header.magic == PACKET_MAGIC && header.version == PROTOCOL_VERSION;
}

StreamReceiver::Statistics StreamReceiver::getStatistics() const {
    std::lock_guard<std::mutex> lock(stats_mutex_);
    return stats_;
}

} // namespace network
