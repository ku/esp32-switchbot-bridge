#include <assert.h>
#include <stdbool.h>
#include <string.h>
#include "cJSON.h"
static bool bound=true,busy=false,closing=false;
static unsigned calls;
static bool configured(void){return bound;}
static bool request_move(bool close_it){if(busy)return false;calls++;closing=close_it;return true;}
static const char *result(void){return "ACCEPTED";}
#include "hw678_commands.inc"
static void check(const char *cmd,const char *json,bool ok){
 cJSON *params=json?cJSON_Parse(json):NULL;
 cJSON *reply=hw678_command(cmd,params);
 assert(reply&&cJSON_IsBool(cJSON_GetObjectItem(reply,"ok")));
 assert(!!cJSON_IsTrue(cJSON_GetObjectItem(reply,"ok"))==ok);
 assert(cJSON_IsObject(cJSON_GetObjectItem(reply,ok?"payload":"error")));
 cJSON_Delete(params);cJSON_Delete(reply);
}
int main(void){
 assert(!hw678_command("curtain.toggle",NULL));
 check("curtain.status",NULL,true);
 check("curtain.open","{\"address\":1}",false);
 check("curtain.close","[]",false);
 bound=false;check("curtain.open",NULL,false);
 bound=true;busy=true;check("curtain.close","{}",false);
 assert(!calls);
 busy=false;check("curtain.close","{}",true);assert(calls==1&&closing);
 check("curtain.open",NULL,true);assert(calls==2&&!closing);
 check("curtain.status","{}",true);assert(calls==2);
}
