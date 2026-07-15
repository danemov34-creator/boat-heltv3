#pragma once

// Compile-time USB HID Host enable. Set via platformio build_flags:
//   -DENABLE_USB_HID_PULT=0  (default, stub backend)
//   -DENABLE_USB_HID_PULT=1  (real backend, env heltec_tx_usbhid)

#ifndef ENABLE_USB_HID_PULT
#define ENABLE_USB_HID_PULT 0
#endif

#ifndef USB_HID_BACKEND_STUB
#define USB_HID_BACKEND_STUB 0
#endif

#ifndef USB_HID_BACKEND_ESPUSBHOST
#define USB_HID_BACKEND_ESPUSBHOST 0
#endif

#ifndef USB_HID_BACKEND_NATIVE_IDF
#define USB_HID_BACKEND_NATIVE_IDF 0
#endif

#if ENABLE_USB_HID_PULT
#define USB_HID_PULT_COMPILED 1
#else
#define USB_HID_PULT_COMPILED 0
#endif

inline bool usbHidPultCompiled() { return USB_HID_PULT_COMPILED != 0; }

inline const char* usbHidImplementationName() {
#if !ENABLE_USB_HID_PULT || USB_HID_BACKEND_STUB
  return "stub";
#elif USB_HID_BACKEND_ESPUSBHOST
  return "espusbhost1";
#elif USB_HID_BACKEND_NATIVE_IDF
  return "native_idf";
#else
  return "unknown";
#endif
}

inline const char* usbHidBackendSelectedName() {
#if USB_HID_BACKEND_ESPUSBHOST
  return "espusbhost";
#elif USB_HID_BACKEND_NATIVE_IDF
  return "native_idf";
#else
  return "stub";
#endif
}

#ifndef USB_HID_BUILD_ENV_NAME
#define USB_HID_BUILD_ENV_NAME "heltec_tx"
#endif

#ifndef DEFAULT_PULT_DRIVER_USB_HID
#define DEFAULT_PULT_DRIVER_USB_HID 0
#endif

inline const char* usbHidBackendEnvName() { return USB_HID_BUILD_ENV_NAME; }

inline bool defaultPultDriverUsbHid() { return DEFAULT_PULT_DRIVER_USB_HID != 0; }
