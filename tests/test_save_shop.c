#ifdef NDEBUG
#undef NDEBUG
#endif
#include "eng_rpg.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(void) { /* Run with HOME pointing at a fresh test directory. */
    const char *home=getenv("HJP_TEST_HOME"); assert(home && !strcmp(home,getenv("HOME")));
    rpg_actor_init(1,"主人公",20,12,4,4,4);
    rpg_inventory_add(1,3); rpg_gold_set(120); rpg_flag_set("扉",true);
    assert(rpg_save(9)); assert(rpg_save_exists(9));
    rpg_gold_set(2); rpg_inventory_remove(1,3); rpg_flag_set("扉",false); rpg_actor_get(1)->hp=7;
    assert(rpg_load(9)); assert(rpg_gold_get()==120 && rpg_inventory_count(1)==3);
    assert(rpg_actor_get(1)->hp==20 && rpg_flag_get("扉"));
    assert(rpg_save(9)); char path[4200]; snprintf(path,sizeof(path),"%s/.hajimu/saves/save_09.dat",home);
    /* Older saves end just before the wallet and use version 1. */
    FILE *legacy=fopen(path,"rb"); assert(legacy && !fseek(legacy,0,SEEK_END));
    long length=ftell(legacy)-(long)((1+2*RPG_MAX_INVENTORY)*sizeof(int)); assert(length>1024);
    rewind(legacy); unsigned char *bytes=malloc((size_t)length); assert(bytes);
    assert(fread(bytes,1,(size_t)length,legacy)==(size_t)length); fclose(legacy);
    uint32_t version=1; memcpy(bytes+sizeof(version),&version,sizeof(version));
    legacy=fopen(path,"wb"); assert(legacy && fwrite(bytes,1,(size_t)length,legacy)==(size_t)length);
    fclose(legacy); free(bytes); rpg_gold_set(5); rpg_actor_get(1)->hp=1;
    assert(rpg_load(9) && rpg_gold_get()==5 && rpg_actor_get(1)->hp==20);
    rpg_gold_set(120); assert(rpg_save(9));
    /* An interrupted copy must not overwrite current gameplay state on load. */
    FILE *f=fopen(path,"rb"); assert(f); unsigned char first[1024]; assert(fread(first,1,sizeof(first),f)==sizeof(first)); fclose(f);
    f=fopen(path,"wb"); assert(f); assert(fwrite(first,1,sizeof(first),f)==sizeof(first)); fclose(f);
    rpg_actor_get(1)->hp=9; assert(!rpg_load(9) && rpg_actor_get(1)->hp==9);
    rpg_save_delete(9); assert(!rpg_save_exists(9) && !rpg_save(10));
    rpg_item_init(2,"薬","",0,1,2); rpg_inventory_add(2,INT_MAX);
    assert(!rpg_shop_buy(2,1) && rpg_gold_get()==120);
    assert(!rpg_shop_buy(2,INT_MAX) && rpg_inventory_count(2)==INT_MAX);
    rpg_inventory_remove(2,-3); assert(rpg_inventory_count(2)==INT_MAX);
    assert(!rpg_actor_get(2)->next_exp); rpg_gain_exp(2,1);
    assert(rpg_actor_get(2)->exp==0);
    assert(rpg_calc_damage(INT_MAX,0)>0);
    puts("save/shop tests passed");
}
