/* Exercise ota.c through its public SBP entry points; only the ESP-IDF/transport boundaries are stubbed. */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "ota_host_stubs.h"
#include "ota.h"
#include "sbpdev.h"

static const esp_partition_t part = { "ota_1", 0x1E0000 };
static const esp_app_desc_t description = {
    .magic_word = ESP_APP_DESC_MAGIC_WORD,
    .version = "0.22.0-obp1",
    .project_name = "openbaitpilot_wifi_bridge",
};
static esp_err_t end_result = ESP_OK, select_result = ESP_OK;
static unsigned end_calls, select_calls;
static uint8_t progress_type;

const esp_partition_t *esp_ota_get_running_partition(void) { return &part; }
const esp_partition_t *esp_ota_get_next_update_partition(const void *start) { (void)start; return &part; }
esp_err_t esp_ota_get_state_partition(const esp_partition_t *p, esp_ota_img_states_t *state)
{
    (void)p;
    *state = ESP_OTA_IMG_VALID;
    return ESP_OK;
}
const esp_app_desc_t *esp_app_get_description(void) { return &description; }
esp_err_t esp_ota_abort(esp_ota_handle_t h) { (void)h; return ESP_OK; }
esp_err_t esp_ota_begin(const esp_partition_t *p, int size, esp_ota_handle_t *h)
{
    (void)p; (void)size;
    *h = 1;
    return ESP_OK;
}
esp_err_t esp_ota_write(esp_ota_handle_t h, const void *data, size_t size)
{
    (void)h; (void)data; (void)size;
    return ESP_OK;
}
esp_err_t esp_ota_end(esp_ota_handle_t h) { (void)h; end_calls++; return end_result; }
esp_err_t esp_ota_set_boot_partition(const esp_partition_t *p) { (void)p; select_calls++; return select_result; }
esp_err_t esp_ota_mark_app_valid_cancel_rollback(void) { return ESP_OK; }
int64_t esp_timer_get_time(void) { return 0; }
void esp_restart(void) { assert(!"no test should reboot"); }
void vTaskDelay(int ms) { (void)ms; }
void sbpdev_clear_mark(void) {}
void sbpdev_save_resume(void) {}
void sbpdev_ack(const sbp_frame_t *f, uint8_t code) { (void)f; (void)code; assert(!"unexpected ACK"); }
void sbpdev_send(uint8_t type, uint8_t ver, uint8_t id, const uint8_t *payload, uint8_t len)
{
    assert(type == SBP_T_CONTENT && ver == 0 && id == SBP_ID_UPDATE && len == 8);
    progress_type = payload[6];
}

static void receive_image(size_t size)
{
    uint8_t image[384] = { 0 };
    const esp_image_header_t header = { .magic = ESP_IMAGE_HEADER_MAGIC, .chip_id = ESP_CHIP_ID_ESP32C3 };
    _Static_assert(sizeof header == 24, "ESP image header offset");
    _Static_assert(sizeof(esp_image_segment_header_t) == 8, "ESP segment header offset");
    memcpy(image, &header, sizeof header);
    memcpy(image + 32, &description, sizeof description);
    assert(size <= sizeof image && size % 96 == 0);
    ota_boot_request();
    for (size_t off = 0; off < size; off += 96) {
        uint8_t payload[98];
        sbp_put_u16(payload, (uint16_t)(off / 96 + 1));
        memcpy(payload + 2, image + off, 96);
        const sbp_frame_t f = {
            .mode = SBP_MODE(SBP_T_SETTING, 0, 1, 0), .id = SBP_ID_UPDATE,
            .len = sizeof payload, .payload = payload,
        };
        ota_on_update(&f);
        assert(progress_type == OTA_T_ACCEPTED);
    }
}

static void failed_finish(const char *name)
{
    bool reboot = true;
    assert(ota_run_request(&reboot) == SBP_RESP_ERR_RUNTIME && !reboot);
    unsigned ends = end_calls, selections = select_calls;
    for (int i = 0; i < 3; i++) {
        reboot = true;
        assert(ota_run_request(&reboot) == SBP_RESP_ERR_RUNTIME && !reboot);
        assert(end_calls == ends && select_calls == selections);
    }
    printf("PASS: %s remains ERR_RUNTIME on repeated finish, no reboot\n", name);
}

static void successful_new_transfer(void)
{
    end_result = select_result = ESP_OK;
    receive_image(384);
    bool reboot = false;
    unsigned selections = select_calls;
    assert(ota_run_request(&reboot) == SBP_RESP_OK && reboot);
    assert(select_calls == selections + 1);
    /* The caller reboots after OK. An already finalized transfer has no further side effects. */
    assert(ota_run_request(&reboot) == SBP_RESP_OK && !reboot);
    assert(select_calls == selections + 1);
    puts("PASS: new transfer clears the failure and selects a validated image exactly once");
}

int main(void)
{
    ota_init();
    bool reboot = true;
    assert(ota_run_request(&reboot) == SBP_RESP_OK && !reboot);
    ota_boot_request();
    assert(ota_run_request(&reboot) == SBP_RESP_OK && !reboot);
    puts("PASS: no transfer / empty update window remains a no-op");

    receive_image(96);
    failed_finish("incomplete header");
    assert(end_calls == 0 && select_calls == 0);
    successful_new_transfer();

    receive_image(384);
    end_result = ESP_FAIL;
    unsigned selections = select_calls;
    failed_finish("image validation failure");
    assert(select_calls == selections);
    successful_new_transfer();

    receive_image(384);
    select_result = ESP_FAIL;
    failed_finish("boot partition selection failure");
    successful_new_transfer();
    return 0;
}
