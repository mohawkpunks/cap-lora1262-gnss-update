/* Cap LoRa-1262 の GNSS（AT6668）との通信。ESP32 の RX=G15・TX=G13、115200bps */
#pragma once
#include "../core/receiver.h"

void gnss_begin();
/* 届いた分を読み、必要なら有効化の命令を送る。loop() から呼び続ける */
void gnss_poll(Receiver &rx, uint32_t ms);
