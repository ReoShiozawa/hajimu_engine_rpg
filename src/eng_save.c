#ifndef _WIN32
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#endif
/**
 * src/eng_save.c — セーブ/ロード + フラグ/変数管理
 *
 * セーブデータは ~/.hajimu/saves/save_{slot}.dat に保存する。
 * 簡易バイナリ形式: 固定ヘッダー + アクター配列 + アイテム在庫 + フラグ + 変数。
 *
 * Copyright (c) 2026 Reo Shiozawa — MIT License
 */
#include "eng_rpg.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <errno.h>
#include <stddef.h>
#include <limits.h>
#ifndef _WIN32
#include <unistd.h>
#endif
#ifdef _WIN32
#  include <windows.h>
#  include <fcntl.h>
#  include <io.h>
#  include <direct.h>   /* _mkdir */
#endif

/* ── フラグ・変数 (線形探索ハッシュ) ─────────────────────*/
typedef struct { char key[RPG_KEY_LEN]; bool  val; bool used; } FlagEntry;
typedef struct { char key[RPG_KEY_LEN]; double val; bool used; } VarEntry;

static FlagEntry g_flags[RPG_MAX_FLAGS];
static VarEntry  g_vars[RPG_MAX_VARS];

void rpg_flag_set(const char* key, bool val) {
    for (int i = 0; i < RPG_MAX_FLAGS; ++i) {
        if (!g_flags[i].used || strcmp(g_flags[i].key, key) == 0) {
            strncpy(g_flags[i].key, key, RPG_KEY_LEN-1);
            g_flags[i].val  = val;
            g_flags[i].used = true;
            return;
        }
    }
}
bool rpg_flag_get(const char* key) {
    for (int i = 0; i < RPG_MAX_FLAGS; ++i)
        if (g_flags[i].used && strcmp(g_flags[i].key, key) == 0)
            return g_flags[i].val;
    return false;
}
void rpg_var_set(const char* key, double val) {
    for (int i = 0; i < RPG_MAX_VARS; ++i) {
        if (!g_vars[i].used || strcmp(g_vars[i].key, key) == 0) {
            strncpy(g_vars[i].key, key, RPG_KEY_LEN-1);
            g_vars[i].val  = val;
            g_vars[i].used = true;
            return;
        }
    }
}
double rpg_var_get(const char* key) {
    for (int i = 0; i < RPG_MAX_VARS; ++i)
        if (g_vars[i].used && strcmp(g_vars[i].key, key) == 0)
            return g_vars[i].val;
    return 0.0;
}

/* ── セーブファイルパス ──────────────────────────────────*/
/* Public slots are 1..9. Retain old slot 0 for existing games. */
static bool save_path(int slot, char* buf, size_t n, bool create_dirs) {
    if (slot < 0 || slot > RPG_SAVE_SLOTS) return false;
    const char* home = getenv("HOME");
#ifdef _WIN32
    if (!home || !*home) home = getenv("USERPROFILE");
#endif
    if (!home || !*home) return false;
    if (create_dirs) {
        const char* dirs[] = {".hajimu", ".hajimu/saves"};
        for (size_t i = 0; i < 2; ++i) {
            int len = snprintf(buf, n, "%s/%s", home, dirs[i]);
            if (len < 0 || (size_t)len >= n) return false;
#ifdef _WIN32
            int result = _mkdir(buf);
#else
            int result = mkdir(buf, 0700);
#endif
            if (result && errno != EEXIST) return false;
        }
    }
    int len = snprintf(buf, n, "%s/.hajimu/saves/save_%02d.dat", home, slot);
    return len >= 0 && (size_t)len < n;
}

/* v1 actor/flag/variable layout is unchanged; v2 appends gold + inventory. */
#define SAVE_MAGIC 0x52504753U
typedef struct { uint32_t magic, version, actor_count, flag_count, var_count; } SaveHeader;
typedef struct {
    int gold;
    int ids[RPG_MAX_INVENTORY], counts[RPG_MAX_INVENTORY];
} Wallet;

bool rpg_save(int slot) {
    char path[4096], temporary[sizeof(path)+64];
    if (!save_path(slot,path,sizeof(path),true)) return false;
    /* Use a distinct exclusive file per attempt; orphaned files cannot block later saves. */
    FILE* f = NULL;
#ifdef _WIN32
    for (unsigned i=0; !f && i<128; ++i) {
        snprintf(temporary,sizeof(temporary),"%s.%lu.%llu.%u.tmp",path,
                 (unsigned long)GetCurrentProcessId(),(unsigned long long)GetTickCount64(),i);
        /* MSVCRT does not implement the C11 "x" fopen flag on all runners. */
        int fd=_open(temporary,_O_WRONLY|_O_CREAT|_O_EXCL|_O_BINARY|_O_NOINHERIT,_S_IREAD|_S_IWRITE);
        if (fd>=0) {
            f=_fdopen(fd,"wb");
            if (!f) { _close(fd); remove(temporary); }
            break;
        }
        if (errno!=EEXIST) break;
    }
#else
    snprintf(temporary,sizeof(temporary),"%s.XXXXXX",path);
    int fd=mkstemp(temporary);
    if (fd>=0) {
        f=fdopen(fd,"wb");
        if (!f) { close(fd); remove(temporary); }
    }
#endif
    if (!f) return false;
    SaveHeader hdr = {SAVE_MAGIC,2,RPG_MAX_ACTORS,RPG_MAX_FLAGS,RPG_MAX_VARS};
    Wallet wallet = {0};
    wallet.gold = rpg_gold_get();
    rpg_inventory_list(wallet.ids,wallet.counts,RPG_MAX_INVENTORY);
    bool ok = fwrite(&hdr,sizeof(hdr),1,f)==1;
    for (int i=1; ok && i<=RPG_MAX_ACTORS; ++i)
        ok = fwrite(rpg_actor_get(i),sizeof(RPG_Actor),1,f)==1;
    ok = ok && fwrite(g_flags,sizeof(g_flags),1,f)==1 &&
         fwrite(g_vars,sizeof(g_vars),1,f)==1 && fwrite(&wallet,sizeof(wallet),1,f)==1;
    if (fclose(f)) ok = false;
#ifdef _WIN32
    if (ok) ok = MoveFileExA(temporary,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
    if (ok) ok = rename(temporary,path)==0;
#endif
    if (!ok) remove(temporary);
    return ok;
}

/* Inspect serialized bools as object representations before using them. */
static bool valid_boolean(const void *bytes) {
    const bool no=false, yes=true;
    return !memcmp(bytes,&no,sizeof(no)) || !memcmp(bytes,&yes,sizeof(yes));
}

bool rpg_load(int slot) {
    char path[4096];
    if (!save_path(slot,path,sizeof(path),false)) return false;
    FILE* f = fopen(path,"rb");
    if (!f) return false;
    SaveHeader hdr;
    RPG_Actor actors[RPG_MAX_ACTORS];
    FlagEntry flags[RPG_MAX_FLAGS];
    VarEntry vars[RPG_MAX_VARS];
    Wallet wallet = {0};
    bool ok = fread(&hdr,sizeof(hdr),1,f)==1 && hdr.magic==SAVE_MAGIC &&
        (hdr.version==1 || hdr.version==2) && hdr.actor_count==RPG_MAX_ACTORS &&
        hdr.flag_count==RPG_MAX_FLAGS && hdr.var_count==RPG_MAX_VARS &&
        fread(actors,sizeof(actors),1,f)==1 && fread(flags,sizeof(flags),1,f)==1 &&
        fread(vars,sizeof(vars),1,f)==1 && (hdr.version==1 || fread(&wallet,sizeof(wallet),1,f)==1) &&
        fgetc(f)==EOF && !ferror(f);
    if (fclose(f)) ok = false;
    if (!ok || wallet.gold < 0) return false;
    for (int i=0; i<RPG_MAX_ACTORS; ++i)
        if (!memchr(actors[i].name,0,sizeof(actors[i].name)) || !valid_boolean(&actors[i].alive)) return false;
    for (int i=0; i<RPG_MAX_FLAGS; ++i)
        if (!memchr(flags[i].key,0,sizeof(flags[i].key)) || !valid_boolean(&flags[i].used) ||
            !valid_boolean(&flags[i].val)) return false;
    for (int i=0; i<RPG_MAX_VARS; ++i)
        if (!memchr(vars[i].key,0,sizeof(vars[i].key)) || !valid_boolean(&vars[i].used)) return false;
    bool seen[RPG_MAX_ITEMS+1] = {false};
    for (int i=0; i<RPG_MAX_INVENTORY; ++i) {
        int id=wallet.ids[i], count=wallet.counts[i];
        if (!id && !count) continue;
        if (id <= 0 || id > RPG_MAX_ITEMS || count<=0 || seen[id]) return false;
        seen[id]=true;
    }
    /* Commit only after the entire file has been read and validated. */
    for (int i=0; i<RPG_MAX_ACTORS; ++i) rpg_actor_set(i+1,&actors[i]);
    memcpy(g_flags,flags,sizeof(flags)); memcpy(g_vars,vars,sizeof(vars));
    /* v1 did not store these values: preserve the historical v1 behaviour. */
    if (hdr.version==2) {
        int ids[RPG_MAX_INVENTORY], counts[RPG_MAX_INVENTORY];
        int n=rpg_inventory_list(ids,counts,RPG_MAX_INVENTORY);
        for (int i=0;i<n;++i) rpg_inventory_remove(ids[i],counts[i]);
        for (int i=0;i<RPG_MAX_INVENTORY;++i)
            if (wallet.ids[i]) rpg_inventory_add(wallet.ids[i],wallet.counts[i]);
        rpg_gold_set(wallet.gold);
    }
    return true;
}

bool rpg_save_exists(int slot) {
    char path[4096];
    if (!save_path(slot,path,sizeof(path),false)) return false;
    FILE* f=fopen(path,"rb");
    if (!f) return false;
    fclose(f); return true;
}
void rpg_save_delete(int slot) {
    char path[4096];
    if (save_path(slot,path,sizeof(path),false)) remove(path);
}
