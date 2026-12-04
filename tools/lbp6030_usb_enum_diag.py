"""Add LBP6030 trace points to the pinned ESP-IDF USB enumerator."""

from pathlib import Path


TRACE_POINTS = (
    (
        "    // Allocate Configuration descriptor and set it's value to device object\n",
        """#ifdef PRINTSERVER_PROFILE_LBP6030
    const usb_device_desc_t *dev_desc = NULL;
    if (usbh_dev_get_desc(dev_hdl, &dev_desc) == ESP_OK && dev_desc != NULL) {
        ESP_LOGI(ENUM_TAG, "LBP6030 USB descriptor: VID:PID=%04x:%04x count=%u advertised=%u",
                 dev_desc->idVendor, dev_desc->idProduct,
                 dev_desc->bNumConfigurations, config_desc->bConfigurationValue);
    }
#endif
""",
    ),
    (
        "        USB_SETUP_PACKET_INIT_SET_CONFIG((usb_setup_packet_t *)transfer->data_buffer, bConfigurationValue);\n",
        """#ifdef PRINTSERVER_PROFILE_LBP6030
        ESP_LOGI(ENUM_TAG, "LBP6030 USB SET_CONFIGURATION: requested=%u", bConfigurationValue);
#endif
""",
    ),
    (
        "    if (ctrl_xfer->status != USB_TRANSFER_STATUS_COMPLETED) {\n",
        """#ifdef PRINTSERVER_PROFILE_LBP6030
    if (stage == ENUM_STAGE_CHECK_CONFIG) {
        ESP_LOGI(ENUM_TAG, "LBP6030 USB SET_CONFIGURATION: status=%d", ctrl_xfer->status);
    }
#endif
""",
    ),
)


def install(framework: Path) -> None:
    path = framework / "components" / "usb" / "enum.c"
    original = path.read_text()
    updated = original
    for anchor, trace in TRACE_POINTS:
        if updated.count(anchor) != 1:
            raise RuntimeError(f"Unsupported ESP-IDF USB source: {anchor.strip()}")
        if trace + anchor not in updated:
            updated = updated.replace(anchor, trace + anchor, 1)
    if updated != original:
        path.write_text(updated)


try:
    Import("env")
except NameError:
    import sys

    install(Path(sys.argv[1]))
else:
    install(Path(env.PioPlatform().get_package_dir("framework-espidf")))
