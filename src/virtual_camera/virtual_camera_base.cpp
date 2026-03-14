#include "virtual_camera/virtual_camera_base.h"

#ifdef _WIN32
#include "virtual_camera/directshow_source_filter.h"
#endif

namespace virtual_camera {

VirtualCameraBase::VirtualCameraBase(const VirtualCameraConfig& config)
    : config_(config)
{
}

VirtualCameraBase::~VirtualCameraBase() = default;

std::unique_ptr<VirtualCameraBase> createVirtualCamera(const VirtualCameraConfig& config) {
#ifdef _WIN32
    return std::make_unique<DirectShowVirtualCamera>(config);
#elif defined(__linux__)
    // Linux 平台使用 v4l2loopback
    // TODO: 实现 Linux 虚拟摄像头
    return nullptr;
#elif defined(__APPLE__)
    // macOS 平台可以使用 OBS Virtual Camera 或类似方案
    // TODO: 实现 macOS 虚拟摄像头
    return nullptr;
#else
    return nullptr;
#endif
}

} // namespace virtual_camera
