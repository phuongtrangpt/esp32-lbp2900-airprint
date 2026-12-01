// SPDX-License-Identifier: GPL-3.0-or-later
#include "ethernet.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_eth.h"
#include "esp_eth_mac_spi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include <stdio.h>

static const char *TAG = "ethernet";
static esp_netif_t *s_netif;

static void on_ip(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    const ip_event_got_ip_t *event = data;
    ESP_LOGI(TAG, "Ethernet DHCP IP " IPSTR, IP2STR(&event->ip_info.ip));
}

esp_err_t ethernet_start(const char *hostname)
{
    const spi_bus_config_t bus = {
        .mosi_io_num = 11, .miso_io_num = 13, .sclk_io_num = 12,
        .quadwp_io_num = -1, .quadhd_io_num = -1,
        .max_transfer_sz = 1600,
    };
    spi_device_interface_config_t device = {
        .mode = 0, .clock_speed_hz = 20 * 1000 * 1000,
        .spics_io_num = 10, .queue_size = 16,
    };
    eth_w5500_config_t w5500 = ETH_W5500_DEFAULT_CONFIG(SPI2_HOST, &device);
    w5500.int_gpio_num = 9;
    eth_mac_config_t mac_config = ETH_MAC_DEFAULT_CONFIG();
    eth_phy_config_t phy_config = ETH_PHY_DEFAULT_CONFIG();
    phy_config.reset_gpio_num = 8;

    esp_err_t err = gpio_install_isr_service(0);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE)
        return err;
    err = spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO);
    if (err != ESP_OK)
        return err;

    esp_eth_mac_t *mac = esp_eth_mac_new_w5500(&w5500, &mac_config);
    esp_eth_phy_t *phy = esp_eth_phy_new_w5500(&phy_config);
    esp_eth_handle_t driver = NULL;
    esp_eth_netif_glue_handle_t glue = NULL;
    esp_netif_t *netif = NULL;
    esp_event_handler_instance_t ip_handler = NULL;
    if (!mac || !phy) {
        err = ESP_ERR_NO_MEM;
        goto failed;
    }
    esp_eth_config_t eth_config = ETH_DEFAULT_CONFIG(mac, phy);
    err = esp_eth_driver_install(&eth_config, &driver);
    if (err != ESP_OK)
        goto failed;

    uint8_t address[6];
    err = esp_read_mac(address, ESP_MAC_ETH);
    if (err == ESP_OK)
        err = esp_eth_ioctl(driver, ETH_CMD_S_MAC_ADDR, address);
    if (err != ESP_OK)
        goto failed;

    esp_netif_inherent_config_t ethernet = ESP_NETIF_INHERENT_DEFAULT_ETH();
    ethernet.route_prio = 110;
    const esp_netif_config_t netif_config = {
        .base = &ethernet, .stack = ESP_NETIF_NETSTACK_DEFAULT_ETH,
    };
    netif = esp_netif_new(&netif_config);
    glue = esp_eth_new_netif_glue(driver);
    if (!netif || !glue) {
        err = ESP_ERR_NO_MEM;
        goto failed;
    }
    err = esp_netif_set_hostname(netif, hostname);
    if (err == ESP_OK)
        err = esp_netif_attach(netif, glue);
    if (err == ESP_OK)
        err = esp_event_handler_instance_register(IP_EVENT, IP_EVENT_ETH_GOT_IP,
                                                  on_ip, NULL, &ip_handler);
    if (err == ESP_OK)
        err = esp_eth_start(driver);
    if (err == ESP_OK) {
        s_netif = netif;
        ESP_LOGI(TAG, "W5500 ready, waiting for Ethernet link and DHCP");
        return ESP_OK;
    }

failed:
    if (ip_handler)
        esp_event_handler_instance_unregister(IP_EVENT, IP_EVENT_ETH_GOT_IP, ip_handler);
    if (glue)
        esp_eth_del_netif_glue(glue);
    if (netif)
        esp_netif_destroy(netif);
    if (driver)
        esp_eth_driver_uninstall(driver);
    if (phy)
        phy->del(phy);
    if (mac)
        mac->del(mac);
    spi_bus_free(SPI2_HOST);
    return err;
}

bool ethernet_get_ip(char *buf, size_t size)
{
    esp_netif_ip_info_t ip;
    if (!s_netif || !esp_netif_is_netif_up(s_netif) ||
        esp_netif_get_ip_info(s_netif, &ip) != ESP_OK || !ip.ip.addr) {
        if (size)
            buf[0] = '\0';
        return false;
    }
    snprintf(buf, size, IPSTR, IP2STR(&ip.ip));
    return true;
}
