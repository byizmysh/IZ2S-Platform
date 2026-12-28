// libounce USB device transport. Only the worker owns descriptors and URBs.
// The menu observes a small snapshot and can interrupt even a pending read.
#include "mtp-wire.h"
#include <malloc.h>
#include <errno.h>
#include <sys/stat.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>

static Thread worker;
static bool started;
static atomic_bool stop, finished;
static Mutex guard;
static IzUsbStatus status;
static UsbDsInterface *iface;
static UsbDsEndpoint *rx, *tx, *interrupt_in;
static MtpWire wire;
static uint8_t *control;
static bool lost;
static uint64_t begin;
static const char *stage;
static bool uploaded;

// One bounded record per attempt, with no user paths or transfer contents.
static void record_result(const char *step, Result rc) {
  FILE *f = fopen("sdmc:/iz2s/mtp-status.txt", "w");
  if (!f) return;
  fprintf(f, "build=0.7.0 step=%s result=%08X\n", step, (unsigned)rc);
  fclose(f);
}
static void progress(unsigned phase, const char *name, uint64_t bytes,
                     uint64_t total) {
  mutexLock(&guard);
  if (status.phase != phase || bytes < status.bytes)
    begin = armGetSystemTick();
  uint64_t elapsed = armTicksToNs(armGetSystemTick() - begin);
  status = (IzUsbStatus){.phase = phase, .bytes = bytes, .total = total};
  if (elapsed > 100000000)
    status.rate = (uint64_t)(bytes * (1000000000.0 / elapsed));
  if (name)
    snprintf(status.name, sizeof status.name, "%.93s", name);
  mutexUnlock(&guard);
}
static void failure(Result rc) {
  mutexLock(&guard);
  status = (IzUsbStatus){.phase = MTP_FAILED, .error = rc, .stage = stage};
  mutexUnlock(&guard);
  record_result(stage, rc);
}
#define TRY(expr)                                                              \
  do {                                                                         \
    Result result_ = (expr);                                                   \
    if (R_FAILED(result_))                                                     \
      return result_;                                                          \
  } while (0)
static Result setup(void) {
  u8 language, maker, model, serial, label;
  const u16 lang = 0x0409;
  stage = "USB language";
  TRY(usbDsAddUsbLanguageStringDescriptor(&language, &lang, 1));
  stage = "USB strings";
  TRY(usbDsAddUsbStringDescriptor(&maker, "IZMYSH"));
  TRY(usbDsAddUsbStringDescriptor(&model, "IZ2S MTP"));
  TRY(usbDsAddUsbStringDescriptor(&serial, "495A325300000070"));
  TRY(usbDsAddUsbStringDescriptor(&label, "MTP"));

  struct usb_device_descriptor dev = {18, 1, 0x0200, 0, 0, 0, 64, 0x1209,
                                      0x0001, 0x0070, maker, model, serial, 1};
  stage = "USB 2 descriptor";
  TRY(usbDsSetUsbDeviceDescriptor(UsbDeviceSpeed_High, &dev));
  dev.bcdUSB = 0x0110;
  TRY(usbDsSetUsbDeviceDescriptor(UsbDeviceSpeed_Full, &dev));
  // SuperSpeed is optional. Do not advertise endpoints for a rejected mode.
  const u8 bos[] = {5, 15, 22, 0, 2, 7, 16, 2, 2, 0, 0, 0,
                    10, 16, 3, 0, 14, 0, 1, 10, 0, 0};
  dev.bcdUSB = 0x0300;
  dev.bMaxPacketSize0 = 9;
  bool super = R_SUCCEEDED(usbDsSetBinaryObjectStore(bos, sizeof bos)) &&
               R_SUCCEEDED(usbDsSetUsbDeviceDescriptor(UsbDeviceSpeed_Super, &dev));
  stage = "USB interface";
  TRY(usbDsRegisterInterface(&iface));
  const u8 index = iface->interface_index;
  if (index > 13) return 0x703;
  struct usb_interface_descriptor intf = {9, 4, index, 0, 3, 6, 1, 1, label};
  struct usb_endpoint_descriptor ep[3] = {{7, 5, 0x81 + index, 2, 64, 0},
                                          {7, 5, 1 + index, 2, 64, 0},
                                          {7, 5, 0x82 + index, 3, 28, 6}};
  const UsbDeviceSpeed speeds[] = {UsbDeviceSpeed_Full, UsbDeviceSpeed_High, UsbDeviceSpeed_Super};
  for (unsigned n = 0; n < (super ? 3u : 2u); n++) {
    UsbDeviceSpeed speed = speeds[n];
    stage = n == 2 ? "USB 3 config" : "USB 2 config";
    ep[0].wMaxPacketSize = ep[1].wMaxPacketSize = n == 2 ? 1024 : n == 1 ? 512 : 64;
    TRY(usbDsInterface_AppendConfigurationData(iface, speed, &intf, 9));
    for (unsigned i = 0; i < 3; i++) {
      TRY(usbDsInterface_AppendConfigurationData(iface, speed, &ep[i], 7));
      if (n == 2) {
        struct usb_ss_endpoint_companion_descriptor ext = {6, 0x30, 0, 0, i == 2 ? 28 : 0};
        TRY(usbDsInterface_AppendConfigurationData(iface, speed, &ext, 6));
      }
    }
  }
  stage = "USB bulk IN";
  TRY(usbDsInterface_RegisterEndpoint(iface, &tx, ep[0].bEndpointAddress));
  stage = "USB bulk OUT";
  TRY(usbDsInterface_RegisterEndpoint(iface, &rx, ep[1].bEndpointAddress));
  stage = "USB events";
  TRY(usbDsInterface_RegisterEndpoint(iface, &interrupt_in, ep[2].bEndpointAddress));
  stage = "Enable interface";
  TRY(usbDsInterface_EnableInterface(iface));
  stage = "Enable USB";
  return usbDsEnable();
}
static bool cancelled(void) { return atomic_load(&stop) || lost; }
static Result control_io(bool input, unsigned n) {
  u32 id;
  // Switch 2 exposes no CtrlIn/Out completion events or report commands.
  // Keep both page-aligned buffers alive until the interface is closed.
  return input ? usbDsInterface_CtrlInPostBufferAsync(iface, control, n, &id)
               : usbDsInterface_CtrlOutPostBufferAsync(iface, control + 4096, n,
                                                       &id);
}
static bool handle_control(void) {
  if (R_FAILED(eventWait(&iface->SetupEvent, 0)))
    return true;
  eventClear(&iface->SetupEvent);
  struct usb_control_setup req = {0};
  if (R_FAILED(usbDsInterface_GetSetupPacket(iface, &req, sizeof req)))
    return false;
  if (req.bmRequestType == 0xa1 && req.bRequest == 0x67 && req.wLength >= 4) {
    memcpy(control, "\x04\x00\x01\x20", 4);
    return R_SUCCEEDED(control_io(true, 4)) &&
           R_SUCCEEDED(control_io(false, 0));
  }
  if (req.bmRequestType == 0x21 && req.bRequest == 0x64 && req.wLength == 6) {
    if (R_SUCCEEDED(control_io(false, 6)))
      control_io(true, 0);
    return false;
  }
  if (req.bmRequestType == 0x21 && req.bRequest == 0x66 && !req.wLength) {
    control_io(true, 0);
    return false;
  }
  usbDsInterface_StallCtrl(iface);
  return true;
}
static int bulk(UsbDsEndpoint *ep, size_t length) {
  if (cancelled() || !handle_control())
    return -1;
  u32 id, done = 0;
  UsbDsReportData report;
  if (R_FAILED(usbDsEndpoint_PostBufferAsync(ep, wire.buffer, length, &id)))
    return -1;
  while (!cancelled()) {
    Result rc = eventWait(&ep->CompletionEvent, 50000000);
    if (R_SUCCEEDED(rc)) {
      eventClear(&ep->CompletionEvent);
      if (R_FAILED(usbDsEndpoint_GetReportData(ep, &report)) ||
          R_FAILED(usbDsParseReportData(&report, id, NULL, &done)) ||
          done > length)
        return -1;
      return done;
    }
    UsbState state;
    if (rc != KERNELRESULT(TimedOut) || R_FAILED(usbDsGetState(&state)) ||
        (state != UsbState_Configured && state != UsbState_Suspended) ||
        !handle_control())
      break;
  }
  lost = true;
  usbDsEndpoint_Cancel(ep);
  if (R_SUCCEEDED(eventWait(&ep->CompletionEvent, 250000000))) {
    eventClear(&ep->CompletionEvent);
    usbDsEndpoint_GetReportData(ep, &report);
  }
  return -1;
}
static int receive(size_t n) { return bulk(rx, n); }
static bool send_bulk(size_t n, bool end) {
  // Keep full-sized intermediate chunks contiguous. Only a completed
  // transfer of an integral number of packets needs a terminating ZLP.
  bool zlp = end && n % wire.packet == 0;
  bool automatic = zlp && R_SUCCEEDED(usbDsEndpoint_SetZlt(tx, true));
  bool sent = bulk(tx, n) == (int)n;
  if (automatic && R_FAILED(usbDsEndpoint_SetZlt(tx, false)))
    return false;
  return sent && (!zlp || automatic || bulk(tx, 0) == 0);
}
static bool space(uint64_t *total, uint64_t *available) {
  FsFileSystem *fs = fsdevGetDeviceFileSystem("sdmc");
  s64 size = 0, room = 0;
  if (!fs || R_FAILED(fsFsGetTotalSpace(fs, "/", &size)) ||
      R_FAILED(fsFsGetFreeSpace(fs, "/", &room)) || size < 0 || room < 0)
    return false;
  *total = size;
  *available = room;
  return true;
}
static bool publish(const char *temp, const char *path) {
  FsFileSystem *fs = fsdevGetDeviceFileSystem("sdmc");
  if (!fs || R_FAILED(fsFsRenameFile(fs, temp + 5, path + 5))) return false;
  uploaded = true;
  return R_SUCCEEDED(fsdevCommitDevice("sdmc"));
}
static void serve(void *arg) {
  (void)arg;
  stage = "USB buffers";
  wire = (MtpWire){memalign(4096, MTP_BLOCK),
                   512,
                   receive,
                   send_bulk,
                   cancelled,
                   progress,
                   space,
                   publish};
  control = memalign(4096, 8192);
  Result rc = 0;
  if (!wire.buffer || !control) {
    rc = 0x701;
    goto done;
  }
  for (unsigned destination = MTP_GAMES; destination < MTP_DEST_COUNT; destination++) {
    stage = "SD folder";
    const char *root = iz_usb_root(destination);
    struct stat st;
    if (lstat(root, &st) && (errno != ENOENT || mkdir(root, 0777) || lstat(root, &st))) {
      rc = errno;
      goto done;
    }
    if (!S_ISDIR(st.st_mode)) {
      rc = ENOTDIR;
      goto done;
    }
  }
  stage = "Open usb:ds";
  rc = usbDsInitialize();
  if (R_FAILED(rc))
    goto done;
  rc = setup();
  if (R_SUCCEEDED(rc)) {
    stage = "USB state";
    record_result("waiting", 0);
    progress(MTP_WAIT, NULL, 0, 0);
    while (!atomic_load(&stop)) {
      UsbState state;
      rc = usbDsGetState(&state);
      if (R_FAILED(rc))
        break;
      if (state != UsbState_Configured) {
        svcSleepThread(50000000);
        continue;
      }
      UsbDeviceSpeed speed;
      stage = "USB speed";
      rc = usbDsGetSpeed(&speed);
      if (R_FAILED(rc))
        break;
      wire.packet = speed == UsbDeviceSpeed_Super  ? 1024
                    : speed == UsbDeviceSpeed_High ? 512
                                                   : 64;
      lost = false;
      stage = "MTP session";
      record_result("connected", 0);
      progress(MTP_ON, NULL, 0, 0);
      if (!iz_mtp_session(&wire)) {
        rc = 0x702;
        break;
      }
      if (atomic_load(&stop))
        break;
      // Tear down the connection before reusing endpoint buffers after a
      // reset, cancellation or host disconnect. Restart explicitly with Y.
      break;
    }
    usbDsDisable();
  }
  usbDsExit();
done:
  free(wire.buffer);
  free(control);
  if (R_FAILED(rc) && !atomic_load(&stop))
    failure(rc);
  else
    progress(MTP_OFF, NULL, 0, 0);
  atomic_store(&finished, true);
}
static void join_worker(void) {
  threadWaitForExit(&worker);
  threadClose(&worker);
  started = false;
  extern void iz_ounce_apps_invalidate(void);
  if (uploaded) iz_ounce_apps_invalidate();
}
void iz_usb_request(bool enable) {
  if (!enable) {
    atomic_store(&stop, true);
    return;
  }
  if (started)
    return;
  uploaded = false;
  stage = "USB worker";
  progress(MTP_STARTING, NULL, 0, 0);
  atomic_store(&finished, false);
  atomic_store(&stop, false);
  Result rc = threadCreate(&worker, serve, NULL, NULL, 128 * 1024, 0x2c, -2);
  if (R_SUCCEEDED(rc)) {
    rc = threadStart(&worker);
    if (R_FAILED(rc))
      threadClose(&worker);
  }
  if (R_FAILED(rc))
    failure(rc);
  else
    started = true;
}
void iz_usb_poll(IzUsbStatus *out) {
  if (started && atomic_load(&finished))
    join_worker();
  mutexLock(&guard);
  *out = status;
  mutexUnlock(&guard);
  if (started && (atomic_load(&stop) || out->phase == MTP_OFF))
    out->phase = MTP_STOPPING;
}
void iz_usb_shutdown(void) {
  if (started) {
    iz_usb_request(false);
    join_worker();
  }
}
