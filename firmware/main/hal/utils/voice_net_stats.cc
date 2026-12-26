#include <atomic>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_wifi.h>
#include <lwip/stats.h>
#include <lwip/tcpip.h>

// lwIP must be sampled in the TCP/IP thread. Copy only integer counters there;
// printing and heap sampling remain on the application task.
namespace {
struct NetSample {
    int recv=-1, xmit=-1, drop=-1, chkerr=-1, lenerr=-1, memerr=-1, err=-1;
    int link_recv=-1, link_drop=-1, link_memerr=-1;
    int seg_used=-1, seg_max=-1, seg_err=-1, pbuf_used=-1, pbuf_max=-1, pbuf_err=-1;
    int pool_used=-1, pool_max=-1, pool_err=-1;
    unsigned seq=0;
};
NetSample sample;
std::atomic<bool> pending{false};
unsigned enqueue_fail=0;
void collect(void*) {
#if TCP_STATS
    const auto &t=lwip_stats.tcp;
    sample.recv=t.recv; sample.xmit=t.xmit; sample.drop=t.drop; sample.chkerr=t.chkerr;
    sample.lenerr=t.lenerr; sample.memerr=t.memerr; sample.err=t.err;
#endif
#if LINK_STATS
    const auto &l=lwip_stats.link;
    sample.link_recv=l.recv; sample.link_drop=l.drop; sample.link_memerr=l.memerr;
#endif
#if MEMP_STATS
    auto copy_pool=[](memp_t id, int &used, int &max, int &err) {
        const auto *p=lwip_stats.memp[id];
        if (p) { used=p->used; max=p->max; err=p->err; }
    };
#if LWIP_TCP
    copy_pool(MEMP_TCP_SEG, sample.seg_used, sample.seg_max, sample.seg_err);
#endif
    copy_pool(MEMP_PBUF, sample.pbuf_used, sample.pbuf_max, sample.pbuf_err);
    copy_pool(MEMP_PBUF_POOL, sample.pool_used, sample.pool_max, sample.pool_err);
#endif
    ++sample.seq;
    pending.store(false, std::memory_order_release);
}
}
extern "C" void stackchan_net_snapshot() {
    const bool busy=pending.load(std::memory_order_acquire);
    if (!busy) {
        ESP_LOGI("ProbeNet", "pending=0 seq=%u enqueue_fail=%u tcp_rx=%d tcp_tx=%d tcp_drop=%d tcp_chk=%d tcp_len=%d tcp_mem=%d tcp_err=%d link_rx=%d link_drop=%d link_mem=%d seg_used=%d seg_max=%d seg_err=%d pbuf_used=%d pbuf_max=%d pbuf_err=%d pool_used=%d pool_max=%d pool_err=%d",
            sample.seq, enqueue_fail, sample.recv, sample.xmit, sample.drop, sample.chkerr, sample.lenerr,
            sample.memerr, sample.err, sample.link_recv, sample.link_drop, sample.link_memerr,
            sample.seg_used, sample.seg_max, sample.seg_err, sample.pbuf_used, sample.pbuf_max,
            sample.pbuf_err, sample.pool_used, sample.pool_max, sample.pool_err);
        pending.store(true, std::memory_order_release);
        if (tcpip_try_callback(collect,nullptr)!=ERR_OK) {
            ++enqueue_fail;
            pending.store(false,std::memory_order_release);
        }
    } else {
        ESP_LOGI("ProbeNet", "pending=1 enqueue_fail=%u",enqueue_fail);
    }
    wifi_ps_type_t ps;
    const int ps_mode=esp_wifi_get_ps(&ps)==ESP_OK ? static_cast<int>(ps) : -1;
    wifi_ap_record_t ap{};
    const int rssi=esp_wifi_sta_get_ap_info(&ap)==ESP_OK ? ap.rssi : 0;
    constexpr uint32_t caps=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
    ESP_LOGI("ProbeHeap", "internal_free=%u internal_largest=%u dma_free=%u dma_largest=%u psram_free=%u ps=%d rssi=%d",
        static_cast<unsigned>(heap_caps_get_free_size(caps)),
        static_cast<unsigned>(heap_caps_get_largest_free_block(caps)),
        static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_DMA)),
        static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_DMA)),
        static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)),ps_mode,rssi);
}
