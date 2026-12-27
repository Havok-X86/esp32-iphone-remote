#pragma once
#include <Arduino.h>
#include "KeyHold.h"
#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "soc/io_mux_reg.h"
#include "PanelConfig.h"
#include "PanelModel.h"
#include "PanelProtocol.h"
#include "VolumeKnob.h"
#include "UsbConsole.h"
#include "LampEffects.h"
#include "LampOutput.h"

class PanelController {
  PanelPinConfig pins_;
  PanelModel model_;
  bool hardwareReady_=false,simulation_=false;
  const char *hardwareError_="disabled";
  std::array<bool,3> leds_{{true,true,true}};  // steady white backlight by default
  bool callAlert_=false,blinkPhase_=true,knobEnabled_=true;
  uint8_t pressedMask_=0,holdToModule_=0;
  KeyHold keys_;
  bool pauseHeld_=false,pauseHold_=false;  // SW2 held for kUpdateHoldMs
  uint32_t pauseSince_=0;
  static constexpr uint32_t kUpdateHoldMs=5000;
  // Backlight under each key: SW1(next)->LED3, SW2(pause)->LED2, SW3(prev)->LED1.
  static constexpr std::array<uint8_t,3> kSwitchLed{{2,1,0}};
  std::array<uint32_t,3> fadeStart_{};
  std::array<bool,3> fading_{};
  std::array<int,3> shown_{{-1,-1,-1}};  // last written level
  VolumeKnob knob_;
  LampEffects lamps_;
  VolumeGauge gauge_;
  int gaugeLevel_=-1;  // last knob level seen
  bool connected_=false,phoneReady_=false,knobToRadio_=false;
  // Live view for the PC emulator: streams only while the PC keeps asking.
  UsbConsole *live_=nullptr;
  uint32_t liveAsked_=0,liveSent_=0;
  uint8_t simulatedMask_=0;
  uint16_t simulatedAdc_=0;
  uint32_t lastSample_=0,lastBlink_=0,eventCount_=0;

  bool gpioAllowed(int pin,bool output) const {
    if (pin==USB_INT_PHY0_DM_GPIO_NUM || pin==USB_INT_PHY0_DP_GPIO_NUM) return false;
    return output?GPIO_IS_VALID_OUTPUT_GPIO(pin):GPIO_IS_VALID_GPIO(pin);
  }
  void writeAllLeds() { gauge_.update(millis(),VolumeKnob::levels);for (size_t i=0;i<leds_.size();++i) writeLed(i); }
  void writeLed(size_t index) {
    if (!hardwareReady_) return;
    const uint32_t now=millis();
    uint8_t level=leds_[index]?255:0;
    if (callAlert_) level=blinkPhase_?255:0;
    else if (lamps_.active()) level=lamps_.level(index,now);
    else if (gauge_.active()) level=gauge_.level(index);
    else if (fading_[index]) level=PressFade::level(now-fadeStart_[index]);
    if (int(level)==shown_[index]) return;
    shown_[index]=level;lampWrite(pins_,index,level);
  }
  void sendLive(uint32_t now) {
    if (!live_ || uint32_t(now-liveSent_)<50) return;
    if (uint32_t(now-liveAsked_)>=3000) {live_=nullptr;return;}
    liveSent_=now;
    const uint8_t mask=model_.switchMask();  // keys left to right: SW3, SW2, SW1
    live_->printf("{\"type\":\"live\",\"keys\":[%d,%d,%d],\"lamps\":[%d,%d,%d],\"pot\":%u,\"level\":%d,\"lamp_mode\":\"%s\",\"linked\":%s,\"phone\":%s,\"module\":%s,\"uptime_ms\":%lu}\n",
      (mask>>2)&1,(mask>>1)&1,mask&1,shown_[0],shown_[1],shown_[2],model_.potFiltered(),knob_.level(),gauge_.active()?"volume":lamps_.name(),
      connected_?"true":"false",phoneReady_?"true":"false",knobToRadio_?"true":"false",(unsigned long)now);
  }
public:
  explicit PanelController(const PanelPinConfig &pins=kPanelPins):pins_(pins) {}
  void begin() {
    // Validate everything before touching any GPIO. Defaults touch none.
    if (!pins_.enabled) return;
    if (!pins_.pinMapConfirmed) {hardwareError_="pin_map_not_confirmed";return;}
    if (!pinMapCompleteAndUnique(pins_)) {hardwareError_="invalid_or_duplicate_pins";return;}
    for (auto pin:pins_.switchPins) if (!gpioAllowed(pin,false)) {hardwareError_="invalid_input_or_usb_pin";return;}
    for (auto pin:pins_.ledPins) if (!gpioAllowed(pin,true)) {hardwareError_="invalid_output_or_usb_pin";return;}
    adc_unit_t unit;adc_channel_t channel;
    if (!gpioAllowed(pins_.potPin,false) || adc_oneshot_io_to_channel(pins_.potPin,&unit,&channel)!=ESP_OK) {
      hardwareError_="invalid_adc_pin";return;
    }
    for (auto pin:pins_.switchPins) pinMode(pin,pins_.switchesActiveLow?INPUT_PULLUP:INPUT_PULLDOWN);
    for (auto pin:pins_.ledPins) {
      gpio_set_level(gpio_num_t(pin),pins_.ledsActiveHigh?0:1);
      pinMode(pin,OUTPUT);
    }
    analogReadResolution(12);
    analogSetPinAttenuation(pins_.potPin,ADC_11db);
    if (!lampsAttach(pins_)) {hardwareError_="lamp_pwm_failed";return;}
    hardwareReady_=true;hardwareError_="none";
    writeAllLeds();
  }
  void snapshot(UsbConsole &out) const {
    const uint8_t mask=model_.switchMask();
    out.printf("{\"type\":\"panel\",\"hardware_enabled\":%s,\"hardware_error\":\"%s\",\"simulation\":%s,\"initialized\":%s,\"switches\":[%s,%s,%s],\"leds\":[%s,%s,%s],\"pot_raw\":%u,\"pot_filtered\":%u,\"pot_percent\":%u,\"event_count\":%lu,\"lamp_mode\":\"%s\",\"call_alert\":%s,\"knob_enabled\":%s,\"knob_level\":%d,\"knob_pending\":%d,\"switch_pins\":[%d,%d,%d],\"led_pins\":[%d,%d,%d],\"pot_pin\":%d}\n",
      hardwareReady_?"true":"false",hardwareError_,simulation_?"true":"false",model_.initialized()?"true":"false",
      (mask&1)?"true":"false",(mask&2)?"true":"false",(mask&4)?"true":"false",
      leds_[0]?"true":"false",leds_[1]?"true":"false",leds_[2]?"true":"false",model_.potRaw(),model_.potFiltered(),model_.potPercent(),
      (unsigned long)eventCount_,lamps_.name(),callAlert_?"true":"false",knobEnabled_?"true":"false",knob_.level(),knob_.pending(),pins_.switchPins[0],pins_.switchPins[1],pins_.switchPins[2],pins_.ledPins[0],pins_.ledPins[1],pins_.ledPins[2],pins_.potPin);
  }
  bool handle(const char *line,UsbConsole &out) {
    const auto command=parsePanelCommand(line);
    if (command.kind==PanelCommandKind::NotPanel) return false;
    if (command.kind==PanelCommandKind::Error) {out.println("{\"type\":\"error\",\"error\":\"invalid_panel_command\"}");return true;}
    if (command.kind==PanelCommandKind::Sim) {
      if (!simulation_) { model_=PanelModel();keys_.reset(); }
      simulation_=true;simulatedMask_=uint8_t(command.first);simulatedAdc_=command.second;
    } else if (command.kind==PanelCommandKind::SimOff) {
      simulation_=false;model_=PanelModel();keys_.reset();
    } else if (command.kind==PanelCommandKind::Call) {
      callAlert_=command.first!=0;blinkPhase_=true;writeAllLeds();
    } else if (command.kind==PanelCommandKind::Knob) {
      knobEnabled_=command.first!=0;knob_.reset();
    } else if (command.kind==PanelCommandKind::Led) {
      const size_t index=command.first-1;
      leds_[index]=command.second!=0;writeLed(index);
    }
    snapshot(out);return true;
  }
  void setCallAlert(bool on) { if (on!=callAlert_) {callAlert_=on;blinkPhase_=true;writeAllLeds();} }
  bool firstKeyDown() const { return hardwareReady_ && digitalRead(pins_.switchPins[2])==(pins_.switchesActiveLow?LOW:HIGH); }
  // Waits while lamp effects keep running.
  void wait(uint32_t ms) { for (const uint32_t start=millis();uint32_t(millis()-start)<ms;delay(4)) { writeAllLeds();sendLive(millis()); } }
  // Blocking confirmation of a phone reset: ten fast flashes.
  void flashAll() {
    if (!hardwareReady_) return;
    for (int n=0;n<20;++n) { for (size_t i=0;i<3;++i) lampWrite(pins_,i,n%2?0:255);delay(80); }
    shown_.fill(-1);writeAllLeds();
  }
  void setConnected(bool connected) { connected_=connected; }
  void setPhoneReady(bool ready) { phoneReady_=ready; }
  void setKnobToRadio(bool radio) { knobToRadio_=radio; }
  void askLive(UsbConsole &out) { live_=&out;liveAsked_=millis(); }
  bool knobEnabled() const { return knobEnabled_; }
  // Measured on the soldered B100K: full right reads ~3232, not 4095.
  static constexpr uint32_t kKnobAdcFull=3200;
  static uint16_t scaleKnob(uint16_t adc) { const uint32_t v=uint32_t(adc)*4095u/kKnobAdcFull;return uint16_t(4095-(v>4095?4095:v)); } // inverted per user
  // Returns 1-based switch number pressed since last call (lowest first), 0 if none.
  int takePressedSwitch() { for (int i=0;i<3;++i) if (pressedMask_&(1u<<i)) {pressedMask_&=uint8_t(~(1u<<i));return i+1;} return 0; }
  int takeClick() { return keys_.takeClick(); }
  int heldSwitch() const { return keys_.held(); }
  void setHoldToModule(uint8_t mask) { holdToModule_=mask; }  // bit per switch
  // A soft dip of the key backlight = press registered; never disturbs the idle animation.
  void confirmSwitch(int sw) { if (sw<1||sw>3||lamps_.active()) return; gauge_.cancel();const uint8_t led=kSwitchLed[sw-1];const uint32_t now=millis();fadeStart_[led]=now-(fading_[led]?PressFade::restart(now-fadeStart_[led]):0);fading_[led]=true; }
  bool takePauseHold() { const bool held=pauseHold_;pauseHold_=false;return held; }
  int knobLevel() const { return knob_.level(); }
  bool knobReady() const { return knobEnabled_ && knob_.initialized(); }
  int takeVolumeStep() { return knobEnabled_?knob_.take():0; }
  void dropVolumeSteps() { knob_.dropPending(); }
  void tick(uint32_t now,UsbConsole &out) {
    if (lamps_.update(connected_,now)) gauge_.cancel();
    if (callAlert_ && uint32_t(now-lastBlink_)>=400) {lastBlink_=now;blinkPhase_=!blinkPhase_;writeAllLeds();}
    for (size_t i=0;i<fading_.size();++i) if (fading_[i] && uint32_t(now-fadeStart_[i])>=PressFade::durationMs) fading_[i]=false;
    writeAllLeds();sendLive(now);
    if ((!hardwareReady_&&!simulation_) || uint32_t(now-lastSample_)<5) return;
    lastSample_=now;
    uint8_t mask=simulatedMask_;
    uint16_t adc=simulatedAdc_;
    if (!simulation_) {
      mask=0;
      for (size_t i=0;i<3;++i) {
        const bool active=digitalRead(pins_.switchPins[i])==(pins_.switchesActiveLow?LOW:HIGH);
        if (active) mask|=uint8_t(1u<<i);
      }
      adc=uint16_t(analogRead(pins_.potPin));
    }
    const auto events=model_.update(mask,adc,now);
    if (pauseHeld_ && (mask&2) && uint32_t(now-pauseSince_)>=kUpdateHoldMs) {pauseHeld_=false;pauseHold_=true;}
    if (knobEnabled_ && model_.initialized()) {
      knob_.update(scaleKnob(model_.potFiltered()));
      // The first reading after power-on is only a reference.
      if (gaugeLevel_>=0 && gaugeLevel_!=knob_.level() && !lamps_.active()) gauge_.show(knob_.level(),now);
      gaugeLevel_=knob_.level();
    }
    for (size_t i=0;i<events.count;++i) {
      const auto &event=events.events[i];++eventCount_;
      if (event.kind==PanelEventKind::Switch && event.channel==1) {pauseHeld_=event.value!=0;pauseSince_=now;}
      if (event.kind==PanelEventKind::Switch && event.value) {
        pressedMask_|=uint8_t(1u<<event.channel);
      }
      if (event.kind==PanelEventKind::Switch) keys_.change(event.channel+1,event.value!=0,now);
      out.printf("{\"type\":\"panel_event\",\"source\":\"%s\",\"kind\":\"%s\",\"channel\":%u,\"value\":%u,\"count\":%lu}\n",
        simulation_?"simulation":"gpio",event.kind==PanelEventKind::Switch?"switch":"pot",event.kind==PanelEventKind::Switch?event.channel+1:0,event.value,(unsigned long)eventCount_);
    }
    keys_.update(now,holdToModule_);
  }
};
