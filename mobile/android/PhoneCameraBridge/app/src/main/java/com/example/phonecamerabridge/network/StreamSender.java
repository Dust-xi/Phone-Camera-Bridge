package com.example.phonecamerabridge.network;

import android.util.Log;

import java.io.ByteArrayOutputStream;
import java.io.DataOutputStream;
import java.io.IOException;
import java.net.InetSocketAddress;
import java.net.Socket;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.concurrent.atomic.AtomicBoolean;

/**
 * 视频流发送器
 * 
 * 负责将视频帧数据发送到电脑端服务器
 */
public class StreamSender {

    private static final String TAG = "StreamSender";
    
    private static final int PACKET_MAGIC = 0x50484341; // "PHCA"
    private static final int PROTOCOL_VERSION = 1;
    private static final int CONNECT_TIMEOUT = 5000;
    private static final int SEND_TIMEOUT = 10000;
    
    private Socket socket;
    private DataOutputStream outputStream;
    private final AtomicBoolean connected = new AtomicBoolean(false);
    
    private final Object sendLock = new Object();

    /**
     * 连接到服务器
     * 
     * @param serverIp 服务器 IP 地址
     * @param port 服务器端口
     * @return 连接成功返回 true
     */
    public boolean connect(String serverIp, int port) {
        if (connected.get()) {
            return true;
        }
        
        try {
            socket = new Socket();
            socket.connect(
                new InetSocketAddress(serverIp, port),
                CONNECT_TIMEOUT
            );
            socket.setSoTimeout(SEND_TIMEOUT);
            socket.setTcpNoDelay(true);
            socket.setSendBufferSize(256 * 1024);
            
            outputStream = new DataOutputStream(
                socket.getOutputStream()
            );
            
            connected.set(true);
            Log.d(TAG, "已连接到服务器: " + serverIp + ":" + port);
            return true;
            
        } catch (IOException e) {
            Log.e(TAG, "连接失败: " + e.getMessage());
            disconnect();
            return false;
        }
    }

    /**
     * 断开连接
     */
    public void disconnect() {
        connected.set(false);
        
        synchronized (sendLock) {
            try {
                if (outputStream != null) {
                    outputStream.close();
                    outputStream = null;
                }
            } catch (IOException e) {
                Log.e(TAG, "关闭输出流失败: " + e.getMessage());
            }
            
            try {
                if (socket != null) {
                    socket.close();
                    socket = null;
                }
            } catch (IOException e) {
                Log.e(TAG, "关闭 Socket 失败: " + e.getMessage());
            }
        }
        
        Log.d(TAG, "已断开连接");
    }

    /**
     * 发送视频帧
     * 
     * @param frameData 帧数据（JPEG 格式）
     * @param width 视频宽度
     * @param height 视频高度
     * @return 发送成功返回 true
     */
    public boolean sendFrame(byte[] frameData, int width, int height) {
        if (!connected.get() || outputStream == null) {
            return false;
        }
        
        synchronized (sendLock) {
            try {
                // 构建数据包头部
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
                
                // 发送头部
                outputStream.write(header.array());
                
                // 发送帧数据
                outputStream.write(frameData);
                outputStream.flush();
                
                return true;
                
            } catch (IOException e) {
                Log.e(TAG, "发送帧失败: " + e.getMessage());
                disconnect();
                return false;
            }
        }
    }

    /**
     * 检查是否已连接
     */
    public boolean isConnected() {
        return connected.get() && socket != null && !socket.isClosed();
    }

    /**
     * 获取服务器地址信息
     */
    public String getServerInfo() {
        if (socket != null && socket.isConnected()) {
            return socket.getInetAddress().toString() + ":" + socket.getPort();
        }
        return "未连接";
    }
}
