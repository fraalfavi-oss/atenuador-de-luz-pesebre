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
#define PESEBRE_WIFI_PASSWORD "987654321"
static_assert(sizeof(PESEBRE_WIFI_PASSWORD)>=9 && sizeof(PESEBRE_WIFI_PASSWORD)<=64, "Clave WPA2: 8 a 63 caracteres");

WebServer server(80);
Preferences prefs;
String apName="PESEBRE", apPassword;
IPAddress shellyIP;
const uint8_t targetMac[6]={0xCC,0x7B,0x5C,0x52,0x0F,0x34};
bool haveIP=false;
bool scanning=false, online=false, autoMode=false, lightOn=false, pending=false;
bool pendingOn=true, connectInProgress=false;
int brightness=100, pendingBrightness=100, lo=1, hi=100, downSec=60, upSec=40, neutralLevel=1, neutralSec=0;
uint32_t due=0, nextProbe=0, nextConnect=0, connectStarted=0;
int phase=-1, step=0;
int probeFailures=0;
uint32_t httpErrors=0, wifiDrops=0, lastOK=0;
int lastHttp=0;
bool wasConnected=false;
// High-resolution linear ramps: use every available integer brightness level
// when the requested duration permits it. Avoid flooding or restarting an
// unchanged target; let the Shelly interpolate each interval internally.
constexpr uint32_t MAX_NATIVE_FADE_MS=5000;
constexpr uint32_t MIN_UPDATE_MS=100;
uint32_t rampTime(uint32_t total,uint32_t index,uint32_t count){
  return (uint64_t)total*index/count;
}

// Phases: -1 initial, 0 down, 2 neutral entry, 3 neutral hold, 1 up.
int upStart(){return neutralSec>0?neutralLevel:lo;}
int rampSpan(){return phase==0?hi-lo:hi-upStart();}
uint32_t phaseSteps(){
  uint32_t total=(uint32_t)(phase==0?downSec:upSec)*1000;
  uint32_t minimum=(total+MAX_NATIVE_FADE_MS-1)/MAX_NATIVE_FADE_MS;
  uint32_t maximum=max((uint32_t)1,total/MIN_UPDATE_MS);
  return max(minimum,min((uint32_t)rampSpan(),maximum));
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
  if(phase==2 || phase==3){phase=2;step=0;due=millis();return;}
  int bottom=phase==0?lo:upStart();
  // Shelly retains a positive brightness setting even when its output is OFF.
  int actual=lightOn?brightness:0;
  if(phase<0 || actual<bottom || actual>hi){resetCycle();return;}
  uint32_t count=phaseSteps();
  int span=rampSpan();
  int offset=phase==0?hi-actual:actual-bottom;
  step=span>0?(offset*count+span/2)/span:0;
  if(step>=(int)count){step=0;phase=phase==0?(neutralSec>0?2:1):0;}
  due=millis();
}
bool command(int target,uint32_t ms,bool on){
  String q;
  if(target==0){
    // Zero is a logical OFF, not a valid Gen1 brightness parameter.
    q=String("?turn=off&transition=")+ms;
  }else{
    q=String("?brightness=")+target+"&transition="+ms;
    if(!on)q+="&turn=off";else if(!lightOn)q+="&turn=on";
  }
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
  d["down"]=downSec;d["up"]=upSec;d["neutralLevel"]=neutralLevel;d["neutralSec"]=neutralSec;d["phase"]=!autoMode?"Manual":!online?"Esperando":phase==0?"Bajada":phase==1?"Subida":phase==2||phase==3?"Neutro":"Inicio";d["neutralRemaining"]=phase==3&&!reached(due)?(due-millis()+999)/1000:0;d["errors"]=httpErrors;d["drops"]=wifiDrops;d["http"]=lastHttp;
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
  int a,b,c,d,n,t;
  if(!numberArg("min",0,99,a)||!numberArg("max",2,100,b)||a>=b||!numberArg("down",1,3600,c)||!numberArg("up",1,3600,d)||!numberArg("neutralLevel",0,100,n)||!numberArg("neutralSec",0,3600,t)||(t>0 && n>b)){respond(400,"Comprueba limites y duraciones. Neutro no puede superar el maximo.");return;}
  if(!online){respond(409,"Empareja el Shelly primero.");return;}
  lo=a;hi=b;downSec=c;upSec=d;neutralLevel=n;neutralSec=t;
  prefs.putInt("lo",lo);prefs.putInt("hi",hi);prefs.putInt("down",downSec);prefs.putInt("up",upSec);prefs.putInt("neutralLevel",neutralLevel);prefs.putInt("neutralSec",neutralSec);
  pending=false;setAuto(true);respond(202,"Ciclo guardado e iniciado.");
}
void setup(){
  Serial.begin(115200);prefs.begin("pesebre",false);
  lo=prefs.getInt("lo",1);hi=prefs.getInt("hi",100);downSec=prefs.getInt("down",60);upSec=prefs.getInt("up",40);
  if(lo<0||hi>100||lo>=hi||downSec<1||downSec>3600||upSec<1||upSec>3600){lo=1;hi=100;downSec=60;upSec=40;}
  neutralLevel=prefs.getInt("neutralLevel",lo);neutralSec=prefs.getInt("neutralSec",0);
  if(neutralLevel<0||neutralLevel>hi)neutralLevel=lo;
  if(neutralSec<0||neutralSec>3600)neutralSec=0;
  autoMode=prefs.getBool("auto",false);
  WiFi.persistent(false);WiFi.mode(WIFI_AP);WiFi.setSleep(false);
  apPassword=PESEBRE_WIFI_PASSWORD;
  prefs.remove("secureAP");
  if(!WiFi.softAPConfig(IPAddress(192,168,4,1),IPAddress(192,168,4,1),IPAddress(255,255,255,0)) ||
     !WiFi.softAP(apName.c_str(),apPassword.c_str(),6,0,4)){
    Serial.println("ERROR iniciando AP protegido");return;
  }
  Serial.printf("\nWi-Fi: %s | WPA2 | http://192.168.4.1\n",apName.c_str());
  server.on("/",HTTP_GET,[]{server.send_P(200,"text/html; charset=utf-8",PAGE);});
  server.on("/nativeTimers",HTTP_POST,nativeTimers);
  server.on("/status",HTTP_GET,status);
  server.on("/manual",HTTP_POST,manual);server.on("/cycle",HTTP_POST,cycle);
  server.on("/stop",HTTP_POST,[]{pending=false;setAuto(false);respond(200,"Ciclo detenido. La transicion actual puede terminar.");});
  server.begin();
}
void loop(){
  server.handleClient();
  if(apPassword.length()<8 || apPassword.length()>63){delay(100);return;}
  static uint32_t lastPrint=0;
  if(millis()-lastPrint>=15000){
    lastPrint=millis();Serial.printf("Wi-Fi: %s | WPA2 | http://192.168.4.1\n",apName.c_str());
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
    if(phase==2){
      uint32_t settle=((neutralLevel==0 && !lightOn)||(lightOn && brightness==neutralLevel))?0:1000;
      if(settle==0 || command(neutralLevel,settle,true)){
        phase=3;step=0;due=millis()+settle+(uint32_t)neutralSec*1000;
        nextProbe=millis()+2000;
      }
      return;
    }
    if(phase==3){phase=1;step=0;due=millis();return;}
    uint32_t total=(uint32_t)(phase==0?downSec:upSec)*1000;
    uint32_t count=phaseSteps();
    uint32_t prev=rampTime(total,step,count), next=rampTime(total,step+1,count);
    int amount=(rampSpan()*(step+1)+count/2)/count;
    int target=phase==0?hi-amount:upStart()+amount;
    uint32_t duration=next-prev;
    int previousAmount=(rampSpan()*step+count/2)/count;
    int previousTarget=phase==0?hi-previousAmount:upStart()+previousAmount;
    // Do not restart a fade with identical targets (long ramps / narrow range).
    bool unchanged=target==previousTarget && (target==0?!lightOn:(lightOn && brightness==target));
    if(unchanged || command(target,duration,true)){
      due=started+duration;
      if(++step==(int)count){step=0;phase=phase==0?(neutralSec>0?2:1):0;}
    }
    return;
  }
  if((!autoMode||phase==3)&&reached(nextProbe)){if(!requestShelly(""))failed();else nextProbe=millis()+2000;}
  delay(5);
}
