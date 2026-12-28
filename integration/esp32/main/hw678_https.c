#include <stdio.h>
#include "esp_https_server.h"
#include "esp_event.h"
#include "esp_system.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/pk.h"
#include "psa/crypto.h"
#include "hw678_control.h"

// Per-boot identity. DER is kept in RAM, never sent to the console or NVS.
static unsigned char crt[1024],key[256];
static bool identity(httpd_ssl_config_t *cfg,const char *id){
 psa_key_attributes_t attr=PSA_KEY_ATTRIBUTES_INIT;
 mbedtls_svc_key_id_t handle=MBEDTLS_SVC_KEY_ID_INIT;
 mbedtls_pk_context pk;
 mbedtls_x509write_cert x;
 mbedtls_pk_init(&pk);
 mbedtls_x509write_crt_init(&x);
 int rc=0;
 unsigned char sn[16];
 char dn[48];snprintf(dn,sizeof dn,"CN=%s",id);
#define TRY(expr) do{rc=(expr);if(rc)goto cleanup;}while(0)
 TRY(psa_crypto_init());
 psa_set_key_type(&attr,PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1));
 psa_set_key_bits(&attr,256);
 psa_set_key_algorithm(&attr,PSA_ALG_ECDSA(PSA_ALG_SHA_256));
 psa_set_key_usage_flags(&attr,PSA_KEY_USAGE_EXPORT|PSA_KEY_USAGE_SIGN_HASH|PSA_KEY_USAGE_SIGN_MESSAGE);
 TRY(psa_generate_key(&attr,&handle));
 TRY(mbedtls_pk_copy_from_psa(handle,&pk));
 TRY(psa_generate_random(sn,sizeof sn));sn[0]=(sn[0]&63)|64;
 mbedtls_x509write_crt_set_version(&x,MBEDTLS_X509_CRT_VERSION_3);
 mbedtls_x509write_crt_set_md_alg(&x,MBEDTLS_MD_SHA256);
 mbedtls_x509write_crt_set_subject_key(&x,&pk);
 mbedtls_x509write_crt_set_issuer_key(&x,&pk);
 TRY(mbedtls_x509write_crt_set_serial_raw(&x,sn,sizeof sn));
 TRY(mbedtls_x509write_crt_set_subject_name(&x,dn));
 TRY(mbedtls_x509write_crt_set_issuer_name(&x,dn));
 TRY(mbedtls_x509write_crt_set_validity(&x,"20250101000000","20450101000000"));
 TRY(mbedtls_x509write_crt_set_basic_constraints(&x,0,-1));
 TRY(mbedtls_x509write_crt_set_key_usage(&x,MBEDTLS_X509_KU_DIGITAL_SIGNATURE));
 rc=mbedtls_x509write_crt_der(&x,crt,sizeof crt);
 if(rc<=0)goto cleanup;
 cfg->servercert=crt+sizeof crt-rc;cfg->servercert_len=rc;
 rc=mbedtls_pk_write_key_der(&pk,key,sizeof key);
 if(rc<=0)goto cleanup;
 cfg->prvtkey_pem=key+sizeof key-rc;cfg->prvtkey_len=rc;
 rc=0;
cleanup:
 mbedtls_x509write_crt_free(&x);
 mbedtls_pk_free(&pk);
 psa_destroy_key(handle);
 psa_reset_key_attributes(&attr);
 if(rc)printf("@TLS ID_ERROR %d\n",rc);
 return !rc&&cfg->prvtkey_len;
}
static void events(void *arg,esp_event_base_t base,int32_t event,void *data){
 if(event==HTTPS_SERVER_EVENT_ON_CONNECTED)printf("@TLS CONNECTED\n");
 if(event==HTTPS_SERVER_EVENT_ERROR)printf("@TLS ERROR\n");
}
static volatile bool started;
bool tls_ready(void){return started;}
static void launch(void *arg){
 httpd_ssl_config_t cfg=HTTPD_SSL_CONFIG_DEFAULT();
 cfg.httpd.ctrl_port=32769;
 cfg.httpd.stack_size=12288;
 cfg.httpd.max_open_sockets=2;
 cfg.httpd.lru_purge_enable=true;
 cfg.httpd.uri_match_fn=httpd_uri_match_wildcard;
 cfg.httpd.recv_wait_timeout=5;
 cfg.tls_handshake_timeout_ms=6000;
 httpd_handle_t server=NULL;
 if(identity(&cfg,arg)&&esp_event_handler_register(ESP_HTTPS_SERVER_EVENT,ESP_EVENT_ANY_ID,events,NULL)==ESP_OK&&httpd_ssl_start(&server,&cfg)==ESP_OK){
  started=install_routes(server,true);
 }
 printf("@TLS %s %lu\n",started?"READY":"FAILED",(unsigned long)esp_get_free_heap_size());
 vTaskDelete(NULL);
}
void tls_start(const char *id){
 if(xTaskCreate(launch,"tls_init",10240,(void*)id,4,NULL)!=pdPASS)printf("@TLS FAILED\n");
}
