#include "hal/board/hal_bridge.h"
#include <jpg/image_to_jpeg.h>
#include <esp_log.h>
#include <mbedtls/base64.h>
#include <fcntl.h>
#include <unistd.h>
#include <cstring>
#include <cstdlib>

namespace {
constexpr const char* Tag="MonitorCam";
constexpr size_t MaxJpeg=65535;
int fd=-1;
char line[64]{};
size_t used=0;
bool overflow=false;

bool valid_nonce(const char* p) {
    if (strlen(p)!=16) return false;
    for (size_t i=0;i<16;i++) {
        if (!((p[i]>='0'&&p[i]<='9')||(p[i]>='a'&&p[i]<='f'))) return false;
    }
    return true;
}
void snapshot(const char* nonce, bool idle) {
    if (!idle) { ESP_LOGI(Tag,"error %s busy",nonce); return; }
    auto camera=hal_bridge::board_get_camera();
    if (!camera) { ESP_LOGI(Tag,"error %s no_camera",nonce); return; }
    uint8_t* jpeg=nullptr; size_t len=0;
    {
        auto lock=camera->TryLockFrame();
        if (!lock.owns_lock()) { ESP_LOGI(Tag,"error %s busy",nonce); return; }
        if (!camera->StreamCaptures()) { ESP_LOGI(Tag,"error %s capture_failed",nonce); return; }
        const bool ok=image_to_jpeg(const_cast<uint8_t*>(camera->GetFrameData()), camera->GetFrameSize(),
            camera->GetFrameWidth(),camera->GetFrameHeight(),static_cast<v4l2_pix_fmt_t>(camera->GetFrameFormat()),
            20,&jpeg,&len);
        if (!ok || !jpeg || len==0 || len>MaxJpeg) {
            free(jpeg); ESP_LOGI(Tag,"error %s encode_failed",nonce); return;
        }
    }
    // Serial-only, explicit on-demand request. No network, no disk image.
    ESP_LOGI(Tag,"begin %s %u",nonce,static_cast<unsigned>(len));
    unsigned seq=0;
    for (size_t offset=0;offset<len;offset+=384) {
        const size_t n=(len-offset<384)?len-offset:384;
        unsigned char encoded[513]; size_t output=0;
        if (mbedtls_base64_encode(encoded,sizeof(encoded),&output,jpeg+offset,n)!=0 || output>=sizeof(encoded)) {
            free(jpeg); ESP_LOGI(Tag,"error %s encode_failed",nonce); return;
        }
        encoded[output]=0;
        ESP_LOGI(Tag,"data %s %u %s",nonce,seq++,reinterpret_cast<char*>(encoded));
    }
    free(jpeg);
    ESP_LOGI(Tag,"end %s %u",nonce,static_cast<unsigned>(len));
}
}
extern "C" void stackchan_monitor_camera_tick(bool idle) {
    // Firmware uses UART as primary and USB Serial/JTAG as secondary VFS.
    // The default USB VFS read is non-blocking; no driver/task installation.
    if (fd<0) {
        fd=open("/dev/secondary", O_RDONLY|O_NONBLOCK);
        if (fd<0) return;
    }
    char chunk[64]; const ssize_t n=read(fd,chunk,sizeof(chunk));
    if (n<=0) return;
    for (ssize_t i=0;i<n;i++) {
        const char c=chunk[i];
        if (c=='\r') continue;
        if (c=='\n') {
            if (!overflow) {
                line[used]=0;
                constexpr char prefix[]="SCMON SNAP ";
                if (!strncmp(line,prefix,sizeof(prefix)-1)&&valid_nonce(line+sizeof(prefix)-1))
                    snapshot(line+sizeof(prefix)-1,idle);
            }
            used=0;overflow=false;
        } else if (!overflow && used<sizeof(line)-1) line[used++]=c;
        else overflow=true;
    }
}
