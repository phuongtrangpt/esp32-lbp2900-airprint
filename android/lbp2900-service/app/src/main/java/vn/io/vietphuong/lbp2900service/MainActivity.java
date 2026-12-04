// SPDX-License-Identifier: GPL-3.0-or-later
package vn.io.vietphuong.lbp2900service;

import android.app.Activity;
import android.content.Intent;
import android.net.nsd.NsdManager;
import android.net.nsd.NsdServiceInfo;
import android.os.Bundle;
import android.provider.Settings;
import android.text.InputType;
import android.widget.*;
import java.net.Inet4Address;
import java.net.InetAddress;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.atomic.AtomicBoolean;

public final class MainActivity extends Activity {
    private final ExecutorService network = Executors.newSingleThreadExecutor();
    private final AtomicBoolean resolving = new AtomicBoolean();
    private EditText address;
    private TextView status;
    private NsdManager manager;
    private NsdManager.DiscoveryListener discovery;

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        LinearLayout content = new LinearLayout(this);
        content.setOrientation(LinearLayout.VERTICAL);
        int padding = Math.round(20 * getResources().getDisplayMetrics().density);
        content.setPadding(padding, padding, padding, padding);
        content.setOnApplyWindowInsetsListener((view, insets) -> {
            view.setPadding(padding, padding + insets.getSystemWindowInsetTop(), padding,
                            padding + insets.getSystemWindowInsetBottom());
            return insets;
        });

        TextView title = new TextView(this);
        title.setText("Canon LBP2900 Service");
        title.setTextSize(24);
        content.addView(title);

        address = new EditText(this);
        address.setSingleLine();
        address.setInputType(InputType.TYPE_CLASS_PHONE);
        address.setHint("Địa chỉ IPv4 của ESP");
        address.setText(vn.io.vietphuong.lbp2900service.Settings.host(this));
        content.addView(address);

        addButton(content, "Lưu IP và kiểm tra kết nối", this::save);
        addButton(content, "Tìm ESP trong mạng", this::discover);
        addButton(content, "Mở cài đặt dịch vụ in",
                  () -> startActivity(new Intent(Settings.ACTION_PRINT_SETTINGS)));
        status = new TextView(this);
        status.setText(AppState.last(this));
        content.addView(status);
        setContentView(content);
        manager = getSystemService(NsdManager.class);
    }

    private void addButton(LinearLayout view, String text, Runnable action) {
        Button button = new Button(this);
        button.setText(text);
        button.setOnClickListener(v -> action.run());
        view.addView(button);
    }

    private void save() {
        try {
            String ip = vn.io.vietphuong.lbp2900service.Settings.checked(address.getText().toString());
            vn.io.vietphuong.lbp2900service.Settings.save(this, ip);
            status.setText("Đang kiểm tra ESP…");
            network.execute(() -> {
                DeviceStatus result = DeviceStatus.probe(ip);
                runOnUiThread(() -> { if (!isFinishing() && !isDestroyed()) status.setText(result.text); });
            });
        } catch (IllegalArgumentException error) {
            address.setError(error.getMessage());
        }
    }

    @SuppressWarnings("deprecation")
    private void discover() {
        if (discovery != null || manager == null) return;
        status.setText("Đang tìm LBP2900 Service trong mạng…");
        discovery = new NsdManager.DiscoveryListener() {
            @Override public void onDiscoveryStarted(String type) {}
            @Override public void onDiscoveryStopped(String type) {}
            @Override public void onStopDiscoveryFailed(String type, int error) {}
            @Override public void onServiceLost(NsdServiceInfo info) {}
            @Override public void onStartDiscoveryFailed(String type, int error) {
                runOnUiThread(() -> {
                    if (discovery != this) return;
                    discovery = null;
                    status.setText("Không tìm được ESP. Anh có thể nhập IP.");
                });
            }
            @Override public void onServiceFound(NsdServiceInfo info) {
                if (!resolving.compareAndSet(false, true)) return;
                manager.resolveService(info, new NsdManager.ResolveListener() {
                    @Override public void onResolveFailed(NsdServiceInfo resolved, int code) {
                        resolving.set(false);
                    }
                    @Override public void onServiceResolved(NsdServiceInfo resolved) {
                        resolving.set(false);
                        InetAddress host = resolved.getHost();
                        if (host instanceof Inet4Address) {
                            runOnUiThread(() -> {
                                if (discovery == null || isFinishing() || isDestroyed()) return;
                                address.setText(host.getHostAddress());
                                status.setText("Đã tìm thấy " + resolved.getServiceName() + ". Bấm lưu IP để dùng máy in này.");
                                stopDiscovery();
                            });
                        }
                    }
                });
            }
        };
        manager.discoverServices("_lbp2900._tcp.", NsdManager.PROTOCOL_DNS_SD, discovery);
        NsdManager.DiscoveryListener current = discovery;
        status.postDelayed(() -> {
            if (current != discovery || isDestroyed()) return;
            stopDiscovery();
            status.setText("Hết thời gian tìm ESP. Anh có thể nhập IP.");
        }, 8000);
    }

    private void stopDiscovery() {
        if (discovery != null) {
            try { manager.stopServiceDiscovery(discovery); } catch (IllegalArgumentException ignored) {}
            discovery = null;
        }
    }

    @Override protected void onStop() {
        stopDiscovery();
        super.onStop();
    }

    @Override protected void onDestroy() {
        network.shutdownNow();
        super.onDestroy();
    }
}
