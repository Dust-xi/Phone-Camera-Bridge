#ifndef VIRTUAL_CAMERA_VIRTUAL_CAMERA_BASE_H
#define VIRTUAL_CAMERA_VIRTUAL_CAMERA_BASE_H

#include <cstdint>
#include <string>
#include <memory>
#include "video/frame_buffer.h"

namespace virtual_camera {

/**
 * @brief 虚拟摄像头配置结构
 */
struct VirtualCameraConfig {
    uint32_t width;
    uint32_t height;
    uint32_t fps;
    std::string device_name;
    std::string friendly_name;
    
    VirtualCameraConfig()
        : width(1280)
        , height(720)
        , fps(30)
        , device_name("PhoneCameraBridge")
        , friendly_name("Phone Camera Bridge")
    {}
};

/**
 * @brief 虚拟摄像头基类
 * 
 * 定义了虚拟摄像头设备的通用接口
 * 平台特定实现继承此类
 */
class VirtualCameraBase {
public:
    /**
     * @brief 构造函数
     * @param config 虚拟摄像头配置
     */
    explicit VirtualCameraBase(const VirtualCameraConfig& config = VirtualCameraConfig());
    
    /**
     * @brief 析构函数
     */
    virtual ~VirtualCameraBase();
    
    /**
     * @brief 初始化虚拟摄像头
     * @return 成功返回 true
     */
    virtual bool initialize() = 0;
    
    /**
     * @brief 启动虚拟摄像头
     * @return 成功返回 true
     */
    virtual bool start() = 0;
    
    /**
     * @brief 停止虚拟摄像头
     */
    virtual void stop() = 0;
    
    /**
     * @brief 推送视频帧到虚拟摄像头
     * @param frame 解码后的视频帧
     * @return 成功返回 true
     */
    virtual bool pushFrame(const video::DecodedFrame& frame) = 0;
    
    /**
     * @brief 检查是否正在运行
     */
    virtual bool isRunning() const = 0;
    
    /**
     * @brief 获取配置
     */
    const VirtualCameraConfig& getConfig() const { return config_; }
    
    /**
     * @brief 设置帧缓冲区
     */
    void setFrameBuffer(std::shared_ptr<video::FrameBuffer> buffer) {
        frame_buffer_ = buffer;
    }
    
    /**
     * @brief 获取设备路径
     */
    virtual std::string getDevicePath() const { return ""; }
    
    /**
     * @brief 获取错误信息
     */
    std::string getLastError() const { return last_error_; }

protected:
    void setLastError(const std::string& error) { last_error_ = error; }
    
    VirtualCameraConfig config_;
    std::shared_ptr<video::FrameBuffer> frame_buffer_;
    std::string last_error_;
};

/**
 * @brief 创建虚拟摄像头实例
 * 
 * 根据当前平台创建对应的虚拟摄像头实现
 * Windows: DirectShow 虚拟摄像头
 * Linux: v4l2loopback
 * macOS: OBS Virtual Camera 或类似方案
 * 
 * @param config 虚拟摄像头配置
 * @return 虚拟摄像头实例指针
 */
std::unique_ptr<VirtualCameraBase> createVirtualCamera(
    const VirtualCameraConfig& config = VirtualCameraConfig()
);

} // namespace virtual_camera

#endif // VIRTUAL_CAMERA_VIRTUAL_CAMERA_BASE_H
