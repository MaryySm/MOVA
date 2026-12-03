#include "MovaRuntime.h"
#include <time.h>

LV_FONT_DECLARE(mova_outfit_10);
LV_FONT_DECLARE(mova_outfit_12);
LV_FONT_DECLARE(mova_outfit_14);
LV_FONT_DECLARE(mova_outfit_18);
LV_FONT_DECLARE(mova_outfit_20);
LV_FONT_DECLARE(mova_outfit_40);
LV_FONT_DECLARE(mova_emoji_25);
LV_FONT_DECLARE(mova_emoji_42);
LV_FONT_DECLARE(mova_emoji_standby);

namespace {
// Existing MOVA Kids colors and Outfit; fixed physical display is 240 x 240.
constexpr uint32_t BG=0xFAF5FF, INK=0x1A1A2E, MUTED=0x6B6B8F, ACCENT=0xA78BFA;
constexpr uint32_t standbyDelayMs=15000;
constexpr uint32_t setupHoldDelayMs=5000;
DynamicJsonDocument state(32768);
String page="home", drawn, queryId, followId;
uint32_t receivedAt=0, lastDelivery=0, lastPrompt=0, busyUntil=0, holdStarted=0, lastClock=0;
uint32_t setupHoldStarted=0;
bool setupHolding=false, setupWaiting=false;
String setupHoldMode;
bool localSOS=false;
bool standby=false;
lv_obj_t *clockLabel=nullptr, *holdLabel=nullptr;
lv_obj_t *setupHoldLabel=nullptr;

time_t dateSeconds(const char *value) {
  if (!value) return 0;
  struct tm time{};
  if(!strptime(value,"%Y-%m-%dT%H:%M:%S",&time))return 0;
  return mktime(&time);
}
int64_t remaining(const char *value) {
  return int64_t(dateSeconds(value)-dateSeconds(state["serverNow"])) * 1000 - uint32_t(millis()-receivedAt);
}
bool sos() { return localSOS || (state["sosPending"]|false) || (state["payload"]["sos"]|false); }
bool hasQuery() { return !state["pendingQuery"].isNull() && remaining(state["pendingQuery"]["expires_at"])>0; }
bool hasFollowup() { return !state["followUp"].isNull() && !state["followUp"]["askedAt"].isNull(); }
String mode() {
  // An intentional Wi-Fi recovery must remain accessible even with an offline SOS.
  if(page=="setup")return "setup";
  if(sos())return "sos";
  if(hasQuery())return "query";
  if(hasFollowup())return "followup";
  if(!(state["paired"]|false))return "setup";
  if(standby)return "standby";
  return page;
}
bool busy() { return int32_t(busyUntil-millis())>0; }
const char *standbyEmoji(const String &mood) {
  if(mood=="¡Genial!")return "😄";
  if(mood=="Bien")return "🙂";
  if(mood=="Normal")return "😐";
  if(mood=="Cansado")return "😴";
  if(mood=="Triste")return "😢";
  if(mood=="Enojado")return "😡";
  if(mood=="Estresado")return "😤";
  return nullptr;
}
void send(const char *action,const String &id="",bool answer=false) {
  StaticJsonDocument<256> data;data["action"]=action;
  if(id.length())data["id"]=id;
  data["answer"]=answer;
  String command;serializeJson(data,command);movaSend(command);
}

lv_obj_t *label(lv_obj_t *parent,const String &text,int x,int y,int width,const lv_font_t *font,uint32_t color=INK) {
  auto obj=lv_label_create(parent);
  lv_label_set_text(obj,text.c_str());lv_obj_set_pos(obj,x,y);lv_obj_set_width(obj,width);
  lv_obj_set_style_text_font(obj,font,0);lv_obj_set_style_text_color(obj,lv_color_hex(color),0);
  lv_obj_set_style_text_align(obj,LV_TEXT_ALIGN_CENTER,0);
  return obj;
}
lv_obj_t *button(const String &text,int x,int y,int w,int h,uint32_t color,lv_event_cb_t callback,const lv_font_t *font=&mova_outfit_14) {
  auto btn=lv_btn_create(lv_scr_act());lv_obj_set_pos(btn,x,y);lv_obj_set_size(btn,w,h);
  lv_obj_set_style_bg_color(btn,lv_color_hex(color),0);lv_obj_set_style_radius(btn,15,0);
  lv_obj_set_style_shadow_width(btn,0,0);lv_obj_set_style_border_width(btn,0,0);
  lv_obj_add_event_cb(btn,callback,LV_EVENT_ALL,nullptr);
  auto caption=label(btn,text,0,0,w-8,font);lv_obj_center(caption);
  return btn;
}
void render();
void setupEvent(lv_event_t *event) {
  const auto code=lv_event_get_code(event);
  if(code==LV_EVENT_PRESSED) {
    setupHolding=true;setupHoldStarted=millis();setupHoldMode=mode();
    lv_disp_trig_activity(nullptr);
  }
  if(code==LV_EVENT_RELEASED || code==LV_EVENT_PRESS_LOST || code==LV_EVENT_DELETE) {
    setupHolding=false;
    if(code!=LV_EVENT_DELETE && setupHoldLabel)lv_label_set_text(setupHoldLabel,"Wi-Fi");
  }
}
void setupButton(bool emergency=false) {
  auto btn=button("",emergency?188:174,emergency?5:179,48,emergency?32:38,
      emergency?0xFFE5EC:0xEDE4FF,setupEvent);
  setupHoldLabel=label(btn,"Wi-Fi",0,0,44,&mova_outfit_10);
  lv_obj_center(setupHoldLabel);
}
void navigation(lv_event_t *event) {
  if(lv_event_get_code(event)!=LV_EVENT_CLICKED)return;
  page=static_cast<const char *>(lv_event_get_user_data(event));drawn="";render();
}
void navButton(const char *text,const char *destination,int x,int y,int w,int h,uint32_t color) {
  auto btn=button(text,x,y,w,h,color,[](lv_event_t *){});
  lv_obj_add_event_cb(btn,navigation,LV_EVENT_CLICKED,(void*)destination);
}
void back(const char *title) {
  navButton("←","home",9,8,32,27,0xEDE4FF);
  label(lv_scr_act(),title,45,11,170,&mova_outfit_18);
}
void answerEvent(lv_event_t *event) {
  if(lv_event_get_code(event)!=LV_EVENT_CLICKED || busy())return;
  const bool answer=lv_event_get_user_data(event)!=nullptr;
  busyUntil=millis()+15000;
  if(mode()=="query")send("answer",state["pendingQuery"]["id"].as<String>(),answer);
  else send("followup",state["followUp"]["id"].as<String>(),answer);
  label(lv_scr_act(),"Guardando…",30,132,180,&mova_outfit_12,MUTED);
}
void answerButton(bool yes,int x,int y,int w,int h,bool emojiOnly) {
  auto btn=button(emojiOnly?(yes?"👍":"👎"):(yes?"Sí, sigo igual":"No, cambió"),x,y,w,h,yes?0xBBFBD0:0xFB7185,
      [](lv_event_t *){},emojiOnly?&mova_emoji_42:&mova_outfit_14);
  lv_obj_add_event_cb(btn,answerEvent,LV_EVENT_CLICKED,yes?(void*)1:nullptr);
}
void sosEvent(lv_event_t *event) {
  auto code=lv_event_get_code(event);
  if(code==LV_EVENT_PRESSED)holdStarted=millis();
  if(code==LV_EVENT_RELEASED || code==LV_EVENT_PRESS_LOST) {
      holdStarted=0;
    if(holdLabel) {lv_obj_set_style_text_font(holdLabel,&mova_emoji_25,0);lv_label_set_text(holdLabel,"🆘");}
  }
}
void render() {
  const String current=mode();
  String signature=current;
  if(current=="standby") {
    serializeJson(state["payload"]["mood"],signature);
  } else {
    signature+=String(busy())+String(state["online"]|false)+(state["message"]|"")+(state["setupCode"]|"");
    for(const char *key:{"payload","tasks","pendingQuery","followUp","emergencyContact"})serializeJson(state[key],signature);
  }
  if(signature==drawn)return;
  // Never destroy the pressed SOS control while an ordinary poll arrives.
  if(holdStarted && current=="home")return;
  // Polls must not recreate a button while the user is holding it.
  if(setupHolding && current==setupHoldMode)return;
  setupHolding=false;
  drawn=signature;
  lv_obj_clean(lv_scr_act());clockLabel=nullptr;holdLabel=nullptr;setupHoldLabel=nullptr;
  lv_obj_set_style_bg_color(lv_scr_act(),lv_color_hex(current=="sos"?0xFF3B30:BG),0);
  lv_obj_set_style_text_font(lv_scr_act(),&mova_outfit_14,0);
  if(current=="standby") {
    auto surface=lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(surface);
    lv_obj_set_size(surface,240,240);
    lv_obj_clear_flag(surface,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(surface,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(surface,[](lv_event_t *){
      standby=false;page="home";lv_disp_trig_activity(nullptr);render();
    },LV_EVENT_CLICKED,nullptr);
    clockLabel=label(surface,"--:--",0,8,240,&mova_outfit_18,MUTED);
    const char *emoji=standbyEmoji(state["payload"]["mood"]|"");
    if(emoji) {
      auto icon=label(surface,emoji,0,0,240,&mova_emoji_standby,0x8B6BC7);
      lv_obj_align(icon,LV_ALIGN_CENTER,0,12);
    } else {
      label(surface,"Sin estado registrado",12,108,216,&mova_outfit_18,MUTED);
    }
    return;
  }
  if(current=="sos") {
    setupButton(true);
    label(lv_scr_act(),"🆘",85,12,70,&mova_emoji_25,0xFFFFFF);
    label(lv_scr_act(),(state["payload"]["sos"]|false)?"¡SOS registrado!":"SOS pendiente de conexión",12,46,216,&mova_outfit_18,0xFFFFFF);
    if(!state["emergencyContact"].isNull()) {
      label(lv_scr_act(),state["emergencyContact"]["name"].as<String>(),12,95,216,&mova_outfit_20,0xFFFFFF);
      label(lv_scr_act(),state["emergencyContact"]["relationship"].as<String>(),12,130,216,&mova_outfit_14,0xFFFFFF);
      label(lv_scr_act(),state["emergencyContact"]["phone"].as<String>(),8,160,224,&mova_outfit_20,0xFFFFFF);
    } else label(lv_scr_act(),"El tutor debe completar el contacto SOS",15,105,210,&mova_outfit_18,0xFFFFFF);
    label(lv_scr_act(),"Muéstrale este contacto a un adulto",12,210,216,&mova_outfit_12,0xFFFFFF);
    return;
  }
  if(current=="query") {
    label(lv_scr_act(),state["pendingQuery"]["question"].as<String>(),12,25,216,&mova_outfit_20);
    answerButton(true,0,143,119,97,true);answerButton(false,121,143,119,97,true);
    return;
  }
  if(current=="followup") {
    label(lv_scr_act(),"¿Aún te sientes «"+state["followUp"]["mood"].as<String>()+"»?",15,24,210,&mova_outfit_20);
    label(lv_scr_act(),"Te preguntamos una sola vez.",12,98,216,&mova_outfit_12,MUTED);
    answerButton(true,16,140,208,38,false);answerButton(false,16,188,208,38,false);
    return;
  }
  if(current=="setup") {
    back("Wi-Fi del reloj");
    const String code=state["setupCode"]|"";
    if(setupWaiting) {
      label(lv_scr_act(),"Abriendo enlace Bluetooth…",15,75,210,&mova_outfit_18);
      label(lv_scr_act(),"Acerca el teléfono al reloj",12,145,216,&mova_outfit_12,MUTED);
    } else if(code.length()) {
      label(lv_scr_act(),"Escanea desde MOVA o ingresa",8,48,224,&mova_outfit_12,MUTED);
      const String qr="mova://pair?code="+code;
      auto image=lv_qrcode_create(lv_scr_act(),86,lv_color_hex(INK),lv_color_white());
      lv_qrcode_update(image,qr.c_str(),qr.length());lv_obj_set_pos(image,77,70);
      label(lv_scr_act(),code,12,163,216,&mova_outfit_20,0x8B6BC7);
      label(lv_scr_act(),"Código Bluetooth · 10 minutos",8,194,224,&mova_outfit_12,MUTED);
    } else {
      label(lv_scr_act(),"Inicia la configuración y acerca el teléfono",15,60,210,&mova_outfit_18);
      button("Mostrar código",24,135,192,42,0xDDD0FF,[](lv_event_t *event){
        if(lv_event_get_code(event)==LV_EVENT_CLICKED){setupWaiting=true;movaRequestSetup();drawn="";render();}
      });
    }
    label(lv_scr_act(),state["message"]|"",8,216,224,&mova_outfit_10,MUTED);
    return;
  }
  if(current=="activities") {
    back("Actividades");
    auto list=lv_obj_create(lv_scr_act());lv_obj_set_pos(list,8,44);lv_obj_set_size(list,224,188);
    lv_obj_set_style_pad_all(list,2,0);lv_obj_set_style_border_width(list,0,0);lv_obj_set_style_bg_opa(list,LV_OPA_TRANSP,0);
    int y=0,index=0;
    for(JsonObject task:state["tasks"].as<JsonArray>()) {
      auto row=lv_obj_create(list);lv_obj_set_pos(row,0,y);lv_obj_set_size(row,214,54);
      lv_obj_clear_flag(row,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);
      lv_obj_set_style_pad_all(row,0,0);lv_obj_set_style_border_width(row,0,0);
      lv_obj_set_style_bg_color(row,lv_color_hex((task["done"]|false)?0xBBFBD0:0xFFFFFF),0);
      lv_obj_set_style_radius(row,12,0);lv_obj_set_style_shadow_width(row,0,0);
      auto title=label(row,task["title"].as<String>(),7,5,149,&mova_outfit_14);
      lv_obj_set_style_text_align(title,LV_TEXT_ALIGN_LEFT,0);
      lv_obj_set_height(title,20);lv_label_set_long_mode(title,LV_LABEL_LONG_DOT);
      auto time=label(row,task["scheduled_time"].as<String>().substring(0,5),7,31,149,&mova_outfit_10,MUTED);
      lv_obj_set_style_text_align(time,LV_TEXT_ALIGN_LEFT,0);
      auto check=lv_btn_create(row);lv_obj_set_pos(check,165,6);lv_obj_set_size(check,42,42);
      lv_obj_set_style_radius(check,8,0);lv_obj_set_style_shadow_width(check,0,0);
      lv_obj_set_style_border_width(check,2,0);lv_obj_set_style_border_color(check,lv_color_hex(ACCENT),0);
      lv_obj_set_style_bg_color(check,lv_color_hex((task["done"]|false)?0xBBFBD0:0xFFFFFF),0);
      auto mark=label(check,(task["done"]|false)?LV_SYMBOL_OK:"",0,0,30,LV_FONT_DEFAULT);
      lv_obj_center(mark);
      lv_obj_add_event_cb(check,[](lv_event_t *event){
        if(lv_event_get_code(event)!=LV_EVENT_CLICKED||busy())return;
        size_t index=(size_t)lv_event_get_user_data(event);
        JsonObject task=state["tasks"][index];StaticJsonDocument<256> command;
        command["action"]="task";command["id"]=task["id"];command["done"]=!(task["done"]|false);
        String json;serializeJson(command,json);movaSend(json);busyUntil=millis()+15000;
      },LV_EVENT_CLICKED,(void*)index++);
      y+=60;
    }
    return;
  }
  if(current=="emotions") {
    back("¿Cómo te sientes?");
    const char *names[]={"¡Genial!","Bien","Normal","Cansado","Triste","Enojado"};
    const char *icons[]={"😄","🙂","😐","😴","😢","😡"};
    const uint32_t colors[]={0xBBFBD0,0xBFDBFE,0xDDD0FF,0xFDE68A,0xFECDD3,0xFED7AA};
    for(int i=0;i<6;i++) {
      int x=8+(i%2)*116,y=46+(i/2)*61;
      auto btn=button("",x,y,108,55,colors[i],[](lv_event_t *){});
      label(btn,icons[i],0,-3,90,&mova_emoji_25);
      label(btn,names[i],0,26,90,&mova_outfit_12);
      lv_obj_add_event_cb(btn,[](lv_event_t *event){
        if(lv_event_get_code(event)!=LV_EVENT_CLICKED||busy())return;
        StaticJsonDocument<160> data;data["action"]="mood";data["mood"]=(const char*)lv_event_get_user_data(event);
        String json;serializeJson(data,json);movaSend(json);busyUntil=millis()+15000;page="home";drawn="";render();
      },LV_EVENT_CLICKED,(void*)names[i]);
    }
    return;
  }
  // Existing home hierarchy and controls, fitted to the physical 240 x 240 screen.
  const String battery=state["payload"]["battery"].is<int>()?String(state["payload"]["battery"].as<int>())+"%":"—";
  label(lv_scr_act(),battery,185,5,48,&mova_outfit_10,MUTED);
  clockLabel=label(lv_scr_act(),"--:--",45,19,150,&mova_outfit_40);
  label(lv_scr_act(),state["date"]|"",30,61,180,&mova_outfit_10,MUTED);
  auto activities=button("",15,80,101,65,0xBBFBD0,[](lv_event_t *){});
  lv_obj_add_event_cb(activities,navigation,LV_EVENT_CLICKED,(void*)"activities");
  lv_obj_set_style_bg_grad_color(activities,lv_color_hex(0x6EE7B7),0);lv_obj_set_style_bg_grad_dir(activities,LV_GRAD_DIR_VER,0);
  label(activities,"📋",0,-2,83,&mova_emoji_25);
  label(activities,"Actividades",0,32,83,&mova_outfit_10,0x065F46);
  auto emotions=button("",124,80,101,65,0xBFDBFE,[](lv_event_t *){});
  lv_obj_add_event_cb(emotions,navigation,LV_EVENT_CLICKED,(void*)"emotions");
  lv_obj_set_style_bg_grad_color(emotions,lv_color_hex(0x93C5FD),0);lv_obj_set_style_bg_grad_dir(emotions,LV_GRAD_DIR_VER,0);
  const String mood=state["payload"]["mood"]|"Estado";
  const char *moodIcon="😊";
  if(mood=="¡Genial!")moodIcon="😄";else if(mood=="Bien")moodIcon="🙂";else if(mood=="Normal")moodIcon="😐";
  else if(mood=="Cansado")moodIcon="😴";else if(mood=="Triste")moodIcon="😢";else if(mood=="Enojado")moodIcon="😡";
  label(emotions,moodIcon,0,-2,83,&mova_emoji_25);label(emotions,mood,0,32,83,&mova_outfit_10,0x1E3A5F);
  int total=0,done=0;
  for(JsonObject task:state["tasks"].as<JsonArray>()){total++;if(task["done"]|false)done++;}
  int percentage=total?done*100/total:0;
  label(lv_scr_act(),"Progreso de actividades",10,151,173,&mova_outfit_10,MUTED);
  label(lv_scr_act(),String(percentage)+"%",184,151,45,&mova_outfit_10,0x34D399);
  auto bar=lv_bar_create(lv_scr_act());lv_obj_set_pos(bar,15,166);lv_obj_set_size(bar,210,5);
  lv_bar_set_value(bar,percentage,LV_ANIM_OFF);lv_obj_set_style_bg_color(bar,lv_color_hex(0xE5E0EA),LV_PART_MAIN);
  lv_obj_set_style_bg_color(bar,lv_color_hex(0x34D399),LV_PART_INDICATOR);
  auto sosButton=button("",96,176,48,48,0xFF3B30,sosEvent);
  lv_obj_set_style_radius(sosButton,LV_RADIUS_CIRCLE,0);
  lv_obj_set_style_bg_grad_color(sosButton,lv_color_hex(0xFF6B9D),0);lv_obj_set_style_bg_grad_dir(sosButton,LV_GRAD_DIR_VER,0);
  holdLabel=label(sosButton,"🆘",0,0,40,&mova_emoji_25,0xFFFFFF);lv_obj_center(holdLabel);
  setupButton();
  label(lv_scr_act(),state["message"]|"",5,221,230,&mova_outfit_10,MUTED);
}
}

void movaRender(const String &json) {
  DynamicJsonDocument next(32768);
  if(deserializeJson(next,json))return;
#ifdef MOVA_TWATCH_2020_V3
  const String previousQuery=state["pendingQuery"]["id"].as<String>();
  const String previousFollowup=state["followUp"]["id"].as<String>();
  const bool previousAsked=!state["followUp"]["askedAt"].isNull();
  const bool previousSOS=sos();
#endif
  state.clear();state.set(next);
  if(setupWaiting && state["setupPhase"]=="waiting" && String(state["setupCode"]|"").length()) {
    setupWaiting=false;drawn="";
  }
  if(page=="setup" && !setupWaiting && state["setupPhase"]=="ready" && (state["online"]|false)) {
    page="home";standby=false;setupWaiting=false;lv_disp_trig_activity(nullptr);
  }
  if((state["sosPending"]|false)||(state["payload"]["sos"]|false))localSOS=false;
  receivedAt=millis();busyUntil=0;
#ifdef MOVA_TWATCH_2020_V3
  const bool newQuery=hasQuery() && state["pendingQuery"]["id"].as<String>()!=previousQuery;
  const bool newFollowup=hasFollowup() &&
      (!previousAsked || state["followUp"]["id"].as<String>()!=previousFollowup);
  if(newQuery || newFollowup || (sos() && !previousSOS))watch.wakeDisplay();
#endif
  render();
}

void movaUiTick() {
  if(!(state["paired"]|false) || page=="setup" || sos() || hasQuery() || hasFollowup() || busy() || holdStarted || setupHolding) {
    standby=false;
    lv_disp_trig_activity(nullptr);
  } else if(!standby && lv_disp_get_inactive_time(nullptr)>=standbyDelayMs) {
    standby=true;
    render();
  }
  if(setupHolding && mode()==setupHoldMode) {
    const uint32_t elapsed=millis()-setupHoldStarted;
    if(elapsed>=setupHoldDelayMs) {
      setupHolding=false;setupWaiting=true;standby=false;page="setup";
      movaRequestSetup();drawn="";render();
    } else if(setupHoldLabel) {
      String countdown=String((setupHoldDelayMs-elapsed+999)/1000)+" s";
      lv_label_set_text(setupHoldLabel,countdown.c_str());
    }
  }
  if(holdStarted && millis()-holdStarted>=4000) {
    holdStarted=0;localSOS=true;send("sos");drawn="";render();
  } else if(holdStarted && holdLabel) {
    String text=String(4-(millis()-holdStarted)/1000);
    lv_obj_set_style_text_font(holdLabel,&mova_outfit_20,0);lv_label_set_text(holdLabel,text.c_str());
  }
  if(clockLabel && millis()-lastClock>1000) {
    lastClock=millis();
    // PostgreSQL computes the profile's current UTC offset, including DST.
    struct tm local{};char text[8]="--:--";
    time_t now=time(nullptr);
    if(now>1700000000 && state["timezoneOffsetMinutes"].is<int>()) {
      now+=state["timezoneOffsetMinutes"].as<int>()*60;
      gmtime_r(&now,&local);strftime(text,sizeof(text),"%H:%M",&local);
    }
    lv_label_set_text(clockLabel,text);
  }
  if(!sos() && !busy()) {
    if(hasQuery() && millis()-lastDelivery>6000 && state["pendingQuery"]["delivered_at"].isNull()) {
      lastDelivery=millis();send("delivered",state["pendingQuery"]["id"].as<String>());
    } else if(!hasQuery() && !state["followUp"].isNull() && state["followUp"]["askedAt"].isNull() &&
      remaining(state["followUp"]["dueAt"])<=0 && millis()-lastPrompt>6000) {
      lastPrompt=millis();send("prompt",state["followUp"]["id"].as<String>());
    }
  }
  static uint32_t lastRender=0;
  if(millis()-lastRender>500) {lastRender=millis();render();}
}
