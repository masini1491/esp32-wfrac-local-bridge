/* Build-only candidate. A separate supervisor and execution admission are required. */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_transport.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "sdkconfig.h"

#if !CONFIG_IDF_TARGET_LINUX || !CONFIG_ESP_HTTP_CLIENT_ENABLE_CUSTOM_TRANSPORT || \
    !CONFIG_ESP_HTTP_CLIENT_ENABLE_HTTPS || CONFIG_ESP_HTTP_CLIENT_EVENT_POST_TIMEOUT != 50
#error unexpected W1 build configuration
#endif

ESP_EVENT_DEFINE_BASE(W1_CONTROL);
enum { HOLD, FILL, FENCE };
enum { W01 = 1, W02, W03, W04, W05 };
enum { BUDGET = 100, STAGING = 2 };

typedef struct {
    unsigned kind, generation, connects, writes, reads, denied, closes, destroys;
    unsigned now, late_read_index, io_after_expiry, bytes;
    int first_close, cleanup;
    bool parsed, expired, retired, published, overflow;
    bool clock_ok;
    unsigned fills, full_queue, post_timeouts, posts_queued, old_events, disconnects;
    unsigned early_blocked, reuse_allowed, old_before_fence, generation_at_fence, pending_before_fence;
    unsigned post_wait_ms, transport_wait_ms;
    unsigned publish_count;
    unsigned requests, producer_done, b_request_line;
    unsigned identity;
    char staging[STAGING], caller[STAGING];
    int caller_status;
    esp_http_client_handle_t client;
    SemaphoreHandle_t entered, resume, fence;
} witness_t;

static witness_t *active;
static const char headers[] = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\n";
static const char body[] = "OK";
static const char b_headers[] = "HTTP/1.1 201 Created\r\nContent-Length: 2\r\nConnection: close\r\n\r\n";
static const char b_body[] = "B!";

static const char *expected_body(const witness_t *w) { return w->identity == 2 ? b_body : body; }
static int expected_status(const witness_t *w) { return w->identity == 2 ? 201 : 200; }

static void require(bool condition)
{
    if (!condition) {
        puts("W1 EVIDENCE_GAP: required fixture operation failed");
        fflush(stdout);
        exit(EXIT_FAILURE);
    }
}

static bool ms_now(unsigned long long *value)
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t) != 0 || t.tv_sec < 0) return false;
    *value = (unsigned long long)t.tv_sec * 1000 + (unsigned long long)t.tv_nsec / 1000000;
    return true;
}

/* Observe the actual SDK post. No replacement queue, result, or wait. */
esp_err_t __real_esp_event_post(esp_event_base_t, int32_t, const void *, size_t, TickType_t);
esp_err_t __wrap_esp_event_post(esp_event_base_t base, int32_t id, const void *data,
                              size_t size, TickType_t ticks)
{
    witness_t *w = active;
    unsigned long long before = 0, after = 0;
    bool observe = w && base == ESP_HTTP_CLIENT_EVENT;
    if (observe && !ms_now(&before)) w->clock_ok = false;
    esp_err_t result = __real_esp_event_post(base, id, data, size, ticks);
    if (observe) {
        if (!ms_now(&after) || after < before) w->clock_ok = false;
        if (result == ESP_OK) ++w->posts_queued;
        if (result == ESP_ERR_TIMEOUT) {
            ++w->post_timeouts;
            if (ticks > 0 && after >= before && after-before <= 10000)
                w->post_wait_ms += (unsigned)(after-before);
        }
    }
    return result;
}

static witness_t *owner(esp_transport_handle_t t) { return esp_transport_get_context_data(t); }

/* One scripted monotonic budget is shared by all controllable I/O. The
 * separate real-time post measurement above never advances this clock. */
static bool admit(witness_t *w, int timeout)
{
    if (w->now >= BUDGET || timeout <= 0) {
        ++w->denied;
        return false;
    }
    ++w->now;
    return true;
}
static bool transport_begin(witness_t *w, int timeout, unsigned long long *before)
{
    if (!ms_now(before)) { w->clock_ok=false; return false; }
    return admit(w,timeout);
}
static int transport_end(witness_t *w, unsigned long long before, int result)
{
    unsigned long long after;
    if (!ms_now(&after) || after < before || after-before > 10000) w->clock_ok=false;
    else w->transport_wait_ms += (unsigned)(after-before);
    return result;
}
static int connect_memory(esp_transport_handle_t t, const char *host, int port, int timeout)
{
    (void)host; (void)port;
    witness_t *w = owner(t);
    unsigned long long before;
    if (!transport_begin(w,timeout,&before)) return -1;
    ++w->connects;
    return transport_end(w,before,0);
}
static int write_memory(esp_transport_handle_t t, const char *data, int n, int timeout)
{
    witness_t *w = owner(t);
    unsigned long long before;
    if (!transport_begin(w,timeout,&before)) return -1;
    ++w->writes;
    if (w->identity==2) {
        static const char request_line[]="GET /attempt-b HTTP/1.1\r\n";
        w->b_request_line=n>=(int)(sizeof(request_line)-1) && memcmp(data,request_line,sizeof(request_line)-1)==0;
    }
    return transport_end(w,before,n);
}
static int read_memory(esp_transport_handle_t t, char *data, int n, int timeout)
{
    witness_t *w = owner(t);
    unsigned long long before;
    if (!transport_begin(w,timeout,&before)) return -1;
    const char *part = w->reads == 0 ? (w->identity == 2 ? b_headers : headers) : expected_body(w);
    size_t size = strlen(part);
    if (w->reads >= 2 || n < 0 || (size_t)n < size) return -1;
    ++w->reads;
    if (w->kind == W02 && w->reads == 2) {
        w->now = BUDGET;
        w->late_read_index = w->reads;
    }
    memcpy(data, part, size);
    return transport_end(w,before,(int)size);
}
static int poll_memory(esp_transport_handle_t t, int timeout)
{
    witness_t *w=owner(t);
    unsigned long long before;
    return transport_begin(w,timeout,&before) ? transport_end(w,before,1) : -1;
}
static int close_memory(esp_transport_handle_t t)
{
    witness_t *w = owner(t);
    int rc = w->kind == W04 ? -1 : 0;
    if (++w->closes == 1) w->first_close = rc;
    return rc;
}
static int destroy_memory(esp_transport_handle_t t) { ++owner(t)->destroys; return 0; }

static esp_err_t body_event(esp_http_client_event_t *event)
{
    witness_t *w = event->user_data;
    if (event->event_id == HTTP_EVENT_ON_DATA) {
        if (event->data_len < 0 || (size_t)event->data_len > STAGING-w->bytes) {
            w->overflow = true;
            return ESP_FAIL;
        }
        memcpy(w->staging+w->bytes, event->data, (size_t)event->data_len);
        w->bytes += (unsigned)event->data_len;
    }
    return ESP_OK;
}

/* The event task holds on a real control event. No SDK object is freed
 * while queued copied handle values can still be delivered. */
static void control(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)base; (void)data;
    witness_t *w = arg;
    if (id == HOLD) {
        require(xSemaphoreGive(w->entered) == pdTRUE);
        require(xSemaphoreTake(w->resume, pdMS_TO_TICKS(3000)) == pdTRUE);
    } else if (id == FENCE) {
        w->old_before_fence = w->old_events;
        w->generation_at_fence = w->generation;
        require(xSemaphoreGive(w->fence) == pdTRUE);
    }
}
static void observe_http(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)base;
    witness_t *w = arg;
    esp_http_client_handle_t reference = NULL;
    require(data != NULL);
    if (id == HTTP_EVENT_ON_DATA) reference = ((esp_http_client_on_data_t *)data)->client;
    else if (id == HTTP_EVENT_REDIRECT) reference = ((esp_http_client_redirect_event_data_t *)data)->client;
    else memcpy(&reference, data, sizeof(reference));
    require(reference == w->client && w->generation == w->identity);
    ++w->old_events;
    if (id == HTTP_EVENT_DISCONNECTED) ++w->disconnects;
}
static bool can_retire(const witness_t *w)
{
    return w->closes == 1 && w->first_close == 0 && w->generation_at_fence == w->generation &&
           w->disconnects == 1 && w->old_before_fence > 0 && w->old_before_fence == w->posts_queued;
}

static bool admit_next_generation(witness_t *w)
{
    if (!w->retired || !can_retire(w)) return false;
    ++w->generation;
    return true;
}

static esp_transport_handle_t init_client(witness_t *w)
{
    esp_transport_handle_t transport=esp_transport_init();
    require(transport != NULL);
    require(esp_transport_set_context_data(transport,w) == ESP_OK);
    esp_transport_set_default_port(transport,80);
    require(esp_transport_set_func(transport,connect_memory,read_memory,write_memory,close_memory,
                                   poll_memory,poll_memory,destroy_memory) == ESP_OK);
    esp_http_client_config_t cfg={.url=w->identity==2?"http://fixture.invalid/attempt-b":"http://fixture.invalid/",.transport=transport,.timeout_ms=BUDGET,
        .event_handler=body_event,.user_data=w,.disable_auto_redirect=true,.max_authorization_retries=0};
    w->client=esp_http_client_init(&cfg);
    require(w->client != NULL);
    return transport;
}

static void perform_fixture(witness_t *w)
{
    active=w;
    ++w->requests;
    esp_err_t performed=esp_http_client_perform(w->client);
    active=NULL;
    w->expired=w->now >= BUDGET;
    w->parsed=performed==ESP_OK && esp_http_client_get_status_code(w->client)==expected_status(w) &&
             esp_http_client_is_complete_data_received(w->client) && w->bytes==STAGING &&
             !w->overflow && memcmp(w->staging,expected_body(w),STAGING)==0;
    w->io_after_expiry=w->late_read_index ? w->reads-w->late_read_index : 0;
    /* Only this serialized owner calls the synchronous SDK. Connection: close
     * completes its transport close before perform returns. No background
     * fixture producer exists, and no further A perform is admitted. */
    w->producer_done=w->requests==1 && w->closes==1 && w->first_close==0;
}

static bool publish(witness_t *w)
{
    if (!w->parsed || w->expired || !w->retired || w->published || w->kind==W03) return false;
    memcpy(w->caller,w->staging,STAGING);
    w->caller_status=expected_status(w);
    w->published=true;
    ++w->publish_count;
    return true;
}

static bool untouched_b(const witness_t *b)
{
    return !b->client && !b->requests && !b->connects && !b->writes && !b->reads &&
           !b->denied && !b->closes && !b->destroys && !b->now && !b->published && !b->publish_count &&
           !b->bytes && memcmp(b->staging,"\0\0",STAGING)==0 && b->caller_status==998 &&
           memcmp(b->caller,"yy",STAGING)==0;
}

/* Both the negative and positive admission use this gate. B has distinct
 * fixture-owned storage, so no stale handle or freed owner is accessed. */
static bool admit_b(witness_t *a, witness_t *b)
{
    if (!untouched_b(b) || !a->producer_done || !a->retired || a->client || !can_retire(a)) return false;
    return admit_next_generation(a);
}

static void w05_early_failure(const char *reason)
{
    printf("W1_RECEIPT {\"type\":\"verdict\",\"case\":\"W05\",\"result\":\"FAIL\"}\n");
    printf("W1 FAIL W05: %s\n",reason);
    fflush(stdout);
    exit(EXIT_FAILURE);
}

typedef struct {
    unsigned a_producer_order, early_order, drain_order, retire_order, b_admit_order, b_request_order, b_publish_order;
    unsigned b_identity, b_early_requests, b_early_io, b_early_publish, b_early_sentinel;
    unsigned b_requests, b_connects, b_writes, b_reads, b_closes, b_destroys, b_publishes, b_request_line;
    unsigned b_parsed, b_retired, b_normal, a_unchanged, b_duplicate_denied, b_posts, b_drained, b_disconnects;
    int a_status, b_status, b_first_close, b_cleanup;
    unsigned a_body_code, b_body_code;
} two_attempt_t;

static unsigned body_code(const witness_t *w)
{
    return ((unsigned char)w->caller[0] << 8) | (unsigned char)w->caller[1];
}

static bool run_b(witness_t *a, witness_t *b, two_attempt_t *e, unsigned *order)
{
    /* The A fence has returned and the A handle and transport were retired.
     * Change handler ownership only now, keeping this same default loop. */
    require(esp_event_handler_unregister(ESP_HTTP_CLIENT_EVENT, ESP_EVENT_ANY_ID, observe_http)==ESP_OK);
    require(esp_event_handler_unregister(W1_CONTROL, ESP_EVENT_ANY_ID, control)==ESP_OK);
    bool admitted=admit_b(a,b);
    if (!admitted) return false;
    e->b_admit_order=++*order;
    b->entered=a->entered; b->resume=a->resume; b->fence=a->fence;
    require(esp_event_handler_register(W1_CONTROL, ESP_EVENT_ANY_ID, control, b)==ESP_OK);
    require(esp_event_handler_register(ESP_HTTP_CLIENT_EVENT, ESP_EVENT_ANY_ID, observe_http, b)==ESP_OK);
    esp_transport_handle_t transport=init_client(b);
    require(esp_event_post(W1_CONTROL,HOLD,NULL,0,0)==ESP_OK);
    require(xSemaphoreTake(b->entered,pdMS_TO_TICKS(1000))==pdTRUE);
    e->b_request_order=++*order;
    perform_fixture(b);
    b->pending_before_fence=b->posts_queued;
    require(b->producer_done && b->pending_before_fence>0);
    require(xSemaphoreGive(b->resume)==pdTRUE);
    require(esp_event_post(W1_CONTROL,FENCE,NULL,0,pdMS_TO_TICKS(1000))==ESP_OK);
    require(xSemaphoreTake(b->fence,pdMS_TO_TICKS(1000))==pdTRUE);
    bool gate=can_retire(b);
    require(gate);
    b->cleanup=esp_http_client_cleanup(b->client);
    b->client=NULL;
    require(b->destroys==0);
    require(esp_transport_destroy(transport)==ESP_OK);
    b->retired=gate && b->cleanup==ESP_OK && b->destroys==1;
    if (publish(b)) e->b_publish_order=++*order;
    e->b_duplicate_denied=!publish(b);
    e->b_identity=b->identity;
    e->b_requests=b->requests; e->b_connects=b->connects; e->b_writes=b->writes; e->b_reads=b->reads;
    e->b_request_line=b->b_request_line;
    e->b_closes=b->closes; e->b_destroys=b->destroys; e->b_publishes=b->publish_count;
    e->b_parsed=b->parsed; e->b_retired=b->retired; e->b_first_close=b->first_close; e->b_cleanup=b->cleanup;
    e->b_posts=b->posts_queued; e->b_drained=b->old_before_fence; e->b_disconnects=b->disconnects;
    e->a_status=a->caller_status; e->b_status=b->caller_status;
    e->a_body_code=body_code(a); e->b_body_code=body_code(b);
    e->b_normal=b->published && b->publish_count==1 && b->caller_status==201 && memcmp(b->caller,b_body,STAGING)==0;
    e->a_unchanged=a->caller_status==200 && memcmp(a->caller,body,STAGING)==0 && a->publish_count==1;
    return b->requests==1 && b->connects==1 && b->writes==1 && b->reads==2 && b->parsed && b->b_request_line &&
           b->closes==1 && b->first_close==0 && b->clock_ok && !b->denied && !b->expired &&
           !b->post_timeouts && b->retired && e->b_normal && e->a_unchanged && e->b_duplicate_denied;
}

static bool case_run(unsigned kind)
{
    static witness_t slots[5];
    witness_t *w = &slots[kind-1];
    *w = (witness_t){.kind=kind, .generation=1, .identity=1, .first_close=999, .cleanup=999,
                   .caller={'x','x'}, .caller_status=999, .clock_ok=true};
    static witness_t b_slot;
    witness_t *b=&b_slot;
    *b=(witness_t){.kind=W05,.generation=2,.identity=2,.first_close=999,.cleanup=999,
                   .caller={'y','y'},.caller_status=998,.clock_ok=true};
    two_attempt_t evidence={0};
    unsigned order=0;
    w->entered=xSemaphoreCreateBinary(); w->resume=xSemaphoreCreateBinary(); w->fence=xSemaphoreCreateBinary();
    require(w->entered && w->resume && w->fence);
    require(esp_event_loop_create_default() == ESP_OK);
    require(esp_event_handler_register(W1_CONTROL, ESP_EVENT_ANY_ID, control, w) == ESP_OK);
    require(esp_event_handler_register(ESP_HTTP_CLIENT_EVENT, ESP_EVENT_ANY_ID, observe_http, w) == ESP_OK);
    esp_transport_handle_t transport=init_client(w);
    require(esp_event_post(W1_CONTROL,HOLD,NULL,0,0) == ESP_OK);
    require(xSemaphoreTake(w->entered,pdMS_TO_TICKS(1000)) == pdTRUE);
    if (kind == W03) {
        for (unsigned i=0;i<CONFIG_ESP_SYSTEM_EVENT_QUEUE_SIZE;++i) {
            require(esp_event_post(W1_CONTROL,FILL,NULL,0,0) == ESP_OK);
            ++w->fills;
        }
        w->full_queue=esp_event_post(W1_CONTROL,FILL,NULL,0,0) == ESP_ERR_TIMEOUT;
        require(w->full_queue);
    }
    perform_fixture(w);
    w->pending_before_fence=w->posts_queued-w->old_events;
    if (kind==W05) {
        /* Establish the live A/pending-event premise without unsigned
         * underflow. A missing premise is an evidence gap, not a gate test. */
        require(w->producer_done && w->client && !w->retired &&
                w->posts_queued>w->old_events && w->pending_before_fence>0);
        evidence.a_producer_order=++order;
        bool generation_before=w->generation==1 && b->generation==2 && b->identity==2;
        bool io_before=!b->client && !b->requests && !b->connects && !b->writes && !b->reads &&
                       !b->denied && !b->closes && !b->destroys && !b->now;
        bool publication_before=!b->published && !b->publish_count;
        bool sentinel_before=untouched_b(b);
        /* Exercise the actual admission gate exactly once. Do not let a
         * preceding check short-circuit the negative control. */
        bool early_admitted=admit_b(w,b);
        if (early_admitted) w05_early_failure("B admitted while A events pending");
        if (!generation_before || w->generation!=1 || b->generation!=2 || b->identity!=2)
            w05_early_failure("generation changed before B admission");
        if (!io_before || b->client || b->requests || b->connects || b->writes || b->reads ||
            b->denied || b->closes || b->destroys || b->now)
            w05_early_failure("B I/O or owner creation before admission");
        if (!publication_before || b->published || b->publish_count)
            w05_early_failure("B publication before admission");
        if (!sentinel_before || !untouched_b(b))
            w05_early_failure("B caller or response sentinel changed before admission");
        if (can_retire(w)) w05_early_failure("A retirement permitted while events pending");
        w->early_blocked=1;
        evidence.early_order=++order;
        evidence.b_early_requests=b->requests;
        evidence.b_early_io=b->connects+b->writes+b->reads+b->denied+b->now+b->closes;
        evidence.b_early_publish=b->publish_count;
        evidence.b_early_sentinel=untouched_b(b);
    }
    require(xSemaphoreGive(w->resume)==pdTRUE);
    require(esp_event_post(W1_CONTROL,FENCE,NULL,0,pdMS_TO_TICKS(1000))==ESP_OK);
    require(xSemaphoreTake(w->fence,pdMS_TO_TICKS(1000))==pdTRUE);
    bool retirement_gate=can_retire(w);
    if (kind==W05) {
        require(w->producer_done && retirement_gate && w->old_events==w->posts_queued);
        evidence.drain_order=++order;
    }
    /* The FIFO fence is after all posts from perform (including disconnect).
     * Keep the client live until that fence; successful cleanup alone is not
     * retirement evidence. A failed close never admits publication/reuse. */
    require(w->closes==1 && w->generation_at_fence==1 && w->old_before_fence==w->posts_queued);
    require(kind==W03 || kind==W04 || retirement_gate);
    w->cleanup=esp_http_client_cleanup(w->client);
    w->client=NULL;
    require(w->destroys==0);
    if (kind!=W04) require(esp_transport_destroy(transport)==ESP_OK);
    w->retired=retirement_gate && w->cleanup==ESP_OK && w->destroys==1;
    publish(w);
    bool b_pass=false;
    if (kind==W05) {
        require(w->retired && w->published && w->closes==1);
        evidence.retire_order=++order;
        b_pass=run_b(w,b,&evidence,&order);
        w->reuse_allowed=evidence.b_admit_order>evidence.retire_order;
    }
    require(esp_event_loop_delete_default()==ESP_OK);
    vSemaphoreDelete(w->entered); vSemaphoreDelete(w->resume); vSemaphoreDelete(w->fence);
    bool sentinel=w->caller_status==999 && memcmp(w->caller,"xx",STAGING)==0;
    bool normal=w->published && w->publish_count==1 && w->caller_status==200 && memcmp(w->caller,body,STAGING)==0;
    bool common=w->connects==1 && w->writes==1 && w->reads==2 && w->parsed && w->closes==1 && w->clock_ok && w->destroys==(kind==W04?0U:1U);
    bool pass=common;
    if (kind==W01) pass=pass && normal && w->retired;
    if (kind==W02) pass=pass && w->expired && w->late_read_index==2 && !w->io_after_expiry && !w->denied && sentinel && !w->published;
    if (kind==W03) pass=pass && w->full_queue && w->fills==CONFIG_ESP_SYSTEM_EVENT_QUEUE_SIZE && w->post_timeouts>0 && w->posts_queued==0 && w->post_wait_ms>=40 && w->transport_wait_ms<40 && sentinel;
    if (kind==W04) pass=pass && w->first_close==-1 && w->cleanup==ESP_OK && !w->retired && !w->published && sentinel;
    if (kind==W05) pass=pass && w->early_blocked && w->old_before_fence>0 && w->disconnects==1 && w->generation_at_fence==1 && w->reuse_allowed && w->generation==2 && normal && b_pass;
    printf("W1_RECEIPT {\"type\":\"verdict\",\"case\":\"W%02u\",\"result\":\"%s\"}\n",kind,pass?"PASS":"FAIL");
    printf("W1_RECEIPT {\"type\":\"observation\",\"case\":\"W%02u\",\"connects\":%u,\"writes\":%u,\"reads\":%u,\"parsed\":%u,\"expired\":%u,\"late_read_index\":%u,\"io_after_expiry\":%u,\"denied\":%u,\"closes\":%u,\"first_close\":%d,\"cleanup\":%d,\"destroys\":%u,\"retired\":%u,\"published\":%u,\"publish_count\":%u,\"sentinel\":%u,\"normal\":%u,\"clock_ok\":%u,\"fills\":%u,\"full_queue\":%u,\"post_timeouts\":%u,\"post_wait_ms\":%u,\"transport_wait_ms\":%u,\"early_blocked\":%u,\"old_before_fence\":%u,\"disconnects\":%u,\"generation_at_fence\":%u,\"reuse_allowed\":%u,\"generation\":%u,\"posts_queued\":%u,\"pending_before_fence\":%u",
           kind,w->connects,w->writes,w->reads,(unsigned)w->parsed,(unsigned)w->expired,w->late_read_index,w->io_after_expiry,w->denied,w->closes,w->first_close,w->cleanup,w->destroys,(unsigned)w->retired,(unsigned)w->published,w->publish_count,(unsigned)sentinel,(unsigned)normal,(unsigned)w->clock_ok,w->fills,w->full_queue,w->post_timeouts,w->post_wait_ms,w->transport_wait_ms,w->early_blocked,w->old_before_fence,w->disconnects,w->generation_at_fence,w->reuse_allowed,w->generation,w->posts_queued,w->pending_before_fence);
    if (kind==W05) {
        const two_attempt_t *e=&evidence;
        printf(",\"a_identity\":%u,\"a_requests\":%u,\"a_producer_order\":%u,\"early_order\":%u,\"drain_order\":%u,\"retire_order\":%u,\"b_admit_order\":%u,\"b_request_order\":%u,\"b_publish_order\":%u,\"b_identity\":%u,\"b_early_requests\":%u,\"b_early_io\":%u,\"b_early_publish\":%u,\"b_early_sentinel\":%u,\"b_requests\":%u,\"b_connects\":%u,\"b_writes\":%u,\"b_reads\":%u,\"b_closes\":%u,\"b_destroys\":%u,\"b_publishes\":%u,\"b_request_line\":%u,\"b_parsed\":%u,\"b_retired\":%u,\"b_normal\":%u,\"a_unchanged\":%u,\"b_duplicate_denied\":%u,\"b_posts\":%u,\"b_drained\":%u,\"b_disconnects\":%u,\"a_status\":%d,\"b_status\":%d,\"b_first_close\":%d,\"b_cleanup\":%d,\"a_body_code\":%u,\"b_body_code\":%u",
               w->identity,w->requests,e->a_producer_order,e->early_order,e->drain_order,e->retire_order,e->b_admit_order,e->b_request_order,e->b_publish_order,e->b_identity,e->b_early_requests,e->b_early_io,e->b_early_publish,e->b_early_sentinel,e->b_requests,e->b_connects,e->b_writes,e->b_reads,e->b_closes,e->b_destroys,e->b_publishes,e->b_request_line,e->b_parsed,e->b_retired,e->b_normal,e->a_unchanged,e->b_duplicate_denied,e->b_posts,e->b_drained,e->b_disconnects,e->a_status,e->b_status,e->b_first_close,e->b_cleanup,e->a_body_code,e->b_body_code);
    }
    puts("}");
    return pass;
}

void app_main(void)
{
    bool pass=true;
    for (unsigned kind=W01;kind<=W05;++kind) if (!case_run(kind)) pass=false;
    fflush(stdout);
    exit(pass ? EXIT_SUCCESS : EXIT_FAILURE);
}
