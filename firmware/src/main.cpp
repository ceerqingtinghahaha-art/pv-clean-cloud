#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <esp_system.h>
#include "pages.h"

// Arduino-ESP32 2.x LEDC 通道接口，通道 0、1、2 分别控制左、右、滚刷。
constexpr int STBY=23, AUX=13, BRUSH=32;
constexpr uint32_t PULSE=500, REST=350;
struct Wheel { int pwm, a, b, channel; };
const Wheel leftWheel{25,26,27,0}, rightWheel{33,18,19,1};
WebServer http(80);
SemaphoreHandle_t gate;
bool locked=true, moving=false;
uint32_t since=0, stopped=0, elapsed=0, runId=0, bootId=0;
const char *reason="boot";
String nonce;
uint32_t issued=0;

// 以下输出状态仅表示软件设定，不代表实测转速或机械静止。
void wheel(Wheel w,int duty){
  digitalWrite(w.a,duty>0);
  digitalWrite(w.b,duty<0);
  ledcWrite(w.channel,abs(duty));
}
void off(const char *why,bool latch){
  digitalWrite(STBY,LOW);
  ledcWrite(2,0);
  wheel(leftWheel,0);
  wheel(rightWheel,0);
  if(moving){ stopped=millis(); elapsed=stopped-since; }
  moving=false;
  locked|=latch;
  reason=why;
}
// 安全任务独立于 HTTP，慢连接不能延长点动。触点开路或断网后必须手动复位。
void guard(void*){
  for(;;){
    bool lost=WiFi.softAPgetStationNum()==0;
    xSemaphoreTake(gate,portMAX_DELAY);
    if(digitalRead(AUX)!=LOW) off("interlock",true);
    else if(lost && !locked) off("disconnect",true);
    else if(moving && millis()-since>=PULSE) off("timeout",false);
    xSemaphoreGive(gate);
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
String token(){
  char v[25];
  snprintf(v,sizeof(v),"%08x%08x%08x",esp_random(),esp_random(),esp_random());
  return String(v);
}
void reply(bool ok){
  char data[384];
  xSemaphoreTake(gate,portMAX_DELAY);
  snprintf(data,sizeof(data),
    R"({"protocol":"greenpv/1","nonce":"%s","ok":%s,"locked":%s,"moving":%s,"aux":%s,"run":"%08x-%u","startMs":%u,"elapsedMs":%u,"reason":"%s"})",
    nonce.c_str(),ok?"true":"false",locked?"true":"false",moving?"true":"false",
    digitalRead(AUX)==LOW?"true":"false",bootId,runId,since,moving?millis()-since:elapsed,reason);
  xSemaphoreGive(gate);
  http.sendHeader("Cache-Control","no-store");
  http.send(ok?200:409,"application/json",data);
}
void command(){
  String op=http.arg("op"), raw=http.arg("pwm");
  int duty=raw.toInt();
  bool ok=false;
  // 同源页面以短时一次性口令提交。停机无需口令，不能用于解锁。
  bool fresh=nonce.length()==24 && http.header("X-GreenPV")==nonce && millis()-issued<2000;
  nonce="";
  xSemaphoreTake(gate,portMAX_DELAY);
  if(op=="stop"){off("stop",true);ok=true;}
  else if(fresh && digitalRead(AUX)==LOW && !moving && millis()-stopped>=REST){
    if(op=="reset"){locked=false;reason="ready";ok=true;}
    else if(!locked && duty>=1 && duty<=128 && raw==String(duty)){
      int l=0,r=0,b=0;
      if(op=="forward") l=r=duty;
      if(op=="reverse") l=r=-duty;
      if(op=="left") r=duty;
      if(op=="right") l=duty;
      if(op=="brush") b=duty;
      if(l||r||b){
        since=millis();runId++;moving=true;reason="pulse";
        wheel(leftWheel,l);wheel(rightWheel,r);
        ledcWrite(2,b);digitalWrite(STBY,(l||r)?HIGH:LOW);ok=true;
      }
    }
  }
  if(!ok) off("rejected",true);
  xSemaphoreGive(gate);
  reply(ok);
}
void page(const uint8_t *data,size_t n){
  http.sendHeader("Content-Encoding","gzip");
  http.sendHeader("X-Frame-Options","SAMEORIGIN");
  http.send_P(200,"text/html; charset=utf-8",(const char*)data,n);
}
void setup(){
  pinMode(STBY,OUTPUT);digitalWrite(STBY,LOW);
  pinMode(BRUSH,OUTPUT);digitalWrite(BRUSH,LOW);
  pinMode(AUX,INPUT_PULLUP);
  Serial.begin(115200);
  for(Wheel w:{leftWheel,rightWheel}){
    pinMode(w.a,OUTPUT);pinMode(w.b,OUTPUT);
    if(!ledcSetup(w.channel,15000,8))return;
    ledcWrite(w.channel,0);ledcAttachPin(w.pwm,w.channel);
  }
  if(!ledcSetup(2,15000,8))return;
  ledcWrite(2,0);ledcAttachPin(BRUSH,2);
  off("boot",true);
  gate=xSemaphoreCreateMutex();
  if(!gate)return;
  WiFi.mode(WIFI_AP);
  String password=token().substring(0,12);
  bootId=esp_random();
  if(!WiFi.softAP("GreenPV-Lab",password.c_str(),1,0,1))return;
  if(xTaskCreate(guard,"guard",4096,nullptr,4,nullptr)!=pdPASS)return;
  Serial.printf("GreenPV-Lab  %s  http://%s/\n",password.c_str(),WiFi.softAPIP().toString().c_str());
  const char* headers[]={"X-GreenPV"};
  http.collectHeaders(headers,1);
  http.on("/",HTTP_GET,[]{page(dashboard,sizeof(dashboard));});
  http.on("/tools/lab/index.html",HTTP_GET,[]{page(lab,sizeof(lab));});
  http.on("/api/status",HTTP_GET,[]{nonce=token();issued=millis();reply(true);});
  http.on("/api/command",HTTP_POST,command);
  http.begin();
}
void loop(){
  if(gate)http.handleClient();
  delay(2);
}
