#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <esp_wifi.h>
#include <esp_netif_sta_list.h>
#include <esp_system.h>
#include "page.h"

WebServer server(80);
Preferences prefs;
String apName="PESEBRE", apPassword;
IPAddress shellyIP;
const uint8_t targetMac[6]={0xCC,0x7B,0x5C,0x52,0x0F,0x34};
bool haveIP=false;
bool scanning=false, online=false, autoMode=false, lightOn=false, pending=false;
bool pendingOn=true, connectInProgress=false;
int brightness=100, pendingBrightness=100, lo=1, hi=100, downSec=60, upSec=40;
uint32_t due=0, nextProbe=0, nextConnect=0, connectStarted=0;
int phase=-1, step=0;
int probeFailures=0;
uint32_t httpErrors=0, wifiDrops=0, lastOK=0;
int lastHttp=0;
bool wasConnected=false;
// Inverse of a blended smoothstep: each command still moves only one integer percent.
uint32_t rampTime(uint32_t total,uint32_t index,uint32_t count){
  if(index==0)return 0;if(index>=count)return total;
  if((uint64_t)total*2> (uint64_t)count*5000)return (uint64_t)total*index/count;
  float x=(float)index/count, a=0,b=1;
  for(int j=0;j<20;j++){float t=(a+b)*0.5f;float y=0.5f*t+0.5f*t*t*(3-2*t);if(y<x)a=t;else b=t;}
  return (uint32_t)(total*((a+b)*0.5f)+0.5f);
}

uint32_t phaseSteps(){
  uint32_t total=(uint32_t)(phase==0?downSec:upSec)*1000;
  uint32_t count=(uint32_t)(hi-lo);
  if(count>total/100)count=total/100;
  uint32_t minCount=(total+4999)/5000;
  return max(count,minCount);
}
bool reached(uint32_t t){return (int32_t)(millis()-t)>=0;}
void resetCycle(){phase=-1;step=0;due=millis();}
void setAuto(bool v){autoMode=v;prefs.putBool("auto",v);resetCycle();}
void respond(int code,const char* msg){server.send(code,"text/plain; charset=utf-8",msg);}
bool numberArg(const char* key,int minVal,int maxVal,int &out){
  if(!server.hasArg(key))return false;
  String s=server.arg(key);if(!s.length()||s.length()>5)return false;
  for(unsigned i=0;i<s.length();i++)if(s[i]<'0'||s[i]>'9')return false;
  long v=s.toInt();if(v<minVal||v>maxVal)return false;out=(int)v;return true;
}
bool readShelly(const String &path,JsonDocument &doc){
  if(!haveIP)return false;
  WiFiClient client;HTTPClient http;
  String url=String("http://")+shellyIP.toString()+path;
  if(!http.begin(client,url))return false;
  http.setConnectTimeout(650);http.setTimeout(1000);
  int code=http.GET();lastHttp=code;
  bool ok=code==200 && !deserializeJson(doc,http.getString());
  http.end();
  if(!ok){httpErrors++;Serial.printf("Shelly sin respuesta valida: HTTP %d\n",code);}
  else lastOK=millis();
  return ok;
}
bool requestShelly(const String &query){
  StaticJsonDocument<768> doc;
  if(!readShelly(String("/light/0")+query,doc))return false;
  if(!doc["ison"].is<bool>()||!doc["brightness"].is<int>()){httpErrors++;return false;}
  lightOn=doc["ison"].as<bool>();brightness=doc["brightness"].as<int>();return true;
}
void nativeTimers(){
  if(!online){respond(409,"Shelly sin conexion.");return;}
  if(autoMode){respond(409,"Deten el ciclo antes de cambiar temporizadores.");return;}
  StaticJsonDocument<2048> doc;
  if(!readShelly("/settings/light/0?auto_on=0&auto_off=0&schedule=false",doc)){respond(502,"No se pudo configurar Shelly.");return;}
  doc.clear();
  if(!readShelly("/settings/light/0",doc)||!doc.containsKey("auto_off")||!doc.containsKey("auto_on")||!doc.containsKey("schedule")||doc["auto_off"].as<float>()!=0||doc["auto_on"].as<float>()!=0||doc["schedule"].as<bool>()){respond(502,"No se pudo verificar el cambio.");return;}
  respond(200,"Verificado en Shelly: Auto ON/OFF desactivados y horarios desactivados.");
}
void failed(){if(online)wifiDrops++;online=false;haveIP=false;nextProbe=millis()+300;}
void resumeCycle(){
  if(!autoMode)return;
  if(phase<0 || !lightOn || brightness<lo || brightness>hi){resetCycle();return;}
  uint32_t count=phaseSteps();
  int offset=phase==0?hi-brightness:brightness-lo;
  step=(offset*count+(hi-lo)/2)/(hi-lo);
  if(step>=(int)count){step=0;phase=1-phase;}
  due=millis();
}
bool command(int target,uint32_t ms,bool on){
  String q=String("?brightness=")+target+"&transition="+ms;
  if(!on)q+="&turn=off";else if(!lightOn)q+="&turn=on";
  bool ok=requestShelly(q);
  if(ok){nextProbe=millis()+2000;probeFailures=0;static uint32_t lastLog=0;if(millis()-lastLog>=2000||target==lo||target==hi){lastLog=millis();Serial.printf("Objetivo %d%%, %lu ms, HTTP OK\n",target,(unsigned long)ms);}}
  else failed();
  return ok;
}
bool discoverShelly(){
  wifi_sta_list_t wifiList={};
  esp_netif_sta_list_t ipList={};
  if(esp_wifi_ap_get_sta_list(&wifiList)!=ESP_OK ||
     esp_netif_get_sta_list(&wifiList,&ipList)!=ESP_OK)return false;
  for(int i=0;i<ipList.num;i++){
    if(memcmp(ipList.sta[i].mac,targetMac,6)!=0 || !ipList.sta[i].ip.addr)continue;
    shellyIP=IPAddress(ipList.sta[i].ip.addr);
    haveIP=true;
    StaticJsonDocument<512> doc;
    if(readShelly("/shelly",doc) && String(doc["type"] | "")=="SHDM-2" &&
       String(doc["mac"] | "").equalsIgnoreCase("CC7B5C520F34")){
      Serial.printf("Shelly localizado: %s\n",shellyIP.toString().c_str());
      return true;
    }
    haveIP=false;
  }
  return false;
}
void status(){
  DynamicJsonDocument d(1536);
  d["apName"]=apName;d["ip"]=haveIP?shellyIP.toString():"";d["online"]=online;
  d["auto"]=autoMode;d["on"]=lightOn;d["brightness"]=brightness;d["min"]=lo;d["max"]=hi;
  d["down"]=downSec;d["up"]=upSec;d["errors"]=httpErrors;d["drops"]=wifiDrops;d["http"]=lastHttp;
  d["uptime"]=millis()/1000;d["lastOK"]=lastOK?(millis()-lastOK)/1000:0;d["clients"]=WiFi.softAPgetStationNum();
  String body;serializeJson(d,body);server.sendHeader("Cache-Control","no-store");server.send(200,"application/json",body);
}
void manual(){
  int n;String t=server.arg("turn");
  if(!numberArg("brightness",1,100,n)||(t!="on"&&t!="off")){respond(400,"Comando no valido.");return;}
  if(!online){respond(409,"Shelly sin conexion.");return;}
  setAuto(false);pendingBrightness=n;pendingOn=t=="on";pending=true;
  respond(202,"Orden manual recibida; comprueba el estado.");
}
void cycle(){
  int a,b,c,d;
  if(!numberArg("min",1,99,a)||!numberArg("max",2,100,b)||a>=b||!numberArg("down",1,3600,c)||!numberArg("up",1,3600,d)){respond(400,"Comprueba limites y duraciones.");return;}
  if(!online){respond(409,"Empareja el Shelly primero.");return;}
  lo=a;hi=b;downSec=c;upSec=d;
  prefs.putInt("lo",lo);prefs.putInt("hi",hi);prefs.putInt("down",downSec);prefs.putInt("up",upSec);
  pending=false;setAuto(true);respond(202,"Ciclo guardado e iniciado.");
}
void setup(){
  Serial.begin(115200);prefs.begin("pesebre",false);
  lo=prefs.getInt("lo",1);hi=prefs.getInt("hi",100);downSec=prefs.getInt("down",60);upSec=prefs.getInt("up",40);
  if(lo<1||hi>100||lo>=hi||downSec<1||downSec>3600||upSec<1||upSec>3600){lo=1;hi=100;downSec=60;upSec=40;}
  autoMode=prefs.getBool("auto",false);
  WiFi.persistent(false);WiFi.mode(WIFI_AP);WiFi.setSleep(false);
  apPassword=prefs.getString("secureAP","");
  if(apPassword.length()!=16){
    char generated[17];
    snprintf(generated,sizeof(generated),"%08lX%08lX",(unsigned long)esp_random(),(unsigned long)esp_random());
    apPassword=generated;
    if(prefs.putString("secureAP",apPassword)!=apPassword.length()){
      Serial.println("ERROR guardando clave; no se inicia una red inestable.");return;
    }
  }
  if(!WiFi.softAPConfig(IPAddress(192,168,4,1),IPAddress(192,168,4,1),IPAddress(255,255,255,0)) ||
     !WiFi.softAP(apName.c_str(),apPassword.c_str(),6,0,4)){
    Serial.println("ERROR iniciando AP protegido");return;
  }
  Serial.printf("\nWi-Fi: %s | Clave: %s | http://192.168.4.1\n",apName.c_str(),apPassword.c_str());
  server.on("/",HTTP_GET,[]{server.send_P(200,"text/html; charset=utf-8",PAGE);});
  server.on("/nativeTimers",HTTP_POST,nativeTimers);
  server.on("/status",HTTP_GET,status);
  server.on("/manual",HTTP_POST,manual);server.on("/cycle",HTTP_POST,cycle);
  server.on("/stop",HTTP_POST,[]{pending=false;setAuto(false);respond(200,"Ciclo detenido. La transicion actual puede terminar.");});
  server.begin();
}
void loop(){
  server.handleClient();
  if(apPassword.length()!=16){delay(100);return;}
  static uint32_t lastPrint=0;
  if(millis()-lastPrint>=15000){
    lastPrint=millis();Serial.printf("Wi-Fi: %s | Clave: %s | http://192.168.4.1\n",apName.c_str(),apPassword.c_str());
  }
  if(!online){
    if(reached(nextProbe)){
      online=discoverShelly() && requestShelly("");
      nextProbe=millis()+1000;
      if(online){probeFailures=0;Serial.println("Shelly conectado; recuperando ciclo");resumeCycle();}
      else haveIP=false;
    }
    delay(5);return;
  }
  if(pending){pending=false;command(pendingBrightness,300,pendingOn);return;}
  if(autoMode&&reached(due)){
    uint32_t started=millis();
    if(phase<0){if(command(hi,1000,true)){phase=0;step=0;due=started+1000;}return;}
    uint32_t total=(uint32_t)(phase==0?downSec:upSec)*1000;
    uint32_t count=phaseSteps();
    uint32_t prev=rampTime(total,step,count), next=rampTime(total,step+1,count);
    int amount=((hi-lo)*(step+1)+count/2)/count;
    int target=phase==0?hi-amount:lo+amount;
    uint32_t duration=next-prev;
    // Slight interpolation overlap between interior steps, not at reversal points.
    uint32_t transition=min((uint32_t)5000,duration+((step+1<(int)count)?(uint32_t)40:0));
    if(command(target,transition,true)){due=started+duration;if(++step==(int)count){step=0;phase=1-phase;}}
    return;
  }
  if(!autoMode&&reached(nextProbe)){if(!requestShelly(""))failed();else nextProbe=millis()+2000;}
  delay(5);
}
