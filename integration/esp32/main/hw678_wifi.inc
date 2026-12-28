// Wired console only. Keep the existing setup and try a protected network before saving.
typedef struct {char ssid[33], pass[64];} usb_network_t;
static atomic_bool usb_joining;
static void usb_wipe(void *ptr,size_t len){
    volatile unsigned char *p=ptr;
    while(len--)*p++=0;
}
static bool usb_decode(const char *src,size_t n,char *out,size_t cap){
    const char digits[]="0123456789abcdef";
    if(!n||n%2||n/2>=cap)return false;
    for(size_t i=0;i<n;i+=2){
        const char *hi=strchr(digits,src[i]), *lo=strchr(digits,src[i+1]);
        if(!hi||!lo)return false;
        unsigned v=(hi-digits)*16+(lo-digits);
        if(v<32||v==127)return false;
        out[i/2]=(char)v;
    }
    out[n/2]=0;
    return true;
}
static const char *usb_try_network(const usb_network_t *net){
    if(!config_setup_complete()||config_setup_held()||!config_is_provisioned())return "SETUP";
    char current[33];
    if(wifi_mgr_connected_ssid(current,sizeof current)&&!strcmp(current,net->ssid))return config_set_str("curtain_pref",net->ssid)?"ONLINE":"STORAGE";
    wifi_known_list_t *list=wifi_known_snapshot();
    if(!list)return "STORAGE";
    bool found=false;
    wifi_known_auth_t kind=WIFI_KNOWN_AUTH_PSK;
    for(int i=0;i<list->count;i++){
        if(!strcmp(list->nets[i].ssid,net->ssid)){
            found=true;
            if(list->nets[i].auth==WIFI_KNOWN_AUTH_SAE)kind=WIFI_KNOWN_AUTH_SAE;
        }
    }
    bool full=!found && list->count>=WIFI_KNOWN_MAX;
    wifi_known_drop(list);
    if(full)return "FULL";
    wifi_mgr_disconnect();
    atomic_store(&s_link_wifi_left,true);
    if(!wifi_mgr_connect(net->ssid,net->pass,kind,35000)){
        const char *why=wifi_mgr_last_join_failure();
        const char *result=!strcmp(why,"wrong_password")?"PASSWORD":
            !strcmp(why,"not_found")?"MISSING":!strcmp(why,"no_ip")?"DHCP":
            !strcmp(why,"unsupported_security")?"SECURITY":"FAILED";
        wifi_mgr_disconnect();
        return result;
    }
    char active[33];
    if(!wifi_mgr_connected_ssid(active,sizeof active)||strcmp(active,net->ssid)){
        wifi_mgr_disconnect();
        return "FAILED";
    }
    if(!remember_joined_wifi(net->ssid,net->pass,joined_kind(net->ssid,kind))){
        wifi_mgr_disconnect();
        return "STORAGE";
    }
    (void)wifi_known_trial_end();
    persist_connected_wifi_channel();
    return config_set_str("curtain_pref",net->ssid)?"SAVED":"PREF";
}
static void usb_join_task(void *arg){
    const char *answer="BUSY";
    if(provision_gate_take()){
        answer=usb_try_network(arg);
        operation_gate_give();
    }
    usb_wipe(arg,sizeof(usb_network_t));
    free(arg);
    atomic_store(&usb_joining,false);
    printf("@WIFI %s\n",answer);
    fflush(stdout);
    vTaskDelete(NULL);
}
void hw678_wifi_add(const char *payload){
    const char *sep=strchr(payload,':');
    usb_network_t *net=calloc(1,sizeof(*net));
    if(!net){printf("@WIFI BUSY\n");return;}
    const char *error="INVALID";
    if(sep && usb_decode(payload,sep-payload,net->ssid,sizeof net->ssid)
       && usb_decode(sep+1,strlen(sep+1),net->pass,sizeof net->pass)
       && strlen(net->pass)>=8){
        error="BUSY";
        if(!atomic_exchange(&usb_joining,true)){
            if(xTaskCreate(usb_join_task,"usb_wifi",12288,net,4,NULL)==pdPASS)return;
            atomic_store(&usb_joining,false);
        }
    }
    usb_wipe(net,sizeof(*net));free(net);
    printf("@WIFI %s\n",error);
}
