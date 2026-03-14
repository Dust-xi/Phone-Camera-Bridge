package com.example.phonecamerabridge;

import android.Manifest;
import android.content.pm.PackageManager;
import android.graphics.ImageFormat;
import android.graphics.Rect;
import android.graphics.YuvImage;
import android.hardware.camera2.CameraAccessException;
import android.hardware.camera2.CameraCaptureSession;
import android.hardware.camera2.CameraDevice;
import android.hardware.camera2.CameraManager;
import android.hardware.camera2.CaptureRequest;
import android.media.Image;
import android.media.ImageReader;
import android.os.Bundle;
import android.util.Log;
import android.util.Size;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.widget.Toast;

import androidx.annotation.NonNull;
import androidx.appcompat.app.AppCompatActivity;
import androidx.core.app.ActivityCompat;
import androidx.core.content.ContextCompat;

import java.io.ByteArrayOutputStream;
import java.io.DataOutputStream;
import java.io.IOException;
import java.net.InetSocketAddress;
import java.net.Socket;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.Arrays;
import java.util.Collections;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * 手机摄像头桥接客户端
 * 
 * 将手机摄像头画面实时传输到电脑端
 */
public class CameraStreamActivity extends AppCompatActivity {
    
    private static final String TAG = "CameraStream";
    private static final int CAMERA_PERMISSION_REQUEST = 100;
    private static final int DEFAULT_PORT = 8888;
    
    private static final int PACKET_MAGIC = 0x50484341; // "PHCA"
    private static final int PROTOCOL_VERSION = 1;
    
    private CameraManager cameraManager;
    private CameraDevice cameraDevice;
    private CameraCaptureSession captureSession;
    private ImageReader imageReader;
    private SurfaceView surfaceView;
    
    private Socket socket;
    private DataOutputStream outputStream;
    private ExecutorService executorService;
    
    private String serverIp;
    private int serverPort = DEFAULT_PORT;
    private boolean isStreaming = false;
    
    private int videoWidth = 1280;
    private int videoHeight = 720;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_camera_stream);
        
        surfaceView = findViewById(R.id.surfaceView);
        cameraManager = (CameraManager) getSystemService(CAMERA_SERVICE);
        executorService = Executors.newFixedThreadPool(2);
        
        serverIp = getIntent().getStringExtra("server_ip");
        if (serverIp == null || serverIp.isEmpty()) {
            Toast.makeText(this, "请输入服务器IP地址", Toast.LENGTH_SHORT).show();
            finish();
            return;
        }
        
        surfaceView.getHolder().addCallback(new SurfaceHolder.Callback() {
            @Override
            public void surfaceCreated(@NonNull SurfaceHolder holder) {
                checkCameraPermission();
            }
            
            @Override
            public void surfaceChanged(@NonNull SurfaceHolder holder, int format, int width, int height) {}
            
            @Override
            public void surfaceDestroyed(@NonNull SurfaceHolder holder) {
                stopStreaming();
            }
        });
    }
    
    /**
     * 检查摄像头权限
     */
    private void checkCameraPermission() {
        if (ContextCompat.checkSelfPermission(this, Manifest.permission.CAMERA)
                != PackageManager.PERMISSION_GRANTED) {
            ActivityCompat.requestPermissions(this,
                    new String[]{Manifest.permission.CAMERA},
                    CAMERA_PERMISSION_REQUEST);
        } else {
            connectToServer();
        }
    }
    
    @Override
    public void onRequestPermissionsResult(int requestCode, @NonNull String[] permissions,
                                           @NonNull int[] grantResults) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        if (requestCode == CAMERA_PERMISSION_REQUEST) {
            if (grantResults.length > 0 && grantResults[0] == PackageManager.PERMISSION_GRANTED) {
                connectToServer();
            } else {
                Toast.makeText(this, "需要摄像头权限", Toast.LENGTH_SHORT).show();
                finish();
            }
        }
    }
    
    /**
     * 连接到电脑服务器
     */
    private void connectToServer() {
        executorService.execute(() -> {
            try {
                socket = new Socket();
                socket.connect(new InetSocketAddress(serverIp, serverPort), 5000);
                outputStream = new DataOutputStream(socket.getOutputStream());
                
                runOnUiThread(() -> {
                    Toast.makeText(this, "已连接到服务器", Toast.LENGTH_SHORT).show();
                    openCamera();
                });
            } catch (IOException e) {
                Log.e(TAG, "连接失败: " + e.getMessage());
                runOnUiThread(() -> {
                    Toast.makeText(this, "连接失败: " + e.getMessage(), Toast.LENGTH_SHORT).show();
                    finish();
                });
            }
        });
    }
    
    /**
     * 打开摄像头
     */
    private void openCamera() {
        try {
            String cameraId = cameraManager.getCameraIdList()[0];
            
            imageReader = ImageReader.newInstance(videoWidth, videoHeight,
                    ImageFormat.YUV_420_888, 2);
            imageReader.setOnImageAvailableListener(this::processImage, executorService);
            
            if (ActivityCompat.checkSelfPermission(this, Manifest.permission.CAMERA)
                    == PackageManager.PERMISSION_GRANTED) {
                cameraManager.openCamera(cameraId, new CameraDevice.StateCallback() {
                    @Override
                    public void onOpened(@NonNull CameraDevice camera) {
                        cameraDevice = camera;
                        startPreview();
                    }
                    
                    @Override
                    public void onDisconnected(@NonNull CameraDevice camera) {
                        camera.close();
                        cameraDevice = null;
                    }
                    
                    @Override
                    public void onError(@NonNull CameraDevice camera, int error) {
                        camera.close();
                        cameraDevice = null;
                    }
                }, null);
            }
        } catch (CameraAccessException e) {
            Log.e(TAG, "无法访问摄像头: " + e.getMessage());
        }
    }
    
    /**
     * 开始预览
     */
    private void startPreview() {
        try {
            Surface surface = surfaceView.getHolder().getSurface();
            Surface readerSurface = imageReader.getSurface();
            
            CaptureRequest.Builder builder = cameraDevice.createCaptureRequest(
                    CameraDevice.TEMPLATE_PREVIEW);
            builder.addTarget(surface);
            builder.addTarget(readerSurface);
            
            cameraDevice.createCaptureSession(
                    Arrays.asList(surface, readerSurface),
                    new CameraCaptureSession.StateCallback() {
                        @Override
                        public void onConfigured(@NonNull CameraCaptureSession session) {
                            captureSession = session;
                            isStreaming = true;
                            try {
                                session.setRepeatingRequest(builder.build(), null, null);
                            } catch (CameraAccessException e) {
                                Log.e(TAG, "预览失败: " + e.getMessage());
                            }
                        }
                        
                        @Override
                        public void onConfigureFailed(@NonNull CameraCaptureSession session) {
                            Log.e(TAG, "配置会话失败");
                        }
                    }, null);
        } catch (CameraAccessException e) {
            Log.e(TAG, "启动预览失败: " + e.getMessage());
        }
    }
    
    /**
     * 处理摄像头图像帧
     */
    private void processImage(ImageReader reader) {
        if (!isStreaming || outputStream == null) return;
        
        Image image = reader.acquireLatestImage();
        if (image == null) return;
        
        try {
            byte[] jpegData = imageToJpeg(image);
            if (jpegData != null) {
                sendFrame(jpegData, image.getWidth(), image.getHeight());
            }
        } catch (IOException e) {
            Log.e(TAG, "发送帧失败: " + e.getMessage());
        } finally {
            image.close();
        }
    }
    
    /**
     * 将 YUV 图像转换为 JPEG
     */
    private byte[] imageToJpeg(Image image) {
        Image.Plane[] planes = image.getPlanes();
        ByteBuffer yBuffer = planes[0].getBuffer();
        ByteBuffer uBuffer = planes[1].getBuffer();
        ByteBuffer vBuffer = planes[2].getBuffer();
        
        int ySize = yBuffer.remaining();
        int uSize = uBuffer.remaining();
        int vSize = vBuffer.remaining();
        
        byte[] nv21 = new byte[ySize + uSize + vSize];
        
        yBuffer.get(nv21, 0, ySize);
        vBuffer.get(nv21, ySize, vSize);
        uBuffer.get(nv21, ySize + vSize, uSize);
        
        YuvImage yuvImage = new YuvImage(nv21, ImageFormat.NV21,
                image.getWidth(), image.getHeight(), null);
        
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        yuvImage.compressToJpeg(new Rect(0, 0, image.getWidth(), image.getHeight()),
                80, out);
        return out.toByteArray();
    }
    
    /**
     * 发送视频帧到服务器
     */
    private void sendFrame(byte[] frameData, int width, int height) throws IOException {
        synchronized (outputStream) {
            ByteBuffer header = ByteBuffer.allocate(32);
            header.order(ByteOrder.LITTLE_ENDIAN);
            
            header.putInt(PACKET_MAGIC);
            header.putInt(PROTOCOL_VERSION);
            header.putInt(frameData.length);
            header.putInt(0); // frame type
            header.putLong(System.currentTimeMillis());
            header.putInt(width);
            header.putInt(height);
            header.putInt(0); // reserved
            
            outputStream.write(header.array());
            outputStream.write(frameData);
            outputStream.flush();
        }
    }
    
    /**
     * 停止流传输
     */
    private void stopStreaming() {
        isStreaming = false;
        
        if (captureSession != null) {
            captureSession.close();
            captureSession = null;
        }
        
        if (cameraDevice != null) {
            cameraDevice.close();
            cameraDevice = null;
        }
        
        if (imageReader != null) {
            imageReader.close();
            imageReader = null;
        }
        
        try {
            if (outputStream != null) {
                outputStream.close();
            }
            if (socket != null) {
                socket.close();
            }
        } catch (IOException e) {
            Log.e(TAG, "关闭连接失败: " + e.getMessage());
        }
    }
    
    @Override
    protected void onDestroy() {
        super.onDestroy();
        stopStreaming();
        if (executorService != null) {
            executorService.shutdown();
        }
    }
}
