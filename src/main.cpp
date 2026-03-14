#include <iostream>
#include <csignal>
#include <atomic>
#include "network/stream_receiver.h"
#include "video/video_decoder.h"
#include "video/frame_buffer.h"
#include "virtual_camera/virtual_camera_base.h"

namespace {
    std::atomic<bool> g_running(true);
    
    void signalHandler(int signal) {
        if (signal == SIGINT || signal == SIGTERM) {
            std::cout << "\n正在停止..." << std::endl;
            g_running.store(false);
        }
    }
}

int main(int argc, char* argv[]) {
    std::cout << "========================================" << std::endl;
    std::cout << "    Phone Camera Bridge v1.0.0" << std::endl;
    std::cout << "    手机摄像头桥接工具" << std::endl;
    std::cout << "========================================" << std::endl;
    
    uint16_t port = 8888;
    if (argc > 1) {
        port = static_cast<uint16_t>(std::stoi(argv[1]));
    }
    
    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);
    
    auto frame_buffer = std::make_shared<video::FrameBuffer>(5);
    
    network::StreamReceiver receiver(port);
    video::VideoDecoder decoder;
    
    if (!decoder.initialize("h264")) {
        std::cerr << "警告: 无法初始化 H.264 解码器" << std::endl;
        std::cerr << "请确保已安装 FFmpeg 开发库" << std::endl;
    }
    
    auto virtual_cam = virtual_camera::createVirtualCamera();
    if (virtual_cam) {
        virtual_cam->setFrameBuffer(frame_buffer);
        if (!virtual_cam->initialize()) {
            std::cerr << "警告: 无法初始化虚拟摄像头: " 
                      << virtual_cam->getLastError() << std::endl;
        } else {
            std::cout << "虚拟摄像头已初始化" << std::endl;
            if (!virtual_cam->start()) {
                std::cerr << "警告: 无法启动虚拟摄像头" << std::endl;
            } else {
                std::cout << "虚拟摄像头已启动，可在其他应用中选择 'Phone Camera Bridge'" << std::endl;
            }
        }
    } else {
        std::cout << "提示: 虚拟摄像头未初始化，将以预览模式运行" << std::endl;
        std::cout << "如需虚拟摄像头功能，请确保已正确编译 DirectShow Filter" << std::endl;
    }
    
    receiver.setFrameCallback([&decoder, &frame_buffer, &virtual_cam](const network::VideoFrame& frame) {
        std::cout << "接收帧: " << frame.width << "x" << frame.height 
                  << ", 大小: " << frame.data.size() << " bytes" << std::endl;
        
        if (decoder.isInitialized() && decoder.decode(frame)) {
            auto decoded = decoder.getDecodedFrame();
            if (decoded.isValid()) {
                frame_buffer->push(decoded);
                
                if (virtual_cam && virtual_cam->isRunning()) {
                    virtual_cam->pushFrame(decoded);
                }
            }
        }
    });
    
    if (!receiver.start()) {
        std::cerr << "错误: 无法启动网络接收器" << std::endl;
        return 1;
    }
    
    std::cout << "\n服务已启动，等待连接..." << std::endl;
    std::cout << "请确保移动设备与本电脑在同一网络，并连接到端口 " << port << std::endl;
    std::cout << "按 Ctrl+C 停止程序\n" << std::endl;
    
    while (g_running.load()) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        
        auto stats = receiver.getStatistics();
        if (stats.total_frames > 0) {
            std::cout << "\r已接收: " << stats.total_frames << " 帧, "
                      << stats.total_bytes / 1024 / 1024 << " MB, "
                      << "丢弃: " << stats.dropped_frames << " 帧   " << std::flush;
        }
    }
    
    std::cout << "\n正在关闭服务..." << std::endl;
    receiver.stop();
    
    if (virtual_cam) {
        virtual_cam->stop();
    }
    
    std::cout << "服务已停止" << std::endl;
    return 0;
}
