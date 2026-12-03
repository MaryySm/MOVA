#pragma once
// Copy to MovaRootCA.h and insert the CA that signs your API's HTTPS certificate.
// This public CA is not a password. TLS verification is never disabled in the firmware.
static const char MOVA_ROOT_CA_PEM[] = R"PEM(-----BEGIN CERTIFICATE-----
REPLACE_WITH_YOUR_API_ROOT_CA
-----END CERTIFICATE-----
)PEM";
