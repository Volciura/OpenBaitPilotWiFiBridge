/* Minimal ESP-IDF boundary for compiling the real ota.c on a host. No hardware or flash access. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define CONFIG_WB_OTA_CONFIRM_S 180
#define CONFIG_WB_OTA_TEST_NO_CONFIRM 0
#define ESP_LOGI(tag, ...) ((void)(tag))
#define ESP_LOGW(tag, ...) ((void)(tag))
#define pdMS_TO_TICKS(ms) (ms)
#define ESP_IMAGE_HEADER_MAGIC 0xE9
#define ESP_CHIP_ID_ESP32C3 5
#define ESP_APP_DESC_MAGIC_WORD 0xABCD5432
#define OTA_WITH_SEQUENTIAL_WRITES 0

/* Preserve the offsets the OTA header checks use: image 24 B, segment 8 B, descriptor at 32. */
typedef struct {
    uint8_t magic, reserved[11];
    uint16_t chip_id;
    uint8_t tail[10];
} esp_image_header_t;
typedef struct { uint32_t load_addr, data_len; } esp_image_segment_header_t;
typedef struct {
    uint32_t magic_word;
    uint8_t reserved[12];
    char version[32], project_name[32];
    uint8_t tail[176];
} esp_app_desc_t;
typedef struct { const char *label; uint32_t size; } esp_partition_t;
typedef int esp_ota_handle_t;
typedef enum {
    ESP_OTA_IMG_UNDEFINED, ESP_OTA_IMG_PENDING_VERIFY, ESP_OTA_IMG_VALID,
    ESP_OTA_IMG_NEW, ESP_OTA_IMG_INVALID, ESP_OTA_IMG_ABORTED
} esp_ota_img_states_t;

const esp_partition_t *esp_ota_get_running_partition(void);
const esp_partition_t *esp_ota_get_next_update_partition(const void *start);
esp_err_t esp_ota_get_state_partition(const esp_partition_t *part, esp_ota_img_states_t *state);
const esp_app_desc_t *esp_app_get_description(void);
esp_err_t esp_ota_abort(esp_ota_handle_t handle);
esp_err_t esp_ota_begin(const esp_partition_t *part, int size, esp_ota_handle_t *handle);
esp_err_t esp_ota_write(esp_ota_handle_t handle, const void *data, size_t size);
esp_err_t esp_ota_end(esp_ota_handle_t handle);
esp_err_t esp_ota_set_boot_partition(const esp_partition_t *part);
esp_err_t esp_ota_mark_app_valid_cancel_rollback(void);
int64_t esp_timer_get_time(void);
void esp_restart(void);
void vTaskDelay(int ms);
