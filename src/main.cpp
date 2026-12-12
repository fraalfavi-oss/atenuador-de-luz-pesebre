#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include "page.h"

WebServer server(80);
Preferences prefs;
String ssid, apName;
String networks[20];
int networkCount=0;
bool scanning=false, online=false, autoMode=false, lightOn=false, pending=false;
bool pendingOn=true, connectInProgress=false;
int brightness=100, pendingBrightness=100, lo=1, hi=100, downSec=60, upSec=40;
uint32_t due=0, nextProbe=0, nextConnect=0, connectStarted=0;
int phase=-1, step=0;
int probeFailures=0;
bool localMode=false;
uint32_t rebootAt=0;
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
bool requestShelly(const String &query){
  if(!localMode && WiFi.status()!=WL_CONNECTED)return false;
  WiFiClient client;HTTPClient http;
  String url=String(localMode?"http://192.168.4.200/light/0":"http://192.168.33.1/light/0")+query;
  if(!http.begin(client,url))return false;
  http.setConnectTimeout(700);http.setTimeout(800);
  int code=http.GET();bool ok=false;
  if(code==200){
    StaticJsonDocument<768> doc;
    if(!deserializeJson(doc,http.getString()) && doc["ison"].is<bool>() && doc["brightness"].is<int>()){
      lightOn=doc["ison"].as<bool>();brightness=doc["brightness"].as<int>();ok=true;
    }
  }
  http.end();
  if(!ok)Serial.printf("Shelly sin respuesta valida: HTTP %d\n",code);
  return ok;
}
void failed(){online=false;nextProbe=millis()+300;}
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
  if(ok){nextProbe=millis()+2000;Serial.printf("Objetivo %d%%, %lu ms, HTTP OK\n",target,(unsigned long)ms);}
  else failed();
  return ok;
}
void status(){
  DynamicJsonDocument d(2048);d["ssid"]=ssid;d["wifi"]=localMode?WiFi.softAPgetStationNum()>0:WiFi.status()==WL_CONNECTED;d["localMode"]=localMode;d["apName"]=apName;d["online"]=online;
  d["auto"]=autoMode;d["on"]=lightOn;d["brightness"]=brightness;d["min"]=lo;d["max"]=hi;
  d["down"]=downSec;d["up"]=upSec;d["scanning"]=scanning;
  JsonArray a=d.createNestedArray("networks");for(int i=0;i<networkCount;i++)a.add(networks[i]);
  String body;serializeJson(d,body);server.sendHeader("Cache-Control","no-store");server.send(200,"application/json",body);
}
void pair(){
  String s=server.arg("ssid");
  if(!s.length()||s.length()>32){respond(400,"Nombre Wi-Fi no valido.");return;}
  if(localMode){respond(409,"Vuelve primero al modo original.");return;}
  if(scanning){respond(409,"Espera a que termine la busqueda.");return;}
  ssid=s; prefs.putString("ssid",ssid);
  setAuto(false);pending=false;online=false;connectInProgress=false;
  respond(200,"Emparejamiento guardado. Conectando al Shelly...");
  WiFi.disconnect(false,false);nextConnect=millis()+500;
}
void scan(){
  if(localMode){respond(409,"Modo red Pesebre activo; no se escanea.");return;}
  if(scanning){respond(200,"Busqueda en curso.");return;}
  // Keep the active connection and cycle undisturbed.
  if(WiFi.status()==WL_CONNECTED){networkCount=1;networks[0]=WiFi.SSID();respond(200,"Shelly conectado. Para cambiar, escribe otro SSID.");return;}
  WiFi.disconnect(false,false);connectInProgress=false;
  int r=WiFi.scanNetworks(true,false);scanning=(r==WIFI_SCAN_RUNNING||r>=0);
  respond(scanning?200:503,scanning?"Buscando redes...":"No se pudo iniciar la busqueda.");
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
  ssid=prefs.getString("ssid","");
  prefs.remove("pass"); prefs.remove("user"); prefs.remove("httpPass"); prefs.remove("apPass");
  lo=prefs.getInt("lo",1);hi=prefs.getInt("hi",100);downSec=prefs.getInt("down",60);upSec=prefs.getInt("up",40);
  if(lo<1||hi>100||lo>=hi||downSec<1||downSec>3600||upSec<1||upSec>3600){lo=1;hi=100;downSec=60;upSec=40;}
  autoMode=prefs.getBool("auto",false);localMode=prefs.getBool("localMode",false);
  char name[24];snprintf(name,sizeof(name),"Pesebre-%04X",(unsigned)(ESP.getEfuseMac()&0xffff));apName=name;
  WiFi.persistent(false);WiFi.mode(localMode?WIFI_AP:WIFI_AP_STA);WiFi.setAutoReconnect(false);WiFi.setSleep(false);
  WiFi.softAPConfig(IPAddress(192,168,4,1),IPAddress(192,168,4,1),IPAddress(255,255,255,0));
  bool apOk=WiFi.softAP(apName.c_str());
  Serial.printf("\nAP %s | Wi-Fi: %s | red abierta | http://192.168.4.1\n",apOk?"OK":"ERROR",apName.c_str());
  server.on("/",HTTP_GET,[]{server.send_P(200,"text/html; charset=utf-8",PAGE);});
  server.on("/network",HTTP_POST,[]{
    String m=server.arg("mode");if(m!="local"&&m!="original"){respond(400,"Modo invalido");return;}
    pending=false;setAuto(false);prefs.putBool("localMode",m=="local");respond(200,"Modo guardado. ESP32 reiniciando; vuelve a su Wi-Fi.");rebootAt=millis()+1200;
  });
  server.on("/status",HTTP_GET,status);server.on("/pair",HTTP_POST,pair);server.on("/scan",HTTP_POST,scan);
  server.on("/manual",HTTP_POST,manual);server.on("/cycle",HTTP_POST,cycle);
  server.on("/stop",HTTP_POST,[]{pending=false;setAuto(false);respond(200,"Ciclo detenido. La transicion actual puede terminar.");});
  server.begin();
}
void loop(){
  server.handleClient();
  if(rebootAt){if(reached(rebootAt))ESP.restart();delay(5);return;}
  static uint32_t lastPrint=0;
  if(millis()-lastPrint>=15000){lastPrint=millis();Serial.printf("Wi-Fi local: %s | red abierta | http://192.168.4.1\n",apName.c_str());}
  if(scanning){
    int n=WiFi.scanComplete();
    if(n!=WIFI_SCAN_RUNNING){
      networkCount=0;
      for(int i=0;i<n&&networkCount<20;i++){String s=WiFi.SSID(i),l=s;l.toLowerCase();if(l.startsWith("shellydimmer") && WiFi.encryptionType(i)==WIFI_AUTH_OPEN){bool duplicate=false;for(int j=0;j<networkCount;j++)if(networks[j]==s)duplicate=true;if(!duplicate)networks[networkCount++]=s;}}
      WiFi.scanDelete();scanning=false;nextConnect=millis()+3000;
    }
    delay(5);return;
  }
  if(!localMode && WiFi.status()!=WL_CONNECTED){
    if(online){online=false;Serial.println("Wi-Fi Shelly perdido; ciclo pausado");}
    pending=false;
    if(ssid.length()){
      if(connectInProgress&&millis()-connectStarted>=15000){WiFi.disconnect(false,false);connectInProgress=false;nextConnect=millis()+5000;}
      if(!connectInProgress&&reached(nextConnect)){WiFi.begin(ssid.c_str());connectInProgress=true;connectStarted=millis();}
    }
    delay(5);return;
  }
  if(connectInProgress){connectInProgress=false;nextProbe=millis();}
  if(!online){
    if(reached(nextProbe)){
      online=requestShelly("");nextProbe=millis()+500;
      if(online){probeFailures=0;Serial.println("Shelly conectado; recuperando ciclo");resumeCycle();}
      else if(++probeFailures>=3){probeFailures=0;if(!localMode){WiFi.disconnect(false,false);connectInProgress=false;nextConnect=millis()+1000;}}
    }
    delay(5);return;
  }
  if(pending){pending=false;command(pendingBrightness,300,pendingOn);return;}
  if(autoMode&&reached(due)){
    uint32_t started=millis();
    if(phase<0){if(command(hi,1000,true)){phase=0;step=0;due=started+1000;}return;}
    uint32_t total=(uint32_t)(phase==0?downSec:upSec)*1000;
    uint32_t count=phaseSteps();
    uint32_t prev=total*step/count, next=total*(step+1)/count;
    int amount=((hi-lo)*(step+1)+count/2)/count;
    int target=phase==0?hi-amount:lo+amount;
    if(command(target,next-prev,true)){due=started+(next-prev);if(++step==(int)count){step=0;phase=1-phase;}}
    return;
  }
  if(!autoMode&&reached(nextProbe)){if(!requestShelly(""))failed();else nextProbe=millis()+2000;}
  delay(5);
}
