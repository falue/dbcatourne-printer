#include "updater.h"
#include <Arduino.h>
#include <Preferences.h>
#include <esp_app_desc.h>
#include <esp_crt_bundle.h>
#include <esp_https_ota.h>

void checkForUpdate() {
  constexpr const char *URL = "https://raw.githubusercontent.com/falue/dbcatourne-printer/main/firmware.bin";
  esp_http_client_config_t http = {};
  http.url = URL;
  http.timeout_ms = 15000;
  http.crt_bundle_attach = esp_crt_bundle_attach;
  const esp_https_ota_config_t cfg = {.http_config = &http};
  esp_https_ota_handle_t ota;
  esp_err_t err = esp_https_ota_begin(&cfg, &ota);
  esp_app_desc_t remote;
  if (err == ESP_OK && (err = esp_https_ota_get_img_desc(ota, &remote)) != ESP_OK) esp_https_ota_abort(ota);
  if (err != ESP_OK) {
    Serial.printf("Update check: %s\n", esp_err_to_name(err));
    return;
  }

  // Builds are told apart by the hash of their ELF, which the image header carries.
  constexpr size_t N = sizeof remote.app_elf_sha256;
  Preferences prefs;
  prefs.begin("updater");
  uint8_t seen[N];  // GitHub's build at the last check
  const bool known = prefs.getBytes("seen", seen, N) == N;
  if (!known || !memcmp(seen, remote.app_elf_sha256, N) ||
      !memcmp(esp_app_get_description()->app_elf_sha256, remote.app_elf_sha256, N)) {
    prefs.putBytes("seen", remote.app_elf_sha256, N);  // first check, unchanged, or already running
    esp_https_ota_abort(ota);
    return;
  }

  Serial.println("Update: installing firmware.bin from GitHub");
  while ((err = esp_https_ota_perform(ota)) == ESP_ERR_HTTPS_OTA_IN_PROGRESS) {}
  if (err == ESP_OK && !esp_https_ota_is_complete_data_received(ota)) err = ESP_FAIL;
  if (err != ESP_OK) esp_https_ota_abort(ota);
  else err = esp_https_ota_finish(ota);
  if (err != ESP_OK) {
    Serial.printf("Update failed: %s\n", esp_err_to_name(err));  // tried again on the next boot
    return;
  }
  prefs.putBytes("seen", remote.app_elf_sha256, N);
  Serial.println("Update installed, restarting");
  esp_restart();
}
