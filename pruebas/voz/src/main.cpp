#include <Arduino.h>
#include <BluetoothA2DPSource.h>
extern const int16_t samples[] asm("_binary_voice_raw_start");
extern const int16_t stopSamples[] asm("_binary_voice_raw_end");
BluetoothA2DPSource bt;
char target[13]={};
volatile bool armed=false,ready=false,finished=false;
volatile int32_t pos=-44100;
bool choose(const char *name,esp_bd_addr_t addr,int rssi){
  char id[13];
  for(int i=0;i<6;i++) sprintf(id+2*i,"%02X",addr[i]);
  Serial.printf("FOUND %s %d %s\n",id,rssi,name);
  return armed && !strcmp(id,target);
}
int32_t audio(Frame *f,int32_t count){
 if(!f || count<=0)return 0;
 int32_t p=pos;
 const int32_t end=(stopSamples-samples)*2;
 for(int i=0;i<count;i++){
  int16_t v=0;
  if(ready && p<end+44100){
   if(p>=0 && p<end)v=samples[p/2]/2;
   p++;
  }
  f[i].channel1=v; f[i].channel2=v;
 }
 pos=p;
 if(p>=end+44100)finished=true;
 return count;
}
void setup(){
 Serial.begin(115200);
 delay(500);
 Serial.println("TOCA BT");
 bt.set_auto_reconnect(false);
 bt.set_valid_cod_service(0xffff);
 bt.set_discovery_mode_callback([](esp_bt_gap_discovery_state_t state){Serial.printf("SCAN %d\n",state);});
 bt.set_local_name("Tocadiscos");
 bt.set_ssid_callback(choose);
 bt.set_data_callback_in_frames(audio);
 bt.set_on_connection_state_changed([](esp_a2d_connection_state_t s,void*){Serial.printf("LINK %d\n",s);});
 bt.set_on_audio_state_changed([](esp_a2d_audio_state_t s,void*){ready=s==ESP_A2D_AUDIO_STATE_STARTED;Serial.printf("AUDIO %d\n",s);});
 bt.start();
}
void loop(){
 if(Serial.available()){
  String cmd=Serial.readStringUntil('\n');cmd.trim();
  if(cmd.length()==12 && !armed){
   cmd.toCharArray(target,13);armed=true;Serial.println("SELECTED");
  }
 }
 if(finished && armed){
  armed=false; Serial.println("END VOICE");delay(700);bt.disconnect();
 }
 static uint32_t last=0;
 if(millis()-last>4000){last=millis();Serial.printf("POS %ld\n",(long)pos);}
 delay(30);
}
