/* Link-time only: the names a title imports from the console's USB library.
 * The bodies never reach the console; the loader binds the real ones. */
#define STUB(name) void name(void) {}
STUB(sceUsbdInit)
STUB(sceUsbdGetDeviceList)
STUB(sceUsbdFreeDeviceList)
STUB(sceUsbdGetDeviceDescriptor)
STUB(sceUsbdGetActiveConfigDescriptor)
STUB(sceUsbdFreeConfigDescriptor)
STUB(sceUsbdOpen)
STUB(sceUsbdClose)
STUB(sceUsbdKernelDriverActive)
STUB(sceUsbdDetachKernelDriver)
STUB(sceUsbdClaimInterface)
STUB(sceUsbdReleaseInterface)
STUB(sceUsbdControlTransfer)
STUB(sceUsbdInterruptTransfer)
