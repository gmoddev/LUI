#pragma once
#include "LuiRuntime.h"
#include <cstdlib>
#include <fstream>
#include <stdexcept>
#include <string>

// This test launcher only accepts the local benchmark's loopback projects.
// The runtime still verifies the certificate chain and the IP address.
static void BindTestCertificate(LuiRuntime* Runtime, bool LoopbackOnly) {
    const char* Path = std::getenv("FAIR_CERT");
    if (!LoopbackOnly || !Path || !*Path) throw std::runtime_error("MissingLoopbackCertificate");
    std::ifstream File(Path, std::ios::binary | std::ios::ate);
    const auto Size = File.tellg();
    if (Size <= 0 || Size > 16384) throw std::runtime_error("InvalidLoopbackCertificate");
    std::string Pem(static_cast<size_t>(Size), '\0');
    File.seekg(0);
    if (!File.read(Pem.data(), static_cast<std::streamsize>(Pem.size())))
        throw std::runtime_error("UnreadableLoopbackCertificate");
    LuiTlsOptionsV1 Options{sizeof(Options), 1, Pem.data(), static_cast<uint32_t>(Pem.size()), nullptr, 0, nullptr, 0};
    if (!Lui_SetTlsOptions(Runtime, &Options)) throw std::runtime_error("UntrustedLoopbackCertificate");
}
