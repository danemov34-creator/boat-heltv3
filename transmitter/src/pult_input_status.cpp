#include "pult_input_status.h"

const char* pultInterfaceFromDriver(const char* driver_name, const bool usb_host_available) {
  if (!driver_name || !driver_name[0]) return "none";
  if (strcmp(driver_name, "web_virtual") == 0) return "mock";
  if (strcmp(driver_name, "usb_hid") == 0) return usb_host_available ? "usb_hid" : "none";
  if (strcmp(driver_name, "serial_crsf_ppm") == 0) return "uart";
  return "none";
}
