#pragma once
#include <WiFi.h>
#include "esp_http_server.h"
#include "esp_random.h"
#include "cJSON.h"
#include "phone_page.h"
#include "phrase_store.h"

SemaphoreHandle_t controlMutex = nullptr;
static char phoneToken[33];
static const char *AP_PASSWORD="FlirtBot2026!";
static httpd_handle_t phoneServer=nullptr;
struct ControlGuard {
    ControlGuard() { xSemaphoreTake(controlMutex,portMAX_DELAY); }
    bool held=true;
    void release() { if(held) { xSemaphoreGive(controlMutex); held=false; } }
    ~ControlGuard() { release(); }
};
static esp_err_t sendJson(httpd_req_t *r,cJSON *obj,const char *status="200 OK") {
    char *out=cJSON_PrintUnformatted(obj); cJSON_Delete(obj);
    httpd_resp_set_status(r,status); httpd_resp_set_type(r,"application/json; charset=utf-8");
    httpd_resp_set_hdr(r,"Cache-Control","no-store");
    esp_err_t err=httpd_resp_send(r,out?out:"{}",HTTPD_RESP_USE_STRLEN); free(out); return err;
}
static esp_err_t apiError(httpd_req_t *r,const char *code,const char *status="400 Bad Request") {
    ESP_LOGW(TAG,"HTTP %s error=%s",r->uri,code);
    cJSON *o=cJSON_CreateObject(); cJSON_AddStringToObject(o,"error",code); sendJson(r,o,status); return ESP_FAIL; // Close: rejected POST bodies may still be unread.
}
static bool integer(cJSON *,const char *,int,int,int &);
#include "alarm_store.h"
#include "countdown.h"
// Only this low-priority worker reads status metadata from SD. Never hold
// controlMutex while doing disk I/O; HTTP and physical input use RAM snapshots.
struct PhoneMetadata {
    uint32_t id=0, checkedAt=0;
    bool known=false, exists[2]={}, valid[2]={}, spaceKnown=false;
    double seconds[2]={};
    uint64_t total=0, used=0;
};
static PhoneMetadata phoneMetadata; // Protected by controlMutex.
static void phoneMetadataTask(void *) {
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(2000));
        uint32_t id=0;
        {
            ControlGuard guard;
            if (!sdReady || recordingBusy.load() || audioPlaying.load()) continue;
            if (!phrases[mode].empty()) id=phrases[mode][messageIndex].id;
        }
        if (xSemaphoreTake(sdMutex,0)!=pdTRUE) continue;
        PhoneMetadata next;
        next.id=id; next.known=id!=0;
        for (int lang=0; id && lang<2; ++lang) {
            char path[64]; voicePath(id,lang,path,sizeof(path));
            next.exists[lang]=SD.exists(path);
            File f=SD.open(path,FILE_READ); WavInfo w;
            next.valid[lang]=f && parseWav(f,w);
            if (next.valid[lang]) next.seconds[lang]=(double)w.dataSize/(w.sampleRate*w.channels*2);
            f.close();
        }
        next.total=SD.totalBytes(); next.used=SD.usedBytes();
        next.spaceKnown=next.total>0 && next.used<=next.total;
        next.checkedAt=millis();
        xSemaphoreGive(sdMutex);
        { ControlGuard guard; phoneMetadata=next; }
    }
}
static cJSON *stateJson() {
    cJSON *o=cJSON_CreateObject();
    cJSON_AddNumberToObject(o,"mode",mode); cJSON_AddNumberToObject(o,"language",language);
    cJSON_AddNumberToObject(o,"index",messageIndex);
    cJSON_AddNumberToObject(o,"id",phrases[mode].empty()?0:phrases[mode][messageIndex].id);
    cJSON_AddNumberToObject(o,"revision",libraryRevision); cJSON_AddNumberToObject(o,"limit",MAX_PHRASES);
    cJSON_AddBoolToObject(o,"writable",libraryWritable);
    cJSON_AddBoolToObject(o,"busy",recordingBusy.load());
    cJSON_AddBoolToObject(o,"playing",audioPlaying.load()); cJSON_AddBoolToObject(o,"sd",sdReady);
    cJSON_AddNumberToObject(o,"recording",recordingStatus.load()); cJSON_AddNumberToObject(o,"audio",audioStatus.load());
    cJSON_AddStringToObject(o,"token",phoneToken);
    cJSON_AddNumberToObject(o,"volume",speakerVolume.load());
    const auto &metadata=phoneMetadata;
    bool inspect=sdReady && metadata.known && millis()-metadata.checkedAt<5000;
    cJSON *all=cJSON_AddArrayToObject(o,"phrases");
    for(int m=0;m<2;++m) for(const auto &e:phrases[m]) {
        cJSON *p=cJSON_CreateObject(); cJSON_AddItemToArray(all,p);
        cJSON_AddNumberToObject(p,"id",e.id); cJSON_AddNumberToObject(p,"mode",m);
        cJSON_AddStringToObject(p,"en",e.text.en); cJSON_AddStringToObject(p,"zh",e.text.zh);
        cJSON_AddStringToObject(p,"pinyin",e.text.pinyin);
        char path[64]; voicePath(e.id,0,path,sizeof(path)); cJSON_AddStringToObject(p,"wavEn",path);
        voicePath(e.id,1,path,sizeof(path)); cJSON_AddStringToObject(p,"wavZh",path);
        cJSON *voices=cJSON_AddArrayToObject(p,"voices");
        for(int lang=0;lang<2;++lang) {
            cJSON *a=cJSON_CreateObject(); cJSON_AddItemToArray(voices,a);
            bool inspectVoice=inspect && e.id==metadata.id;
            cJSON_AddBoolToObject(a,"known",inspectVoice);
            if(inspectVoice) {
                cJSON_AddBoolToObject(a,"exists",metadata.exists[lang]);
                cJSON_AddBoolToObject(a,"valid",metadata.valid[lang]);
                if(metadata.valid[lang]) cJSON_AddNumberToObject(a,"seconds",metadata.seconds[lang]);
            }
        }
    }
    alarmState(o);
    cJSON_AddBoolToObject(o,"sdSpaceKnown",metadata.spaceKnown);
    if(metadata.spaceKnown) {
        cJSON_AddNumberToObject(o,"sdTotal",metadata.total);
        cJSON_AddNumberToObject(o,"sdUsed",metadata.used);
    }
    countdownState(o);
    return o;
}
static bool integer(cJSON *o,const char *key,int low,int high,int &out) {
    cJSON *v=cJSON_GetObjectItemCaseSensitive(o,key);
    if(!cJSON_IsNumber(v)||v->valuedouble<low||v->valuedouble>high||v->valuedouble!=v->valueint) return false;
    out=v->valueint; return true;
}
static esp_err_t phoneGet(httpd_req_t *r) { uint32_t started=millis(); cJSON *o; { ControlGuard guard; o=stateJson(); } if(millis()-started>250) ESP_LOGW(TAG,"HTTP state slow: %lu ms",(unsigned long)(millis()-started)); return sendJson(r,o); }
static const char *applyAction(cJSON *o) {
    const char *action=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o,"action"));
    if(action && !strncmp(action,"countdown",9)) return countdownAction(o,action);
    if(action && !strcmp(action,"syncTime")) return alarmAction(o,action);
    if(recordingBusy.load()) return "busy";
    if(action && !strncmp(action,"alarm",5)) return alarmAction(o,action);
    int m,l,id,revision;
    if(!action || !integer(o,"mode",0,1,m) || !integer(o,"language",0,1,l) ||
       !integer(o,"id",0,INT32_MAX,id) || !integer(o,"revision",0,INT32_MAX,revision)) return "invalid";
    if(!strcmp(action,"volume")) {
        int percent; if(!integer(o,"volume",0,100,percent)) return "invalid";
        if(speakerVolume.load()!=percent && volumePreferences.putUInt("volume",percent)!=4) return "save_failed";
        speakerVolume.store(percent); return nullptr;
    }
    if((uint32_t)revision!=libraryRevision) return "conflict";
    auto &list=phrases[m];
    auto it=std::find_if(list.begin(),list.end(),[id](const Entry &e){return e.id==(uint32_t)id;});
    int index=it-list.begin();
    bool add=!strcmp(action,"add"), select=!strcmp(action,"select"), play=!strcmp(action,"play");
    if(!add && it==list.end() && !(select && id==0 && list.empty())) return "missing";
    if(!strcmp(action,"deleteVoice")) {
        if(!sdReady) return "readonly";
        if(xSemaphoreTake(sdMutex,0)!=pdTRUE) return "sd_busy";
        char path[64], backup[80]; voicePath(id,l,path,sizeof(path));
        recoverPhraseVoice(path); snprintf(backup,sizeof(backup),"%s.bak",path);
        bool ok=!SD.exists(backup) && (!SD.exists(path)||SD.remove(path));
        xSemaphoreGive(sdMutex); return ok?nullptr:"save_failed";
    }
    if(select||play) {
        if(mode!=m||language!=l||messageIndex!=index) stopAudio();
        mode=(BotMode)m; language=(Language)l; messageIndex=list.empty()?0:index;
        expressionStarted=millis(); if(play) requestCurrentAudio(); return nullptr;
    }
    bool save=!strcmp(action,"save"), del=!strcmp(action,"delete"), move=!strcmp(action,"move");
    if(!add&&!save&&!del&&!move) return "invalid";
    if(!sdReady||!libraryWritable) return "readonly";
    if(add && list.size()>=MAX_PHRASES) return "limit";
    Phrase text={}; int direction=0;
    if(add||save) {
        const char *en=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o,"en"));
        const char *zh=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o,"zh"));
        const char *py=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o,"pinyin"));
        if(!validText(en,241,true)||!validText(zh,721,false)||!validText(py,241,true)) return "text";
        strcpy(text.en,en); strcpy(text.zh,zh); strcpy(text.pinyin,py);
    }
    if(move && (!integer(o,"direction",-1,1,direction)||direction==0||index+direction<0||index+direction>=(int)list.size())) return "invalid";
    // Nonblocking acquisition avoids stalling the main loop / B release while audio owns SD.
    if(xSemaphoreTake(sdMutex,0)!=pdTRUE) return "sd_busy";
    std::vector<Entry> candidate[2]={phrases[0],phrases[1]};
    uint32_t nextId=nextPhraseId;
    uint32_t selected=phrases[mode].empty()?0:phrases[mode][messageIndex].id;
    if(add) {
        while(nextId<INT32_MAX && !unusedVoiceId(nextId)) ++nextId;
        if(nextId>=INT32_MAX) { xSemaphoreGive(sdMutex); return "limit"; }
        candidate[m].push_back({nextId++,text});
    } else if(save) candidate[m][index].text=text;
    else if(del) candidate[m].erase(candidate[m].begin()+index); // WAVs deliberately retained.
    else std::swap(candidate[m][index],candidate[m][index+direction]);
    bool ok=commitLibrary(candidate,nextId);
    xSemaphoreGive(sdMutex);
    if(!ok) return "save_failed";
    stopAudio();
    phrases[0]=std::move(candidate[0]); phrases[1]=std::move(candidate[1]);
    if(add) { mode=(BotMode)m; selected=nextId-1; }
    auto &current=phrases[mode];
    auto selectedIt=std::find_if(current.begin(),current.end(),[selected](const Entry &e){return e.id==selected;});
    messageIndex=selectedIt==current.end()?0:selectedIt-current.begin();
    expressionStarted=millis(); return nullptr;
}
static esp_err_t phonePost(httpd_req_t *r) {
    char token[40]={};
    if(httpd_req_get_hdr_value_str(r,"X-FlirtBot-Token",token,sizeof(token))!=ESP_OK || strcmp(token,phoneToken)) return apiError(r,"token","403 Forbidden");
    if(r->content_len<=0||r->content_len>4096) return apiError(r,"too_large","413 Payload Too Large");
    char *body=(char *)calloc(r->content_len+1,1);
    if(!body) return apiError(r,"memory","503 Service Unavailable");
    size_t got=0; uint32_t started=millis();
    while(got<r->content_len) { if(millis()-started>10000) { free(body); return apiError(r,"timeout","408 Request Timeout"); } int n=httpd_req_recv(r,body+got,r->content_len-got); if(n<=0) { free(body); return apiError(r,"timeout","408 Request Timeout"); } got+=n; }
    if(memchr(body,0,got)||strstr(body,"\\u0000")) { free(body); return apiError(r,"text"); }
    cJSON *o=cJSON_ParseWithOpts(body,nullptr,true); free(body);
    if(!cJSON_IsObject(o)) { cJSON_Delete(o); return apiError(r,"invalid"); }
    ControlGuard guard; const char *error=applyAction(o);
    ESP_LOGI(TAG,"HTTP action=%s result=%s elapsed=%lu ms",cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o,"action")) ?: "?",error ?: "ok",(unsigned long)(millis()-started)); cJSON_Delete(o);
    if(error) { guard.release(); return apiError(r,error,(!strcmp(error,"busy")||!strcmp(error,"conflict"))?"409 Conflict":"400 Bad Request"); }
    cJSON *result=stateJson(); guard.release(); return sendJson(r,result);
}
static esp_err_t phoneHome(httpd_req_t *r) {
    httpd_resp_set_type(r,"text/html; charset=utf-8"); httpd_resp_set_hdr(r,"Cache-Control","no-store");
    httpd_resp_set_hdr(r,"X-Content-Type-Options","nosniff");
    return httpd_resp_send(r,PHONE_PAGE,HTTPD_RESP_USE_STRLEN);
}
#include "pinyin_data.h"
static esp_err_t phonePinyin(httpd_req_t *r){httpd_resp_set_type(r,"application/javascript; charset=utf-8");httpd_resp_set_hdr(r,"Content-Encoding","gzip");return httpd_resp_send(r,(const char*)PINYIN_DATA,sizeof(PINYIN_DATA));}

// Non-static so ai_mode.cpp can stop/start these during AI-mode isolation.
void startFlirtBotAp() {
    WiFi.mode(WIFI_AP); WiFi.softAPConfig(IPAddress(192,168,4,1),IPAddress(192,168,4,1),IPAddress(255,255,255,0));
    if(!WiFi.softAP("FlirtBot",AP_PASSWORD,6,false,4)) { ESP_LOGE(TAG,"Wi-Fi AP failed"); return; }
    ESP_LOGI(TAG,"FlirtBot AP started");
}
void stopFlirtBotAp() {
    WiFi.softAPdisconnect(true);
    ESP_LOGI(TAG,"FlirtBot AP stopped");
}
void startPhoneServer() {
    if(phoneServer) return;
    httpd_config_t cfg=HTTPD_DEFAULT_CONFIG(); cfg.stack_size=16384; cfg.max_open_sockets=4;
    cfg.recv_wait_timeout=3; cfg.send_wait_timeout=3; cfg.lru_purge_enable=true;
    if(httpd_start(&phoneServer,&cfg)!=ESP_OK) { ESP_LOGE(TAG,"HTTP start failed"); return; }
    httpd_uri_t home={}; home.uri="/"; home.method=HTTP_GET; home.handler=phoneHome; httpd_register_uri_handler(phoneServer,&home);
    httpd_uri_t get={}; get.uri="/api/state"; get.method=HTTP_GET; get.handler=phoneGet; httpd_register_uri_handler(phoneServer,&get);
    httpd_uri_t post={}; post.uri="/api/control"; post.method=HTTP_POST; post.handler=phonePost; httpd_register_uri_handler(phoneServer,&post);
    httpd_uri_t py={};py.uri="/pinyin.js";py.method=HTTP_GET;py.handler=phonePinyin;httpd_register_uri_handler(phoneServer,&py);
    ESP_LOGI(TAG,"Phone server started");
}
void stopPhoneServer() {
    if(!phoneServer) return;
    httpd_stop(phoneServer);
    phoneServer=nullptr;
    ESP_LOGI(TAG,"Phone server stopped");
}

static void setupPhoneControl() {
    controlMutex=xSemaphoreCreateMutex(); configASSERT(controlMutex);
    loadLibrary();
    loadAlarms();
    if(volumePreferences.begin("flirtbot",false)) speakerVolume.store(min((uint32_t)100,volumePreferences.getUInt("volume",100)));
    snprintf(phoneToken,sizeof(phoneToken),"%08lx%08lx%08lx%08lx",(unsigned long)esp_random(),(unsigned long)esp_random(),(unsigned long)esp_random(),(unsigned long)esp_random());
    startFlirtBotAp();
    startPhoneServer();
    if(xTaskCreatePinnedToCore(phoneMetadataTask,"FlirtBotStatus",4096,nullptr,1,nullptr,0)!=pdPASS)
        ESP_LOGE(TAG,"Phone metadata task failed");
    ESP_LOGI(TAG,"Phone control ready: FlirtBot http://192.168.4.1 (RGB remains disabled)");
}
