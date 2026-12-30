#pragma once
#define WIFI_SSID "your-network"
#define WIFI_PASS "your-password"
#define API_URL   "https://your-server/model/modeldata/create/"
#define ROOT_CA   "-----BEGIN CERTIFICATE-----\n...\n-----END CERTIFICATE-----\n"
#define MQ_WARMUP_MS 120000UL    // two minutes at power up. New sensors also need a long first burn-in
