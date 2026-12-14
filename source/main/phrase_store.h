#pragma once
// Reject malformed UTF-8, overlong encodings, surrogates, control characters,
// and embedded NUL. English/pinyin use printable ASCII for the OLED font.
static bool validText(const char *s, size_t capacity, bool ascii) {
    if (!s) return false;
    size_t len = strlen(s);
    if (!len || len >= capacity) return false;
    const unsigned char *p = (const unsigned char *)s;
    while (*p) {
        uint32_t cp = *p++; int tail = 0; uint32_t minimum = 0;
        if (cp < 0x80) { if (cp < 32 || cp == 127) return false; continue; }
        if (ascii) return false;
        if (cp >= 0xc2 && cp <= 0xdf) { cp &= 31; tail=1; minimum=0x80; }
        else if (cp >= 0xe0 && cp <= 0xef) { cp &= 15; tail=2; minimum=0x800; }
        else if (cp >= 0xf0 && cp <= 0xf4) { cp &= 7; tail=3; minimum=0x10000; }
        else return false;
        for (int i=0;i<tail;++i) { if ((*p & 0xc0)!=0x80) return false; cp=(cp<<6)|(*p++&63); }
        if (cp<minimum || cp>0x10ffff || (cp>=0xd800 && cp<=0xdfff) || (cp>=0x80 && cp<=0x9f)) return false;
    }
    return true;
}
struct PhraseDisk { uint32_t magic; uint32_t version; Phrase phrase; uint32_t hash; };
static uint32_t phraseHash(const PhraseDisk &d) {
    return hashBytes(2166136261U, (const uint8_t *)&d, offsetof(PhraseDisk, hash));
}
static bool readPhraseDisk(const char *path, PhraseDisk &d) {
    File f = SD.open(path, FILE_READ);
    bool ok = f && f.size()==sizeof(d) && f.read((uint8_t *)&d,sizeof(d))==sizeof(d);
    f.close();
    return ok && d.magic==0x46425048 && d.version==1 && d.hash==phraseHash(d) &&
        memchr(d.phrase.en,0,sizeof(d.phrase.en)) && memchr(d.phrase.zh,0,sizeof(d.phrase.zh)) &&
        memchr(d.phrase.pinyin,0,sizeof(d.phrase.pinyin)) &&
        validText(d.phrase.en,sizeof(d.phrase.en),true) && validText(d.phrase.zh,sizeof(d.phrase.zh),false) &&
        validText(d.phrase.pinyin,sizeof(d.phrase.pinyin),true);
}
static void phrasePath(int slot,char *p) { snprintf(p,48,"/fb_phrase_%02d.dat",slot); }
// .bak is a recovery journal, not a second editable version. A verified main
// file wins; otherwise the previous valid file wins. Incomplete .tmp is ignored.
static bool recoverText(int slot, PhraseDisk &d) {
    char path[48], bak[56]; phrasePath(slot,path); snprintf(bak,sizeof(bak),"%s.bak",path);
    if (readPhraseDisk(path,d)) return true;
    if (!readPhraseDisk(bak,d)) return false;
    return true;
}

// Two independently checksummed snapshots. Write only the inactive slot and
// publish RAM after flush + complete readback. Never remove the active slot.
struct LibraryHeader { uint32_t magic, version, generation, nextId, count[2], hash; };
static int activeLibrary = -1;
static const char *libraryPaths[] = {"/fb_library_a.dat", "/fb_library_b.dat"};
static uint32_t libraryHash(const LibraryHeader &h, const std::vector<Entry> lists[2]) {
    uint32_t hash=hashBytes(2166136261U,(const uint8_t *)&h,offsetof(LibraryHeader,hash));
    for(int m=0;m<2;++m) for(const auto &e:lists[m]) hash=hashBytes(hash,(const uint8_t *)&e,sizeof(e));
    return hash;
}
static bool readLibrary(int slot, LibraryHeader &h, std::vector<Entry> lists[2]) {
    File f=SD.open(libraryPaths[slot],FILE_READ);
    if(!f || f.read((uint8_t *)&h,sizeof(h))!=sizeof(h) || h.magic!=0x46424c32 || h.version!=2 ||
       h.generation==0 || h.generation>INT32_MAX || h.nextId<11 || h.nextId>INT32_MAX ||
       h.count[0]>MAX_PHRASES || h.count[1]>MAX_PHRASES ||
       f.size()!=sizeof(h)+(h.count[0]+h.count[1])*sizeof(Entry)) { f.close(); return false; }
    for(int m=0;m<2;++m) {
        lists[m].clear(); lists[m].resize(h.count[m]);
        for(auto &e:lists[m]) {
            if(f.read((uint8_t *)&e,sizeof(e))!=sizeof(e) || e.id==0 || e.id>=h.nextId ||
               (e.id<=10 && (e.id<=6 ? 0:1)!=m) ||
               !memchr(e.text.en,0,sizeof(e.text.en)) || !memchr(e.text.zh,0,sizeof(e.text.zh)) ||
               !memchr(e.text.pinyin,0,sizeof(e.text.pinyin)) ||
               !validText(e.text.en,241,true) || !validText(e.text.zh,721,false) || !validText(e.text.pinyin,241,true)) {
                f.close(); return false;
            }
        }
    }
    f.close();
    std::vector<uint32_t> ids;
    for(int m=0;m<2;++m) for(const auto &e:lists[m]) {
        if(std::find(ids.begin(),ids.end(),e.id)!=ids.end()) return false;
        ids.push_back(e.id);
    }
    return h.hash==libraryHash(h,lists);
}
// Caller owns SD mutex. On failure both RAM and the active snapshot stay intact.
static bool commitLibrary(const std::vector<Entry> lists[2], uint32_t nextId) {
    if(libraryRevision>=INT32_MAX) return false;
    int target=activeLibrary==0?1:0;
    LibraryHeader h={0x46424c32,2,libraryRevision+1,nextId,{(uint32_t)lists[0].size(),(uint32_t)lists[1].size()},0};
    h.hash=libraryHash(h,lists);
    if(SD.exists(libraryPaths[target]) && !SD.remove(libraryPaths[target])) return false;
    File f=SD.open(libraryPaths[target],FILE_WRITE);
    bool ok=f && f.write((const uint8_t *)&h,sizeof(h))==sizeof(h);
    for(int m=0;m<2 && ok;++m) for(const auto &e:lists[m])
        if(f.write((const uint8_t *)&e,sizeof(e))!=sizeof(e)) { ok=false; break; }
    if(f) { f.flush(); f.close(); }
    LibraryHeader check={}; std::vector<Entry> verify[2];
    ok=ok && readLibrary(target,check,verify) && check.hash==h.hash && check.generation==h.generation;
    if(!ok) { SD.remove(libraryPaths[target]); return false; }
    activeLibrary=target; libraryRevision=h.generation; nextPhraseId=nextId;
    return true;
}
static bool isCowbotGreeting(const char *text) {
    if (!text) return false;
    char normalized[80] = {};
    size_t n = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p && n + 1 < sizeof(normalized); ++p) {
        if (*p >= 'A' && *p <= 'Z') {
            normalized[n++] = (char)(*p - 'A' + 'a');
        } else if ((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9')) {
            normalized[n++] = (char)*p;
        }
    }
    normalized[n] = 0;
    return !strcmp(normalized, "hellocowbot") ||
           !strcmp(normalized, "helloimcowbot") ||
           !strcmp(normalized, "helloiamcowbot") ||
           !strcmp(normalized, "hiimcowbot") ||
           !strcmp(normalized, "imcowbot") ||
           !strcmp(normalized, "iamcowbot");
}

static bool isInterimFlirtBotGreeting(const char *text) {
    if (!text) return false;
    char normalized[80] = {};
    size_t n = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p && n + 1 < sizeof(normalized); ++p) {
        if (*p >= 'A' && *p <= 'Z') {
            normalized[n++] = (char)(*p - 'A' + 'a');
        } else if ((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9')) {
            normalized[n++] = (char)*p;
        }
    }
    normalized[n] = 0;
    return !strcmp(normalized, "imflirtbot");
}

static bool migrateCowbotGreeting() {
    for (auto &entry : phrases[0]) {
        if (entry.id == 1 && (isCowbotGreeting(entry.text.en) || isInterimFlirtBotGreeting(entry.text.en))) {
            snprintf(entry.text.en, sizeof(entry.text.en), "%s", "Hello I'm FlirtBot");
            return true;
        }
    }
    return false;
}

static void loadLibrary() {
    for(int i=0;i<6;++i) phrases[0].push_back({(uint32_t)i+1,greetings[i]});
    for(int i=0;i<4;++i) phrases[1].push_back({(uint32_t)i+7,flirts[i]});
    if(!sdReady) return;
    SDGuard guard;
    bool found=false, filesExist=false;
    for(int slot=0;slot<2;++slot) {
        filesExist |= SD.exists(libraryPaths[slot]);
        LibraryHeader h={}; std::vector<Entry> candidate[2];
        if(readLibrary(slot,h,candidate) && (!found || h.generation>libraryRevision)) {
            phrases[0]=std::move(candidate[0]); phrases[1]=std::move(candidate[1]);
            libraryRevision=h.generation; nextPhraseId=h.nextId; activeLibrary=slot; found=true;
        }
    }
    if(found) {
        libraryWritable=true;
        if(migrateCowbotGreeting() && !commitLibrary(phrases,nextPhraseId)) {
            libraryWritable=false;
            ESP_LOGE(TAG,"Greeting migration could not be saved; using updated text in RAM");
        }
    } else if(!filesExist) {
        for(int slot=0;slot<10;++slot) { PhraseDisk d={}; if(recoverText(slot,d)) phrases[slot<6?0:1][slot<6?slot:slot-6].text=d.phrase; }
        migrateCowbotGreeting();
        libraryWritable=commitLibrary(phrases,nextPhraseId);
    } else ESP_LOGE(TAG,"Library damaged: read-only defaults; preserve SD for recovery");
    ESP_LOGI(TAG,"Library revision=%lu greeting=%u flirting=%u writable=%d",
        (unsigned long)libraryRevision,(unsigned)phrases[0].size(),(unsigned)phrases[1].size(),libraryWritable);
    recoverAllPhraseVoices();
}
// Also inspect orphan recordings when allocating after snapshot recovery. An
// ID with any existing voice/journal is never recycled, including deleted rows.
static bool unusedVoiceId(uint32_t id) {
    char path[64], extra[80];
    for(int lang=0;lang<2;++lang) {
        voicePath(id,lang,path,sizeof(path));
        if(SD.exists(path)) return false;
        for(const char *suffix:{".bak",".tmp"}) {
            snprintf(extra,sizeof(extra),"%s%s",path,suffix);
            if(SD.exists(extra)) return false;
        }
    }
    return true;
}
