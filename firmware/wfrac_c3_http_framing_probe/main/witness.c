/* Independent synthetic response fixtures. Build-only admission. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <inttypes.h>
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_transport.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#if !CONFIG_IDF_TARGET_ESP32C3 || !CONFIG_ESP_HTTP_CLIENT_ENABLE_CUSTOM_TRANSPORT || !CONFIG_ESP_HTTP_CLIENT_ENABLE_HTTPS
#error Unexpected framing probe configuration
#endif

ESP_EVENT_DEFINE_BASE(FRAMING_FENCE);
enum { BUDGET_MS = 100, CAPACITY = 32 };
#define PREFIX "HTTP/1.1 200 OK\r\nConnection: close\r\n"
typedef struct {
    const char *wire;
    const char *body;
    const char *path;
    int64_t declared;
    bool chunked, incomplete, timeout;
} fixture_t;
static const fixture_t fixtures[] = {
    {PREFIX "Content-Length: 7\r\n\r\n{\"v\":1}", "{\"v\":1}", "/f01", 7, false, false, false},
    {PREFIX "Transfer-Encoding: chunked\r\n\r\n3\r\n{\"v\r\n4\r\n\":2}\r\n0\r\n\r\n", "{\"v\":2}", "/f02", -1, true, false, false},
    {PREFIX "\r\n{\"v\":3}", "{\"v\":3}", "/f03", -1, false, false, false},
    {PREFIX "Content-Length: 7\r\n\r\n{\"v\":", "{\"v\":4}", "/f04", 7, false, true, false},
    {PREFIX "Transfer-Encoding: chunked\r\n\r\n7\r\n{\"v\":5}\r\n", "{\"v\":5}", "/f05", -1, true, true, false},
    {PREFIX "Content-Length: 7\r\n\r\n{\"v\":", "{\"v\":6}", "/f06", 7, false, true, true},
};
typedef struct {
    const fixture_t *fixture;
    esp_http_client_handle_t client;
    SemaphoreHandle_t fence;
    size_t offset, bytes;
    unsigned connects, writes, reads, closes, destroys, eof, timeouts, denied;
    unsigned queued, delivered, post_errors, finishes, errors, disconnects;
    unsigned ticks, publishes;
    int first_close, perform, close_api, cleanup, destroy, status, caller_status;
    int64_t content_length;
    uint64_t start, elapsed, publication_elapsed;
    bool sdk_complete, sdk_chunked, clock_ok, overflow, request_ok, drained, retired;
    bool event_mismatch, expired, exact_body, eligible;
    const char *publication_reason;
    char staging[CAPACITY], caller[CAPACITY];
} attempt_t;
static attempt_t slots[6];
static attempt_t *posting;

static bool now_ms(uint64_t *out)
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t) || t.tv_sec < 0) return false;
    *out = (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
    return true;
}

static bool admit(attempt_t *a, int timeout)
{
    uint64_t now;
    if (!now_ms(&now) || now < a->start) a->clock_ok = false;
    else a->elapsed = now - a->start;
    if (!a->clock_ok || a->elapsed >= BUDGET_MS || a->ticks >= BUDGET_MS || timeout <= 0) {
        ++a->denied;
        a->expired = true;
        return false;
    }
    ++a->ticks;
    return true;
}
static attempt_t *owner(esp_transport_handle_t t) { return esp_transport_get_context_data(t); }
static int mem_connect(esp_transport_handle_t t, const char *host, int port, int timeout)
{
    (void)host; (void)port;
    attempt_t *a=owner(t);
    if (!admit(a,timeout) || ++a->connects != 1) return ERR_TCP_TRANSPORT_CONNECTION_FAILED;
    return 0;
}
static int mem_write(esp_transport_handle_t t, const char *buf, int len, int timeout)
{
    attempt_t *a=owner(t);
    if (!admit(a,timeout) || ++a->writes != 1 || len < 0) return ERR_TCP_TRANSPORT_CONNECTION_FAILED;
    char line[64];
    int n=snprintf(line,sizeof(line),"GET %s HTTP/1.1\r\n",a->fixture->path);
    a->request_ok=n>0 && n<(int)sizeof(line) && len>=n && memcmp(buf,line,(size_t)n)==0;
    return a->request_ok ? len : ERR_TCP_TRANSPORT_CONNECTION_FAILED;
}
static int mem_read(esp_transport_handle_t t, char *buf, int len, int timeout)
{
    attempt_t *a=owner(t);
    if (!admit(a,timeout)) return ERR_TCP_TRANSPORT_CONNECTION_TIMEOUT;
    ++a->reads;
    size_t left=strlen(a->fixture->wire)-a->offset;
    if (left == 0) {
        if (a->fixture->timeout) {
            ++a->timeouts;
            a->ticks=BUDGET_MS;
            a->expired=true;
            return ERR_TCP_TRANSPORT_CONNECTION_TIMEOUT;
        }
        ++a->eof;
        return ERR_TCP_TRANSPORT_CONNECTION_CLOSED_BY_FIN;
    }
    if (len<=0) return ERR_TCP_TRANSPORT_CONNECTION_FAILED;
    size_t count=left<(size_t)len?left:(size_t)len;
    /* Separate header and body reads, then deliver small fragments. */
    const char *header_end=strstr(a->fixture->wire,"\r\n\r\n");
    size_t header_size=(size_t)(header_end+4-a->fixture->wire);
    size_t limit=a->offset<header_size?header_size-a->offset:3;
    if (count>limit) count=limit;
    memcpy(buf,a->fixture->wire+a->offset,count);
    a->offset+=count;
    return (int)count;
}
static int mem_poll(esp_transport_handle_t t,int timeout)
{
    return admit(owner(t),timeout)?1:ERR_TCP_TRANSPORT_CONNECTION_TIMEOUT;
}
static int mem_close(esp_transport_handle_t t)
{
    attempt_t *a=owner(t);
    if (++a->closes==1) a->first_close=0;
    return 0;
}
static int mem_destroy(esp_transport_handle_t t) { ++owner(t)->destroys; return 0; }

static esp_err_t sync_event(esp_http_client_event_t *event)
{
    attempt_t *a=event->user_data;
    if (event->event_id==HTTP_EVENT_ON_DATA) {
        if (event->data_len<0 || (size_t)event->data_len>CAPACITY-a->bytes) {
            a->overflow=true;
            return ESP_FAIL;
        }
        memcpy(a->staging+a->bytes,event->data,(size_t)event->data_len);
        a->bytes+=(size_t)event->data_len;
    }
    if (event->event_id==HTTP_EVENT_ON_FINISH) ++a->finishes;
    if (event->event_id==HTTP_EVENT_ERROR) ++a->errors;
    if (event->event_id==HTTP_EVENT_DISCONNECTED) ++a->disconnects;
    return ESP_OK;
}
esp_err_t __real_esp_event_post(esp_event_base_t,int32_t,const void *,size_t,TickType_t);
esp_err_t __wrap_esp_event_post(esp_event_base_t base,int32_t id,const void *data,size_t size,TickType_t ticks)
{
    esp_err_t rc=__real_esp_event_post(base,id,data,size,ticks);
    if (posting && base==ESP_HTTP_CLIENT_EVENT) {
        if (rc==ESP_OK) ++posting->queued;
        else ++posting->post_errors;
    }
    return rc;
}
static void observe(void *arg,esp_event_base_t base,int32_t id,void *data)
{
    attempt_t *a=arg;
    if (base==FRAMING_FENCE) {
        xSemaphoreGive(a->fence);
        return;
    }
    esp_http_client_handle_t reference=NULL;
    if (data && id==HTTP_EVENT_ON_DATA) reference=((esp_http_client_on_data_t *)data)->client;
    else if (data && id==HTTP_EVENT_REDIRECT) reference=((esp_http_client_redirect_event_data_t *)data)->client;
    else if (data) memcpy(&reference,data,sizeof(reference));
    if (!reference || reference!=a->client) a->event_mismatch=true;
    ++a->delivered;
}
static bool drain(attempt_t *a)
{
    return esp_event_post(FRAMING_FENCE,0,NULL,0,pdMS_TO_TICKS(100))==ESP_OK &&
           xSemaphoreTake(a->fence,pdMS_TO_TICKS(1000))==pdTRUE &&
           a->queued>0 && a->delivered==a->queued && !a->event_mismatch && !a->post_errors;
}
static bool publish(attempt_t *a)
{
    if (!a->eligible || a->publishes || a->fixture->incomplete || a->perform!=ESP_OK || !a->sdk_complete ||
        !a->exact_body || a->status!=200 || a->finishes!=1 || a->errors || !a->retired ||
        a->expired || a->eof>1 || a->timeouts || a->overflow || !a->clock_ok) return false;
    memcpy(a->caller,a->staging,a->bytes);
    a->caller_status=a->status;
    ++a->publishes;
    return true;
}
static bool run_case(unsigned index)
{
    attempt_t *a=&slots[index];
    a->fixture=&fixtures[index];
    memset(a->caller,0x5a,sizeof(a->caller));
    a->caller_status=999;
    a->first_close=a->perform=a->close_api=a->cleanup=a->destroy=999;
    a->fence=xSemaphoreCreateBinary();
    if (!a->fence || esp_event_loop_create_default()!=ESP_OK ||
        esp_event_handler_register(FRAMING_FENCE,0,observe,a)!=ESP_OK ||
        esp_event_handler_register(ESP_HTTP_CLIENT_EVENT,ESP_EVENT_ANY_ID,observe,a)!=ESP_OK) return false;
    esp_transport_handle_t t=esp_transport_init();
    if (!t || esp_transport_set_context_data(t,a)!=ESP_OK ||
        esp_transport_set_func(t,mem_connect,mem_read,mem_write,mem_close,mem_poll,mem_poll,mem_destroy)!=ESP_OK) return false;
    esp_transport_set_default_port(t,80);
    char url[64];
    snprintf(url,sizeof(url),"http://fixture.invalid%s",a->fixture->path);
    esp_http_client_config_t cfg={.url=url,.transport=t,.timeout_ms=BUDGET_MS,
        .event_handler=sync_event,.user_data=a,.disable_auto_redirect=true,.max_authorization_retries=0};
    a->client=esp_http_client_init(&cfg);
    if (!a->client) return false;
    a->clock_ok=now_ms(&a->start);
    if (!a->clock_ok) return false;
    posting=a;
    a->perform=esp_http_client_perform(a->client);
    a->status=esp_http_client_get_status_code(a->client);
    a->content_length=esp_http_client_get_content_length(a->client);
    a->sdk_chunked=esp_http_client_is_chunked_response(a->client);
    a->sdk_complete=esp_http_client_is_complete_data_received(a->client);
    uint64_t end;
    if (!now_ms(&end) || end<a->start) a->clock_ok=false;
    else { a->elapsed=end-a->start; if (a->elapsed>=BUDGET_MS) a->expired=true; }
    if (a->closes==0) a->close_api=esp_http_client_close(a->client);
    posting=NULL;
    a->drained=drain(a);
    if (a->drained && a->closes==1 && a->first_close==0 && a->disconnects==1) {
        a->cleanup=esp_http_client_cleanup(a->client);
        a->client=NULL;
        if (a->cleanup==ESP_OK && a->destroys==0) a->destroy=esp_transport_destroy(t);
        a->retired=a->cleanup==ESP_OK && a->destroy==ESP_OK && a->destroys==1 && a->closes==1;
    }
    if (a->retired) {
        if (esp_event_loop_delete_default()!=ESP_OK) a->retired=false;
        else {
            vSemaphoreDelete(a->fence);
            a->fence=NULL;
        }
    }
    uint64_t publication_time=0;
    a->publication_reason="admitted";
    if (!a->retired) a->publication_reason="retirement_incomplete";
    else if (!now_ms(&publication_time)) { a->clock_ok=false; a->publication_reason="clock_failure"; }
    else if (publication_time<a->start || publication_time-a->start<a->elapsed) {
        a->clock_ok=false;
        a->publication_reason="clock_regression";
    } else {
        a->publication_elapsed=publication_time-a->start;
        if (a->publication_elapsed>=BUDGET_MS || a->ticks>=BUDGET_MS) {
            a->expired=true;
            a->publication_reason="deadline";
        }
    }
    a->exact_body=!a->overflow && a->bytes==strlen(a->fixture->body) &&
                  memcmp(a->staging,a->fixture->body,a->bytes)==0;
    bool common=a->retired && a->clock_ok && a->request_ok && a->connects==1 && a->writes==1 &&
                a->status==200 && !a->overflow && a->offset==strlen(a->fixture->wire) &&
                a->post_errors==0 && !a->event_mismatch && a->denied==0;
    bool framing=index==2 ? a->eof==1 : (a->fixture->chunked ? a->sdk_chunked : a->content_length==a->fixture->declared);
    a->eligible=common && framing && !a->expired && (index==2 || a->eof==0);
    publish(a);
    bool duplicate_denied=!publish(a);
    printf("FRAMING_ADMISSION perform_ms=%" PRIu64 " publication_ms=%" PRIu64 " reason=%s\n",a->elapsed,a->publication_elapsed,a->publication_reason);
    bool sentinel=a->caller_status==999;
    for(size_t i=0;i<CAPACITY;++i) sentinel=sentinel && a->caller[i]==0x5a;
    bool published=a->publishes==1 && a->caller_status==200 && !memcmp(a->caller,a->fixture->body,a->bytes);
    bool gap=index==2 && common && framing && a->exact_body && !a->expired &&
             a->perform!=ESP_OK && !a->publishes && sentinel;
    bool pass=false;
    if(index<3) pass=common && framing && a->exact_body && !a->expired && published && duplicate_denied;
    else {
        bool observation=index==3 || index==5 ? a->bytes==5 && !memcmp(a->staging,"{\"v\":",5) : a->exact_body;
        pass=common && framing && observation && !a->sdk_complete && a->perform!=ESP_OK &&
             !a->publishes && sentinel && duplicate_denied &&
             (index==5 ? a->timeouts==1 && a->eof==0 && a->expired : a->eof==1 && a->timeouts==0 && !a->expired);
    }
    printf("FRAMING F%02u sdk=%d status=%d length=%" PRId64 " chunked=%u complete=%u bytes=%u exact=%u body_hex=",
           index+1,a->perform,a->status,a->content_length,(unsigned)a->sdk_chunked,(unsigned)a->sdk_complete,(unsigned)a->bytes,(unsigned)a->exact_body);
    for(size_t i=0;i<a->bytes;++i) printf("%02x",(unsigned)(unsigned char)a->staging[i]);
    printf(" eof=%u timeout=%u finish=%u errors=%u disconnect=%u closes=%u first_close=%d close_api=%d cleanup=%d destroy=%d destroys=%u queued=%u delivered=%u post_errors=%u drained=%u retired=%u ticks=%u elapsed=%" PRIu64 " expired=%u denied=%u clock_ok=%u connects=%u writes=%u reads=%u request_ok=%u published=%u sentinel=%u duplicate_denied=%u result=%s\n",
           a->eof,a->timeouts,a->finishes,a->errors,a->disconnects,a->closes,a->first_close,a->close_api,a->cleanup,a->destroy,a->destroys,a->queued,a->delivered,a->post_errors,(unsigned)a->drained,(unsigned)a->retired,a->ticks,a->elapsed,(unsigned)a->expired,a->denied,(unsigned)a->clock_ok,a->connects,a->writes,a->reads,(unsigned)a->request_ok,a->publishes,(unsigned)sentinel,(unsigned)duplicate_denied,pass?"PASS":gap?"COMPATIBILITY_GAP":a->retired?"FAIL":"EVIDENCE_GAP");
    if (!a->retired) return false;

    return pass || gap;
}
void app_main(void)
{
    puts("C3_HTTP_FRAMING identity=esp32c3-framing-v1 sdk=v6.0.2");
    bool completed=true;
    for(unsigned i=0;i<6;++i) {
        if(!run_case(i)) completed=false;
        if(!slots[i].retired) break;
    }
    printf("C3_HTTP_FRAMING_COMPLETE result=%s\n",completed?"OBSERVATIONS_COMPLETE":"FAIL_OR_EVIDENCE_GAP");
    fflush(stdout);
    for(;;) vTaskDelay(pdMS_TO_TICKS(1000));
}
