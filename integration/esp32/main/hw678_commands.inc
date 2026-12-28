// Only the two fixed actions and read-only status are exposed to Muse.
cJSON *hw678_command(const char *name,cJSON *params){
 bool close_it=!strcmp(name,"curtain.close");
 bool status=!strcmp(name,"curtain.status");
 if(!close_it&&!status&&strcmp(name,"curtain.open"))return NULL;
 const char *error=NULL;
 bool bound=configured();
 if(params&&(!cJSON_IsObject(params)||params->child))error="No parameters allowed";
 else if(!status&&!bound)error="Bind the curtain over USB first";
 else if(!status&&!request_move(close_it))error="Curtain busy or unavailable";
 cJSON *response=cJSON_CreateObject();
 cJSON_AddBoolToObject(response,"ok",!error);
 if(error){
  cJSON *e=cJSON_AddObjectToObject(response,"error");
  cJSON_AddStringToObject(e,"code","curtain_refused");
  cJSON_AddStringToObject(e,"message",error);
 }else{
  cJSON *p=cJSON_AddObjectToObject(response,"payload");
  cJSON_AddBoolToObject(p,"bound",bound);
  if(status)cJSON_AddStringToObject(p,"last_ble_result",result());
  else cJSON_AddStringToObject(p,"queued",close_it?"close":"open");
 }
 return response;
}
