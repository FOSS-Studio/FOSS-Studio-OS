// DDSClient.hpp
//
// C++ replacement for the old JNI-based framework_DDSClient. Connects
// to the dds.c compositor over the same Unix socket protocol
// (DDSFrame header + raw RGBA payload) that dds.c already expects -
// no protocol changes needed on the dds.c side.
//
// NOT YET TESTED against a running dds.c instance - the protocol
// struct layout matches dds.c's struct DDSFrame field-for-field
// (verified by inspection), but this has not been run against the
// actual compositor process yet, only compiled in isolation.

#pragma once

#include <cstdint>
#include <cstring>
#include <string>

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace rootos {

// Must match struct DDSFrame in dds.c EXACTLY - same field order,
// same types, since this is sent as a raw byte blob over the socket
// with no serialization framing beyond the struct layout itself.
struct DDSFrameHeader {
    uint32_t version = 1;
    uint32_t width = 0;
    uint32_t height = 0;
    int32_t  x = 0;
    int32_t  y = 0;
    int32_t  z_order = 0;
    uint32_t format = 0;
    uint32_t data_size = 0;
};

class DDSClient {
public:
    DDSClient() = default;

    ~DDSClient() {
        disconnect();
    }

    DDSClient(const DDSClient&) = delete;
    DDSClient& operator=(const DDSClient&) = delete;

    bool connect(const std::string& socketPath = "/tmp/dds.sock") {
        fd_ = socket(AF_UNIX, SOCK_STREAM, 0);
        if (fd_ < 0) {
            return false;
        }

        struct sockaddr_un addr;
        memset(&addr, 0, sizeof(addr));
        addr.sun_family = AF_UNIX;
        strncpy(addr.sun_path, socketPath.c_str(), sizeof(addr.sun_path) - 1);

        if (::connect(fd_, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
            close(fd_);
            fd_ = -1;
            return false;
        }

        return true;
    }

    bool isConnected() const {
        return fd_ >= 0;
    }

    // Sends one frame to the compositor: position, z_order, and the
    // raw RGBA pixel data. Returns false if the write fails (e.g.
    // dds.c closed the connection because validate_header rejected
    // a previous malformed frame, or the process isn't running).
    bool sendFrame(int32_t x, int32_t y, int32_t zOrder,
                   int32_t width, int32_t height,
                   const unsigned char* rgbaData, int32_t dataSize) {
        if (fd_ < 0) {
            return false;
        }

        DDSFrameHeader header;
        header.version = 1;
        header.width = static_cast<uint32_t>(width);
        header.height = static_cast<uint32_t>(height);
        header.x = x;
        header.y = y;
        header.z_order = zOrder;
        header.format = 0; // RGBA8888, the only format dds.c currently understands
        header.data_size = static_cast<uint32_t>(dataSize);

        ssize_t written = write(fd_, &header, sizeof(header));
        if (written != (ssize_t)sizeof(header)) {
            return false;
        }

        ssize_t totalSent = 0;
        while (totalSent < dataSize) {
            ssize_t sent = write(fd_, rgbaData + totalSent, dataSize - totalSent);
            if (sent <= 0) {
                return false;
            }
            totalSent += sent;
        }

        return true;
    }

    void disconnect() {
        if (fd_ >= 0) {
            close(fd_);
            fd_ = -1;
        }
    }

private:
    int fd_ = -1;
};

} // namespace rootos
