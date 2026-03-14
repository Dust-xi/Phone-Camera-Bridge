import SwiftUI
import AVFoundation
import Network

/**
 * iOS 手机摄像头桥接客户端
 * 
 * 将 iPhone/iPad 摄像头画面实时传输到电脑端
 */
class CameraStreamManager: NSObject, ObservableObject {
    
    private let PACKET_MAGIC: UInt32 = 0x50484341 // "PHCA"
    private let PROTOCOL_VERSION: UInt32 = 1
    
    @Published var isStreaming = false
    @Published var connectionStatus = "未连接"
    @Published var framesSent: Int = 0
    
    private var captureSession: AVCaptureSession?
    private var videoOutput: AVCaptureVideoDataOutput?
    private var connection: NWConnection?
    
    private let videoWidth: Int = 1280
    private let videoHeight: Int = 720
    
    /**
     * 连接到服务器
     */
    func connect(to host: String, port: UInt16 = 8888) {
        let endpoint = NWEndpoint.Host(host)
        let port = NWEndpoint.Port(rawValue: port)!
        
        connection = NWConnection(host: endpoint, port: port, using: .tcp)
        
        connection?.stateUpdateHandler = { [weak self] state in
            DispatchQueue.main.async {
                switch state {
                case .ready:
                    self?.connectionStatus = "已连接"
                    self?.startCamera()
                case .failed(let error):
                    self?.connectionStatus = "连接失败: \(error.localizedDescription)"
                    self?.isStreaming = false
                case .waiting:
                    self?.connectionStatus = "等待连接..."
                default:
                    break
                }
            }
        }
        
        connection?.start(queue: .global())
    }
    
    /**
     * 断开连接
     */
    func disconnect() {
        stopCamera()
        connection?.cancel()
        connection = nil
        isStreaming = false
        connectionStatus = "已断开"
    }
    
    /**
     * 启动摄像头
     */
    private func startCamera() {
        captureSession = AVCaptureSession()
        captureSession?.sessionPreset = .hd1280x720
        
        guard let device = AVCaptureDevice.default(.builtInWideAngleCamera,
                                                    for: .video, position: .back),
              let input = try? AVCaptureDeviceInput(device: device) else {
            connectionStatus = "无法访问摄像头"
            return
        }
        
        captureSession?.addInput(input)
        
        videoOutput = AVCaptureVideoDataOutput()
        videoOutput?.setSampleBufferDelegate(self, queue: DispatchQueue(label: "video.queue"))
        videoOutput?.alwaysDiscardsLateVideoFrames = true
        
        if let output = videoOutput {
            captureSession?.addOutput(output)
        }
        
        captureSession?.startRunning()
        isStreaming = true
    }
    
    /**
     * 停止摄像头
     */
    private func stopCamera() {
        captureSession?.stopRunning()
        captureSession = nil
        videoOutput = nil
    }
    
    /**
     * 发送视频帧
     */
    private func sendFrame(data: Data, width: Int, height: Int) {
        var header = Data(count: 32)
        
        header.withUnsafeMutableBytes { ptr in
            let rawPtr = ptr.baseAddress!
            rawPtr.storeBytes(of: PACKET_MAGIC.littleEndian, toByteOffset: 0, as: UInt32.self)
            rawPtr.storeBytes(of: PROTOCOL_VERSION.littleEndian, toByteOffset: 4, as: UInt32.self)
            rawPtr.storeBytes(of: UInt32(data.count).littleEndian, toByteOffset: 8, as: UInt32.self)
            rawPtr.storeBytes(of: UInt32(0).littleEndian, toByteOffset: 12, as: UInt32.self) // frame type
            rawPtr.storeBytes(of: UInt64(Date().timeIntervalSince1970 * 1000).littleEndian,
                             toByteOffset: 16, as: UInt64.self)
            rawPtr.storeBytes(of: UInt32(width).littleEndian, toByteOffset: 24, as: UInt32.self)
            rawPtr.storeBytes(of: UInt32(height).littleEndian, toByteOffset: 28, as: UInt32.self)
        }
        
        connection?.send(content: header + data, completion: .contentProcessed { error in
            if error != nil {
                DispatchQueue.main.async {
                    self.connectionStatus = "发送失败"
                }
            }
        })
        
        DispatchQueue.main.async {
            self.framesSent += 1
        }
    }
}

/**
 * AVCaptureVideoDataOutputSampleBufferDelegate 实现
 */
extension CameraStreamManager: AVCaptureVideoDataOutputSampleBufferDelegate {
    
    func captureOutput(_ output: AVCaptureOutput, didOutput sampleBuffer: CMSampleBuffer,
                      from connection: AVCaptureConnection) {
        guard let pixelBuffer = CMSampleBufferGetImageBuffer(sampleBuffer) else { return }
        
        let ciImage = CIImage(cvPixelBuffer: pixelBuffer)
        let context = CIContext()
        
        guard let cgImage = context.createCGImage(ciImage, from: ciImage.extent) else { return }
        
        let jpegData = NSMutableData()
        guard let destination = CGImageDestinationCreateWithData(jpegData, UTType.jpeg.identifier as CFString, 1, nil) else { return }
        
        let options: [NSString: Any] = [
            kCGImageDestinationLossyCompressionQuality: 0.8
        ]
        
        CGImageDestinationAddImage(destination, cgImage, options as CFDictionary)
        CGImageDestinationFinalize(destination)
        
        sendFrame(data: jpegData as Data, width: videoWidth, height: videoHeight)
    }
}

/**
 * SwiftUI 视图
 */
struct CameraStreamView: View {
    @StateObject private var manager = CameraStreamManager()
    @State private var serverIP = ""
    
    var body: some View {
        VStack(spacing: 20) {
            Text("手机摄像头桥接")
                .font(.title)
                .padding()
            
            TextField("服务器 IP 地址", text: $serverIP)
                .textFieldStyle(RoundedBorderTextFieldStyle())
                .padding(.horizontal)
                .keyboardType(.decimalPad)
            
            Text("状态: \(manager.connectionStatus)")
                .foregroundColor(manager.isStreaming ? .green : .red)
            
            if manager.isStreaming {
                Text("已发送帧数: \(manager.framesSent)")
                
                Button("断开连接") {
                    manager.disconnect()
                }
                .buttonStyle(.borderedProminent)
            } else {
                Button("连接并开始传输") {
                    if !serverIP.isEmpty {
                        manager.connect(to: serverIP)
                    }
                }
                .buttonStyle(.borderedProminent)
                .disabled(serverIP.isEmpty)
            }
        }
        .padding()
    }
}
