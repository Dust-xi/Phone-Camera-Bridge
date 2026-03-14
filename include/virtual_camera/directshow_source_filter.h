#ifndef VIRTUAL_CAMERA_DIRECTSHOW_SOURCE_FILTER_H
#define VIRTUAL_CAMERA_DIRECTSHOW_SOURCE_FILTER_H

#ifdef _WIN32

#include <windows.h>
#include <dshow.h>
#include <dvdmedia.h>
#include <strmif.h>
#include <amvideo.h>
#include <control.h>
#include <uuids.h>

#include <cstdint>
#include <vector>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <atomic>
#include <queue>
#include <chrono>
#include "video/frame_buffer.h"

namespace virtual_camera {

// {A1B2C3D4-E5F6-7890-ABCD-EF1234567890}
static const CLSID CLSID_PhoneCameraSourceFilter = 
{ 0xa1b2c3d4, 0xe5f6, 0x7890, { 0xab, 0xcd, 0xef, 0x12, 0x34, 0x56, 0x78, 0x90 } };

// {B2C3D4E5-F6A7-8901-BCDE-F12345678901}
static const CLSID CLSID_PhoneCameraOutputPin = 
{ 0xb2c3d4e5, 0xf6a7, 0x8901, { 0xbc, 0xde, 0xf1, 0x23, 0x45, 0x67, 0x89, 0x01 } };

/**
 * @brief DirectShow 视频格式配置
 */
struct VideoFormatConfig {
    GUID subtype;
    uint32_t width;
    uint32_t height;
    uint32_t fps;
    uint32_t bit_count;
    
    VideoFormatConfig()
        : subtype(MEDIASUBTYPE_RGB24)
        , width(1280)
        , height(720)
        , fps(30)
        , bit_count(24)
    {}
};

/**
 * @brief 视频帧数据结构
 */
struct VideoFrameData {
    std::vector<uint8_t> data;
    uint32_t width;
    uint32_t height;
    uint64_t timestamp;
    uint32_t stride;
    
    VideoFrameData() : width(0), height(0), timestamp(0), stride(0) {}
    
    bool isValid() const { return !data.empty() && width > 0 && height > 0; }
};

/**
 * @brief DirectShow 输出 Pin 类
 * 
 * 负责向下游 Filter 输出视频帧数据
 */
class CPhoneCameraOutputPin : public CBaseOutputPin {
public:
    /**
     * @brief 构造函数
     */
    CPhoneCameraOutputPin(
        CBaseFilter* pFilter,
        CCritSec* pLock,
        HRESULT* phr,
        LPCWSTR pPinName
    );
    
    /**
     * @brief 析构函数
     */
    virtual ~CPhoneCameraOutputPin();
    
    /**
     * @brief 获取媒体类型
     */
    HRESULT GetMediaType(int iPosition, CMediaType* pMediaType) override;
    
    /**
     * @brief 检查媒体类型
     */
    HRESULT CheckMediaType(const CMediaType* pMediaType) override;
    
    /**
     * @brief 设置媒体类型
     */
    HRESULT SetMediaType(const CMediaType* pMediaType) override;
    
    /**
     * @brief 决定缓冲区大小
     */
    HRESULT DecideBufferSize(
        IMemAllocator* pAlloc,
        ALLOCATOR_PROPERTIES* ppropInputRequest
    ) override;
    
    /**
     * @brief 通知连接完成
     */
    HRESULT CompleteConnect(IPin* pReceivePin) override;
    
    /**
     * @brief 断开连接
     */
    HRESULT BreakConnect() override;
    
    /**
     * @brief 激活
     */
    HRESULT Active() override;
    
    /**
     * @brief 停用
     */
    HRESULT Inactive() override;
    
    /**
     * @brief 推送视频帧
     */
    HRESULT DeliverFrame(const VideoFrameData& frame);
    
    /**
     * @brief 设置视频格式
     */
    void SetVideoFormat(const VideoFormatConfig& config);
    
    /**
     * @brief 获取视频格式
     */
    const VideoFormatConfig& GetVideoFormat() const { return m_videoFormat; }

private:
    VideoFormatConfig m_videoFormat;
    REFERENCE_TIME m_frameDuration;
    REFERENCE_TIME m_lastFrameTime;
};

/**
 * @brief DirectShow Source Filter 类
 * 
 * 实现虚拟摄像头源，接收外部视频帧并输出到 DirectShow 图
 */
class CPhoneCameraSourceFilter : public CBaseFilter {
public:
    /**
     * @brief 创建实例
     */
    static CUnknown* WINAPI CreateInstance(LPUNKNOWN pUnk, HRESULT* phr);
    
    /**
     * @brief 析构函数
     */
    virtual ~CPhoneCameraSourceFilter();
    
    /**
     * @brief 获取 Pin 数量
     */
    int GetPinCount() override;
    
    /**
     * @brief 获取 Pin
     */
    CBasePin* GetPin(int n) override;
    
    /**
     * @brief 暂停
     */
    STDMETHODIMP Pause() override;
    
    /**
     * @brief 停止
     */
    STDMETHODIMP Stop() override;
    
    /**
     * @brief 运行
     */
    STDMETHODIMP Run(REFERENCE_TIME tStart) override;
    
    /**
     * @brief 获取状态
     */
    STDMETHODIMP GetState(DWORD dwMilliSecsTimeout, FILTER_STATE* pState) override;
    
    /**
     * @brief 推送视频帧
     */
    HRESULT PushFrame(const VideoFrameData& frame);
    
    /**
     * @brief 设置帧缓冲区
     */
    void SetFrameBuffer(std::shared_ptr<video::FrameBuffer> buffer);
    
    /**
     * @brief 设置视频格式
     */
    void SetVideoFormat(const VideoFormatConfig& config);
    
    /**
     * @brief 获取输出 Pin
     */
    CPhoneCameraOutputPin* GetOutputPin() { return m_pOutputPin; }
    
    DECLARE_IUNKNOWN

private:
    /**
     * @brief 构造函数
     */
    CPhoneCameraSourceFilter(LPUNKNOWN pUnk, HRESULT* phr);
    
    /**
     * @brief 帧处理线程
     */
    void FrameThread();
    
    /**
     * @brief 创建媒体类型
     */
    HRESULT CreateMediaType(CMediaType* pMediaType, const VideoFormatConfig& config);
    
    CPhoneCameraOutputPin* m_pOutputPin;
    CCritSec m_csFilter;
    CCritSec m_csFrame;
    
    std::shared_ptr<video::FrameBuffer> m_frameBuffer;
    std::queue<VideoFrameData> m_frameQueue;
    
    std::thread m_frameThread;
    std::atomic<bool> m_running;
    std::atomic<bool> m_paused;
    std::condition_variable m_frameCV;
    std::mutex m_frameMutex;
    
    VideoFormatConfig m_videoFormat;
    REFERENCE_TIME m_startTime;
};

/**
 * @brief DirectShow 虚拟摄像头实现类
 * 
 * 封装 DirectShow Source Filter，提供简单的接口
 */
class DirectShowVirtualCamera : public VirtualCameraBase {
public:
    /**
     * @brief 构造函数
     */
    DirectShowVirtualCamera(const VirtualCameraConfig& config = VirtualCameraConfig());
    
    /**
     * @brief 析构函数
     */
    virtual ~DirectShowVirtualCamera();
    
    /**
     * @brief 初始化虚拟摄像头
     */
    bool initialize() override;
    
    /**
     * @brief 启动虚拟摄像头
     */
    bool start() override;
    
    /**
     * @brief 停止虚拟摄像头
     */
    void stop() override;
    
    /**
     * @brief 推送视频帧
     */
    bool pushFrame(const video::DecodedFrame& frame) override;
    
    /**
     * @brief 检查是否正在运行
     */
    bool isRunning() const override;
    
    /**
     * @brief 获取设备路径
     */
    std::string getDevicePath() const override;
    
    /**
     * @brief 注册 Filter
     */
    static bool RegisterFilter();
    
    /**
     * @brief 注销 Filter
     */
    static bool UnregisterFilter();

private:
    /**
     * @brief 创建 Filter 图
     */
    bool CreateFilterGraph();
    
    /**
     * @brief 销毁 Filter 图
     */
    void DestroyFilterGraph();
    
    CPhoneCameraSourceFilter* m_pSourceFilter;
    IGraphBuilder* m_pGraphBuilder;
    IMediaControl* m_pMediaControl;
    IMediaEvent* m_pMediaEvent;
    
    bool m_initialized;
    bool m_running;
};

} // namespace virtual_camera

#endif // _WIN32

#endif // VIRTUAL_CAMERA_DIRECTSHOW_SOURCE_FILTER_H
