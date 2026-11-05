#pragma once
constexpr char MOVA_SETUP_SERVICE[] = "df420001-7c58-4f43-985b-f4bfc4d8a611";
constexpr char MOVA_SETUP_WRITE[] = "df420002-7c58-4f43-985b-f4bfc4d8a611";
constexpr char MOVA_SETUP_STATUS[] = "df420003-7c58-4f43-985b-f4bfc4d8a611";
// Provisioning uses authenticated LE Secure Connections with a six-digit display passkey.
// UTF-8 JSON + LF, at most 2048 bytes; writes are split into 20-byte ATT packets.
// Credentials are accepted only during a physical, ten-minute setup window.
