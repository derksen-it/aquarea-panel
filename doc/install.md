# Install or update panel firmware

[Heisha Panel](../README.md)

**Public firmware downloads are planned.** If your panel already runs Heisha
Panel, go straight to [first setup](setup.md) or [update over Wi-Fi](#update-over-wi-fi).
If you have a new board and want to install it today, follow the
[build and USB guide](build.md).

## Choose the right file

Check the [board model and revision](../README.md#choose-your-board) before
installing anything. The P4 build supports revision 1.x with the ST7703
display controller. The S3 and P4 use different firmware.

| Board | Application file for Wi-Fi updates |
| --- | --- |
| Waveshare ESP32-P4-WIFI6-Touch-LCD-4B | `heisha_panel.bin` |
| Waveshare ESP32-S3-Touch-LCD-4B | `heisha_panel_s3.bin` |

## First installation over USB

A new board needs a matching bootloader, partition table, OTA selection data
and application. The same applies to [older USB-only S3 installations](s3.md#s3-ota-partition-layout).
The application file alone cannot prepare the board for wireless updates.
Until a complete installation package is available, use the
[USB installation instructions](build.md#install-on-your-board-over-usb)
after building from source.

## Update over Wi-Fi

Use a trusted local network. The update page has no password. You only need
a browser and the matching application file for this step.

1. Find the panel's IP address in its Wi-Fi settings or your router's device list.
   The serial log also shows `Update page: http://.../`.
2. On the same network, open the panel address in a browser, for example
   `http://192.168.1.50/`. Note the current version and slot (`ota_0` or `ota_1`).
3. Wait until the page is ready. Select the matching application file from
   the table above and click **Install update**. Never upload the bootloader
   or partition table here.
4. Keep power connected. The panel validates the chip and project, writes
   the inactive slot and restarts.
5. Reopen the page. Wait for readiness and check that the active slot changed.
   The version can stay the same between builds. [Check both connections](setup.md#check-the-connection)
   and the current heating state.

If the upload is interrupted, check the active slot and readiness before
retrying. An unsuccessful startup can return the panel to the previous
confirmed firmware. For command-line uploads, see [Deployment](deployment.md).
