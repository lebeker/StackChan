#pragma once
#include <cstdint>
namespace stackchan {
struct ReplyPlayout {
    static constexpr unsigned target_frames = 6;
    static constexpr int max_wait_ms = 420;
    static constexpr int64_t rebuffer_after_us = 120000;
    static constexpr uint32_t max_plc_frames = 2;
    static constexpr bool prebuffer(bool udp, bool active, bool first, int64_t empty_us) {
        return udp && active && (first || empty_us >= rebuffer_after_us);
    }
    static constexpr uint32_t conceal(bool same_reply, uint32_t missing) {
        return same_reply && missing <= max_plc_frames ? missing : 0;
    }
};
}
