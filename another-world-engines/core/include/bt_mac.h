#pragma once

// ==============================================================================
// Bluetooth Audio Target Device Configuration (include/bt_mac.h)
// ==============================================================================
// Set your Bluetooth speaker or headphones MAC address below for instant,
// direct auto-pairing without needing scan/discovery delays.
//
// ------------------------------------------------------------------------------
// How to find your Bluetooth speaker / headphone MAC address:
// ------------------------------------------------------------------------------
// 1. Android: Settings -> Connected Devices -> Tap gear icon next to your device -> View MAC.
// 2. iOS / Android App: Install the free 'nRF Connect' or 'LightBlue' app, scan devices,
//    and copy the 6-byte MAC address (format: XX:XX:XX:XX:XX:XX).
// 3. Linux: Run 'bluetoothctl devices' in your terminal.
// 4. Windows: Device Manager -> Bluetooth -> Device Properties -> Details -> Bluetooth Address.
//
// ------------------------------------------------------------------------------
// Configuration:
// ------------------------------------------------------------------------------
// To target your speaker directly, uncomment the define below and insert its 6 hex bytes:
//
// #define BT_AUDIO_TARGET_MAC     { 0x0F, 0xD5, 0x6E, 0xBB, 0x52, 0x6F }
//
// Note: If BT_AUDIO_TARGET_MAC is commented out, the ESP32 will auto-connect to the
// first discoverable Bluetooth audio receiver in pairing mode.
