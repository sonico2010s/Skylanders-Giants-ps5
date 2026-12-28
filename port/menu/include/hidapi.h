// No HID library on the console: every search finds nothing. A real portal is
// handled by boot/ps5_portal.cpp instead.
#pragma once
#include <stddef.h>
#include <wchar.h>
typedef struct hid_device_ hid_device;
struct hid_device_info {
  char* path;
  unsigned short vendor_id, product_id;
  wchar_t* serial_number;
  unsigned short release_number;
  wchar_t* manufacturer_string;
  wchar_t* product_string;
  unsigned short usage_page, usage;
  int interface_number;
  struct hid_device_info* next;
};
inline int hid_init() { return 0; }
inline int hid_exit() { return 0; }
inline hid_device_info* hid_enumerate(unsigned short, unsigned short) { return nullptr; }
inline void hid_free_enumeration(hid_device_info*) {}
inline hid_device* hid_open(unsigned short, unsigned short, const wchar_t*) { return nullptr; }
inline hid_device* hid_open_path(const char*) { return nullptr; }
inline void hid_close(hid_device*) {}
inline int hid_read_timeout(hid_device*, unsigned char*, size_t, int) { return -1; }
inline int hid_write(hid_device*, const unsigned char*, size_t) { return -1; }
inline int hid_send_output_report(hid_device*, const unsigned char*, size_t) { return -1; }
inline const wchar_t* hid_error(hid_device*) { return L"no HID"; }
inline hid_device_info* hid_get_device_info(hid_device*) { return nullptr; }
