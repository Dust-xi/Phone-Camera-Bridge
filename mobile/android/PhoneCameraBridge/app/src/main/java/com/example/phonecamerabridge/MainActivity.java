package com.example.phonecamerabridge;

import android.Manifest;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.net.wifi.WifiInfo;
import android.net.wifi.WifiManager;
import android.os.Build;
import android.os.Bundle;
import android.text.format.Formatter;
import android.view.View;
import android.widget.RadioButton;
import android.widget.TextView;
import android.widget.Toast;

import androidx.annotation.NonNull;
import androidx.appcompat.app.AppCompatActivity;
import androidx.core.app.ActivityCompat;
import androidx.core.content.ContextCompat;

import com.example.phonecamerabridge.service.BackgroundCameraService;
import com.google.android.material.card.MaterialCardView;
import com.google.android.material.textfield.TextInputEditText;

/**
 * 主 Activity - 模式选择界面
 * 
 * 提供两种连接模式：
 * 1. 后台服务模式：应用可在后台运行，电脑端可随时调用摄像头
 * 2. 前台预览模式：必须保持应用在前台，可实时预览画面
 */
public class MainActivity extends AppCompatActivity {

    private static final int PERMISSION_REQUEST_CODE = 100;
    
    public static final String EXTRA_SERVER_IP = "server_ip";
    public static final String EXTRA_SERVER_PORT = "server_port";
    public static final String EXTRA_MODE = "mode";
    
    public static final int MODE_BACKGROUND = 1;
    public static final int MODE_FOREGROUND = 2;

    private TextInputEditText serverIpInput;
    private TextInputEditText portInput;
    private MaterialCardView backgroundModeCard;
    private MaterialCardView foregroundModeCard;
    private RadioButton backgroundModeRadio;
    private RadioButton foregroundModeRadio;
    private TextView statusText;
    private TextView localIpText;

    private int selectedMode = MODE_BACKGROUND;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_main);
        
        initViews();
        updateLocalIp();
        checkPermissions();
        updateModeSelection();
    }

    /**
     * 初始化视图组件
     */
    private void initViews() {
        serverIpInput = findViewById(R.id.serverIpInput);
        portInput = findViewById(R.id.portInput);
        backgroundModeCard = findViewById(R.id.backgroundModeCard);
        foregroundModeCard = findViewById(R.id.foregroundModeCard);
        backgroundModeRadio = findViewById(R.id.backgroundModeRadio);
        foregroundModeRadio = findViewById(R.id.foregroundModeRadio);
        statusText = findViewById(R.id.statusText);
        localIpText = findViewById(R.id.localIpText);
    }

    /**
     * 获取并显示本机 IP 地址
     */
    private void updateLocalIp() {
        WifiManager wifiManager = (WifiManager) getApplicationContext()
                .getSystemService(WIFI_SERVICE);
        if (wifiManager != null) {
            WifiInfo wifiInfo = wifiManager.getConnectionInfo();
            int ipAddress = wifiInfo.getIpAddress();
            String ipString = Formatter.formatIpAddress(ipAddress);
            localIpText.setText("本机 IP: " + ipString);
        }
    }

    /**
     * 检查必要权限
     */
    private void checkPermissions() {
        String[] permissions;
        
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            permissions = new String[] {
                Manifest.permission.CAMERA,
                Manifest.permission.POST_NOTIFICATIONS
            };
        } else {
            permissions = new String[] {
                Manifest.permission.CAMERA
            };
        }
        
        boolean allGranted = true;
        for (String permission : permissions) {
            if (ContextCompat.checkSelfPermission(this, permission) 
                    != PackageManager.PERMISSION_GRANTED) {
                allGranted = false;
                break;
            }
        }
        
        if (!allGranted) {
            ActivityCompat.requestPermissions(this, permissions, PERMISSION_REQUEST_CODE);
        }
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, @NonNull String[] permissions,
                                           @NonNull int[] grantResults) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        
        if (requestCode == PERMISSION_REQUEST_CODE) {
            boolean allGranted = true;
            for (int result : grantResults) {
                if (result != PackageManager.PERMISSION_GRANTED) {
                    allGranted = false;
                    break;
                }
            }
            
            if (!allGranted) {
                Toast.makeText(this, "需要摄像头权限才能使用此功能", Toast.LENGTH_LONG).show();
                finish();
            }
        }
    }

    /**
     * 选择后台服务模式
     */
    public void onBackgroundModeSelected(View view) {
        selectedMode = MODE_BACKGROUND;
        updateModeSelection();
    }

    /**
     * 选择前台预览模式
     */
    public void onForegroundModeSelected(View view) {
        selectedMode = MODE_FOREGROUND;
        updateModeSelection();
    }

    /**
     * 更新模式选择 UI
     */
    private void updateModeSelection() {
        boolean isBackground = (selectedMode == MODE_BACKGROUND);
        
        backgroundModeRadio.setChecked(isBackground);
        foregroundModeRadio.setChecked(!isBackground);
        
        backgroundModeCard.setStrokeColor(ContextCompat.getColor(this,
                isBackground ? R.color.primary : R.color.card_stroke_default));
        foregroundModeCard.setStrokeColor(ContextCompat.getColor(this,
                isBackground ? R.color.card_stroke_default : R.color.primary));
    }

    /**
     * 开始连接按钮点击事件
     */
    public void onConnectClicked(View view) {
        String serverIp = serverIpInput.getText() != null 
                ? serverIpInput.getText().toString().trim() : "";
        String portStr = portInput.getText() != null 
                ? portInput.getText().toString().trim() : "8888";
        
        if (serverIp.isEmpty()) {
            Toast.makeText(this, "请输入电脑 IP 地址", Toast.LENGTH_SHORT).show();
            return;
        }
        
        int port;
        try {
            port = Integer.parseInt(portStr);
        } catch (NumberFormatException e) {
            Toast.makeText(this, "端口号格式错误", Toast.LENGTH_SHORT).show();
            return;
        }
        
        startConnection(serverIp, port);
    }

    /**
     * 根据选择的模式启动连接
     */
    private void startConnection(String serverIp, int port) {
        statusText.setText("正在连接...");
        
        if (selectedMode == MODE_BACKGROUND) {
            startBackgroundService(serverIp, port);
        } else {
            startForegroundActivity(serverIp, port);
        }
    }

    /**
     * 启动后台服务模式
     */
    private void startBackgroundService(String serverIp, int port) {
        Intent serviceIntent = new Intent(this, BackgroundCameraService.class);
        serviceIntent.putExtra(EXTRA_SERVER_IP, serverIp);
        serviceIntent.putExtra(EXTRA_SERVER_PORT, port);
        
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            startForegroundService(serviceIntent);
        } else {
            startService(serviceIntent);
        }
        
        statusText.setText("后台服务已启动，摄像头控制权已移交");
        Toast.makeText(this, "后台服务已启动", Toast.LENGTH_SHORT).show();
        
        // 可选：最小化到后台
        moveTaskToBack(true);
    }

    /**
     * 启动前台预览模式
     */
    private void startForegroundActivity(String serverIp, int port) {
        Intent intent = new Intent(this, ForegroundStreamActivity.class);
        intent.putExtra(EXTRA_SERVER_IP, serverIp);
        intent.putExtra(EXTRA_SERVER_PORT, port);
        startActivity(intent);
    }

    @Override
    protected void onResume() {
        super.onResume();
        updateLocalIp();
    }
}
