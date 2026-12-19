#include <Arduino.h>
#include <BluetoothA2DPSource.h>
#include <freertos/stream_buffer.h>
#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#include "minimp3.h"
extern const uint8_t a[] asm("_binary_track2_mp3_start"), ae[] asm("_binary_track2_mp3_end");
extern const uint8_t b[] asm("_binary_track3_mp3_start"), be[] asm("_binary_track3_mp3_end");
BluetoothA2DPSource bt;
char target[13]={};
volatile bool armed=false,ready=false,finished=false,eof=false;
volatile int32_t pos=0,under=0;
StreamBufferHandle_t fifo;
mp3dec_t decoder;
int16_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
bool choose(const char *name,esp_bd_addr_t addr,int rssi){
  char id[13];
  for(int i=0;i<6;i++) sprintf(id+2*i,"%02X",addr[i]);
  if(*name)Serial.printf("FOUND %s %d %s\n",id,rssi,name);
  return armed && !strcmp(id,target);
}
void feed(int16_t *samples,size_t n){
 auto p=(uint8_t*)samples;
 size_t left=n*2;
 while(left){size_t w=xStreamBufferSend(fifo,p,left,portMAX_DELAY);p+=w;left-=w;}
}
void silence(){
 memset(pcm,0,sizeof(pcm));
 for(int i=0;i<22;i++)feed(pcm,1000);
}
void play(const uint8_t *p,const uint8_t *end,bool excerpt){
 mp3dec_init(&decoder);
 int total=0;
 while(p<end){
  mp3dec_frame_info_t info={};
  int n=mp3dec_decode_frame(&decoder,p,end-p,pcm,&info);
  if(info.frame_bytes<=0)break;
  p+=info.frame_bytes;
  if(!n)continue;
  if(info.channels!=1||info.hz!=22050){Serial.println("BAD FORMAT");break;}
  if(excerpt){
   int rem=15*22050-total;
   if(n>rem)n=rem;
   for(int i=0;i<n;i++)if(rem-i<11025)pcm[i]=int32_t(pcm[i])*(rem-i)/11025;
  }
  feed(pcm,n);total+=n;
  if(excerpt && total>=15*22050)break;
 }
 Serial.printf("DECODED %d samples\n",total);
}
void producer(void *arg){
 int mode=(intptr_t)arg;
 silence();
 play(a,ae,mode==1);
 silence();
 if(mode!=2){play(b,be,mode==1);silence();}
 eof=true;
 vTaskDelete(nullptr);
}
int32_t audio(Frame *f,int32_t count){
 if(!f || count<=0)return 0;
 memset(f,0,count*sizeof(Frame));
 if(!ready||finished)return count;
 static int16_t v=0;
 static bool repeat=false;
 int16_t buf[128];
 int i=0;
 if(repeat){f[i].channel1=f[i].channel2=v;i++;repeat=false;}
 while(i<count){
  int wanted=min(128,(count-i+1)/2);
  int got=xStreamBufferReceive(fifo,buf,wanted*2,0)/2;
  if(!got){if(eof)finished=true;else under++;break;}
  for(int j=0;j<got;j++){
   v=buf[j];f[i].channel1=f[i].channel2=v;i++;
   if(i<count){f[i].channel1=f[i].channel2=v;i++;}else repeat=true;
  }
 }
 pos+=i;
 return count;
}
void setup(){
 Serial.begin(115200);
 fifo=xStreamBufferCreate(16384,2);assert(fifo);
 delay(500);
 Serial.println("TOCA MP3");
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
  if(cmd.length()==13 && !armed){
   int mode=cmd[12]-48;cmd.toCharArray(target,13); if(xTaskCreatePinnedToCore(producer,"mp3",24576,(void*)mode,2,nullptr,1)!=pdPASS){Serial.println("NO RAM");return;} armed=true;Serial.println("SELECTED");
  }
 }
 if(finished && armed){
  armed=false; Serial.println("END MP3");delay(700);bt.disconnect();
 }
 static uint32_t last=0;
 if(millis()-last>4000){last=millis();Serial.printf("POS %ld under %d heap %d\n",(long)pos,under,ESP.getFreeHeap());}
 delay(30);
}
