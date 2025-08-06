#pragma once

#include <cstdint>
#include <vector>
#include <numeric>

// A collection of checksum and CRC functions.
namespace Checksums {

// Simple 8-bit summation checksum
uint8_t summation_8bit(const std::vector<uint8_t>& data) {
    uint32_t sum = 0;
    for (uint8_t byte : data) {
        sum += byte;
    }
    return static_cast<uint8_t>(sum & 0xFF);
}

// Fletcher-16 checksum
uint16_t fletcher16(const std::vector<uint8_t>& data) {
    uint16_t sum1 = 0;
    uint16_t sum2 = 0;
    for (uint8_t byte : data) {
        sum1 = (sum1 + byte) % 255;
        sum2 = (sum2 + sum1) % 255;
    }
    return (sum2 << 8) | sum1;
}

// IP Header Checksum (16-bit one's complement)
uint16_t ip_header_checksum(const std::vector<uint8_t>& data) {
    uint32_t sum = 0;
    size_t count = data.size();
    const uint16_t* ptr = reinterpret_cast<const uint16_t*>(data.data());

    while (count > 1) {
        sum += *ptr++;
        count -= 2;
    }

    if (count > 0) {
        sum += *reinterpret_cast<const uint8_t*>(ptr);
    }

    while (sum >> 16) {
        sum = (sum & 0xFFFF) + (sum >> 16);
    }

    return static_cast<uint16_t>(~sum);
}

// CRC-8 with SAE-J1850 parameters
uint8_t crc8_sae_j1850(const std::vector<uint8_t>& data) {
    uint8_t crc = 0xFF;
    const uint8_t poly = 0x1D;
    for (uint8_t byte : data) {
        crc ^= byte;
        for (int i = 0; i < 8; ++i) {
            if (crc & 0x80) {
                crc = (crc << 1) ^ poly;
            } else {
                crc <<= 1;
            }
        }
    }
    return crc;
}

// CRC-16 with MODBUS parameters
uint16_t crc16_modbus(const std::vector<uint8_t>& data) {
    uint16_t crc = 0xFFFF;
    const uint16_t poly = 0xA001; // Reversed polynomial
    for (uint8_t byte : data) {
        crc ^= byte;
        for (int i = 0; i < 8; ++i) {
            if (crc & 0x0001) {
                crc = (crc >> 1) ^ poly;
            } else {
                crc >>= 1;
            }
        }
    }
    return crc;
}

// Standard Ethernet CRC-32
uint32_t crc32_ethernet(const std::vector<uint8_t>& data) {
    uint32_t crc = 0xFFFFFFFF;
    const uint32_t poly = 0x04C11DB7; // Normal polynomial
    for (uint8_t byte : data) {
        crc ^= (static_cast<uint32_t>(byte) << 24);
        for (int i = 0; i < 8; ++i) {
            if (crc & 0x80000000) {
                crc = (crc << 1) ^ poly;
            } else {
                crc <<= 1;
            }
        }
    }
    return crc;
}

} // namespace Checksums