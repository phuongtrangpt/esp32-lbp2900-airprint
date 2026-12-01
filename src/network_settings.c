#include "network_settings.h"
#include "wifi.h"
#include "ethernet.h"
#include "cloud_update.h"
#include "brand.h"
#include "usb_printer.h"
#include "nvs.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "cJSON.h"
#include <stdio.h>
#include <string.h>
#include "lwip/sockets.h"
#include <stdlib.h>
static esp_timer_handle_t restart_timer;
static void restart_idle(void *ctx) {
    if(usb_printer_job_active()||cloud_update_busy()||wifi_setup_pending()) { esp_timer_start_once(restart_timer,3000000); return; }
    esp_restart();
}
void network_settings_load(network_config_t *c) {
    memset(c,0,sizeof(*c)); nvs_handle_t h;
    if(nvs_open("print_net",NVS_READONLY,&h)==ESP_OK) {
        size_t n=sizeof(*c); if(nvs_get_blob(h,"v1",c,&n)!=ESP_OK || n!=sizeof(*c)) memset(c,0,sizeof(*c));
        nvs_close(h);
    }
}
esp_err_t network_settings_save(const network_config_t *c) {
    nvs_handle_t h; esp_err_t e=nvs_open("print_net",NVS_READWRITE,&h);
    if(e==ESP_OK) { e=nvs_set_blob(h,"v1",c,sizeof(*c)); if(e==ESP_OK)e=nvs_commit(h); nvs_close(h); } return e;
}
esp_err_t network_settings_reset(void) { network_config_t c={0}; return network_settings_save(&c); }
static const char page[]=
"<!doctype html><html lang=vi><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>Cài đặt IP ESP 32</title>"
"<style>body{font:17px system-ui;max-width:620px;margin:30px auto;padding:20px;background:#f3f7fa}label{display:block;margin:14px 0}input,select,button{font:inherit;padding:10px;box-sizing:border-box;width:100%;border:1px solid #acbdc8;border-radius:8px}button{background:#087e81;color:white}a{color:#087e81}small{display:block}</style>"
"<nav><a href='/'>Trang in</a> · <a href='/setup'>Đổi Wi-Fi</a></nav>\n"
"<h1>Địa chỉ IP</h1>\n"
"<p id=current>Đang đọc địa chỉ IP…</p>\n"
#if defined(PRINTSERVER_HP_PC_LAN)
"<p id=ethernet>Đang đọc IP Ethernet…</p>\n"
#endif
"<form id=form>\n"
"<label>Chế độ IP<select id=mode disabled><option value=dhcp>IP động (DHCP)</option><option value=static>IP tĩnh</option></select></label>\n"
"<div id=fixed-fields hidden><label for=ip>Địa chỉ IPv4<input id=ip type=text inputmode=decimal maxlength=15 autocomplete=off spellcheck=false></label></div>\n"
"<p id=preview></p>\n"
"<button id=save disabled>Lưu chế độ IP</button>\n"
"</form>\n"
"<p id=status role=status></p>\n"
"<script>\n"
"const $=id=>document.getElementById(id);\n"
"let current='', suggested='', loaded=false, saving=false;\n"
"function render(){\n"
"  const fixed=$('mode').value==='static';\n"
"  $('fixed-fields').hidden=!fixed;\n"
"  $('ip').disabled=!fixed||saving;\n"
"  $('preview').textContent=fixed\n"
"    ? (current ? 'Có thể giữ địa chỉ đã điền hoặc nhập IP còn trống trong cùng mạng.' : 'Kết nối Wi-Fi để ESP nhận thông tin mạng trước khi đặt IP tĩnh.')\n"
"    : 'Router sẽ tự cấp IP cho ESP.';\n"
"  $('save').disabled=!loaded||saving||(fixed&&(!current||!$('ip').value.trim()));\n"
"}\n"
"$('mode').onchange=()=>{\n"
"  if($('mode').value==='static'&&!$('ip').value.trim())$('ip').value=suggested;\n"
"  render();\n"
"};\n"
"$('ip').oninput=render;\n"
"fetch('/api/network',{cache:'no-store'}).then(async r=>{\n"
"  if(!r.ok)throw Error('Không đọc được cấu hình IP.');\n"
"  const config=await r.json();\n"
"  current=config.current||'';\n"
"  suggested=(config.mode==='static'&&config.ip)||current;\n"
"  $('ip').value=suggested;\n"
"  $('current').textContent=current?'IP đang dùng: '+current:'ESP chưa có địa chỉ IP.';\n"
#if defined(PRINTSERVER_HP_PC_LAN)
"  $('current').textContent=current?'Wi-Fi: '+current:'Wi-Fi: chưa có IP';\n"
"  $('ethernet').textContent='Ethernet (DHCP): '+(config.ethernet||'chưa có IP');\n"
#endif
"  $('mode').value=config.mode;\n"
"  $('mode').disabled=false;\n"
"  loaded=true;\n"
"  render();\n"
"}).catch(e=>$('status').textContent=e.message);\n"
"$('form').onsubmit=async e=>{\n"
"  e.preventDefault();\n"
"  if($('save').disabled)return;\n"
"  saving=true;\n"
"  render();\n"
"  $('status').textContent='Đang lưu…';\n"
"  try{\n"
"    const data={mode:$('mode').value};\n"
"    if(data.mode==='static')data.ip=$('ip').value.trim();\n"
"    const r=await fetch('/api/network',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(data)});\n"
"    const config=await r.json();\n"
"    if(!r.ok)throw Error(config.message);\n"
"    $('status').textContent=config.message;\n"
"    if(config.url){\n"
"      const link=document.createElement('a');\n"
"      link.href=config.url;\n"
"      link.textContent=' Mở trang in';\n"
"      $('status').append(link);\n"
"    }\n"
"  }catch(e){\n"
"    $('status').textContent=e.message;\n"
"    saving=false;\n"
"    render();\n"
"  }\n"
"};\n"
"</script></html>\n";
static void response(airprint_http_t *h,const char *status,const char *message,const char *url) {
    cJSON *j=cJSON_CreateObject(); if(!j){airprint_http_send(h,"500 Internal Server Error","text/plain","No memory",9);return;}
    cJSON_AddStringToObject(j,"message",message);if(url)cJSON_AddStringToObject(j,"url",url);
    char *s=cJSON_PrintUnformatted(j);if(s)airprint_http_send_ex(h,status,"application/json","Cache-Control: no-store\r\n",s,strlen(s));
    free(s);cJSON_Delete(j);
}
static const char *value(cJSON *j,const char *key) { cJSON *v=cJSON_GetObjectItemCaseSensitive(j,key);return cJSON_IsString(v)?v->valuestring:NULL; }
bool network_settings_http(airprint_http_t *h,const char *method,const char *path) {
    if (!strcmp(path,"/api/wifi-signal")) {
        if (strcmp(method,"GET")) { response(h,"405 Method Not Allowed","Chỉ hỗ trợ GET.",NULL); return true; }
        bool connected = wifi_connected();
        int rssi = connected ? wifi_rssi() : 0;
        char body[80];
        int n = snprintf(body,sizeof(body),"{\"connected\":%s,\"rssi\":%d}",connected ? "true" : "false",rssi);
        airprint_http_send_ex(h,"200 OK","application/json","Cache-Control: no-store\r\n",body,n);
        return true;
    }
    bool html=!strcmp(path,"/network");if(!html&&strcmp(path,"/api/network"))return false;
    if(html&&!strcmp(method,"GET")){airprint_http_send(h,"200 OK","text/html; charset=utf-8",page,sizeof(page)-1);return true;}
    if(!html&&!strcmp(method,"GET")) {
        network_config_t c;network_settings_load(&c);char ip[24]="",mask[24]="255.255.255.0",gw[24]="",dns[24]="1.1.1.1",current[24];
        wifi_get_ip(current,sizeof(current));
        if(c.enabled){inet_ntop(AF_INET,&c.ip,ip,sizeof(ip));inet_ntop(AF_INET,&c.mask,mask,sizeof(mask));inet_ntop(AF_INET,&c.gateway,gw,sizeof(gw));inet_ntop(AF_INET,&c.dns,dns,sizeof(dns));}
        else { snprintf(ip,sizeof(ip),"%s",current);wifi_get_network(mask,sizeof(mask),gw,sizeof(gw)); }
        char body[320];
#if defined(PRINTSERVER_HP_PC_LAN)
        char ethernet[16];
        ethernet_get_ip(ethernet, sizeof(ethernet));
        const char *lan_field = ",\"ethernet\":\"";
        const char *lan_end = "\"";
#else
        const char *ethernet = "", *lan_field = "", *lan_end = "";
#endif
        int n = snprintf(body, sizeof(body),
            "{\"mode\":\"%s\",\"ip\":\"%s\",\"mask\":\"%s\",\"gateway\":\"%s\",\"dns\":\"%s\",\"current\":\"%s\"%s%s%s}",
            c.enabled ? "static" : "dhcp", ip, mask, gw, dns, current, lan_field, ethernet, lan_end);
        airprint_http_send_ex(h,"200 OK","application/json","Cache-Control: no-store\r\n",body,n);return true;
    }
    if(html||strcmp(method,"POST")){response(h,"405 Method Not Allowed","Chỉ hỗ trợ GET/POST.",NULL);return true;}
    if(usb_printer_job_active()||cloud_update_busy()||wifi_setup_pending()){response(h,"409 Conflict","Đang in. Hãy lưu cài đặt sau khi in xong.",NULL);return true;}
    char body[513];int n=airprint_http_read_body(h,body,512);if(n<=0||n>=512){response(h,"400 Bad Request","Dữ liệu quá dài hoặc trống.",NULL);return true;}body[n]=0;
    cJSON *j = cJSON_ParseWithLength(body, n);
    const char *mode = value(j, "mode");
    const bool fixed = mode && !strcmp(mode, "static");
    network_config_t c = {0};
    if (!fixed && (!mode || strcmp(mode, "dhcp"))) {
        cJSON_Delete(j);
        response(h, "400 Bad Request", "Hãy chọn IP động hoặc IP tĩnh.", NULL);
        return true;
    }
    if (fixed && !wifi_current_ipv4_config(&c)) {
        cJSON_Delete(j);
        response(h, "409 Conflict", "ESP chưa có cấu hình IP hợp lệ từ Wi-Fi. Kết nối lại rồi thử lưu IP tĩnh.", NULL);
        return true;
    }
    // Requests from the previous UI omit ip and keep the current address.
    const cJSON *ip = cJSON_GetObjectItemCaseSensitive(j, "ip");
    if (fixed && ip && (!cJSON_IsString(ip) || !network_config_set_ip(&c, ip->valuestring))) {
        cJSON_Delete(j);
        response(h, "400 Bad Request", "Địa chỉ IP không hợp lệ. Chọn IP thiết bị trong cùng mạng, khác gateway.", NULL);
        return true;
    }
    cJSON_Delete(j);
    if(!restart_timer){const esp_timer_create_args_t a={.callback=restart_idle,.name="net_restart"};if(esp_timer_create(&a,&restart_timer)!=ESP_OK){response(h,"500 Internal Server Error","Không tạo được lịch khởi động lại.",NULL);return true;}}
    if(network_settings_save(&c)!=ESP_OK){response(h,"500 Internal Server Error","Không lưu được cấu hình.",NULL);return true;}
    char address[24],url[64];inet_ntop(AF_INET,&c.ip,address,sizeof(address));snprintf(url,sizeof(url),"http://%s/",address);
    response(h,"200 OK",c.enabled?"Đã lưu IP tĩnh. ESP sẽ khởi động lại sau vài giây. Dùng liên kết bên dưới để mở trang in ở địa chỉ đã lưu.":"Đã lưu DHCP. Sau khi khởi động lại, xem IP trên router hoặc kết nối USB để biết địa chỉ mới.",c.enabled?url:NULL);
    esp_timer_stop(restart_timer);esp_timer_start_once(restart_timer,3000000);return true;
}
