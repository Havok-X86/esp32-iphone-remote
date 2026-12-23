#pragma once
#include <Arduino.h>
#include <cstdarg>
#include <cstdio>
#include "hal/usb_serial_jtag_ll.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

// Poll the native hardware FIFO directly: no competing USB CDC ISR or driver.
class UsbConsole {
  SemaphoreHandle_t lock = nullptr;
public:
  void begin(unsigned long) {
    lock = xSemaphoreCreateMutex();
    usb_serial_jtag_ll_disable_intr_mask(USB_SERIAL_JTAG_LL_INTR_MASK);
    usb_serial_jtag_ll_clr_intsts_mask(USB_SERIAL_JTAG_LL_INTR_MASK);
  }
  int available() { return usb_serial_jtag_ll_rxfifo_data_available(); }
  int read() {
    uint8_t byte;
    return usb_serial_jtag_ll_read_rxfifo(&byte,1)==1 ? byte : -1;
  }
  void printf(const char *format, ...) {
    if (!lock || xSemaphoreTake(lock,pdMS_TO_TICKS(20)) != pdTRUE) return;
    char buffer[768];
    va_list args;va_start(args,format);
    int len=vsnprintf(buffer,sizeof(buffer),format,args);
    va_end(args);
    if (len >= int(sizeof(buffer))) len=sizeof(buffer)-1;
    const uint32_t started=millis();
    int offset=0;
    while (offset<len && uint32_t(millis()-started)<100) {
      offset += usb_serial_jtag_ll_write_txfifo(reinterpret_cast<uint8_t*>(buffer+offset),len-offset);
      usb_serial_jtag_ll_txfifo_flush();
      if (offset<len) delay(1);
    }
    usb_serial_jtag_ll_txfifo_flush();
    xSemaphoreGive(lock);
  }
  void println(const char *text) { printf("%s\n",text); }
};
