#include <jni.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <stdint.h>

#define DDS_SOCKET "/tmp/dds.sock"
#define DDS_VERSION 1

struct DDSFrame {
    uint32_t version;
    uint32_t width;
    uint32_t height;
    int32_t  x;
    int32_t  y;
    int32_t  z_order;
    uint32_t format;
    uint32_t data_size;
};

static int sock_fd = -1;

JNIEXPORT jboolean JNICALL Java_framework_DDSClient_connect
  (JNIEnv *env, jobject obj) {
    struct sockaddr_un addr;
    sock_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (sock_fd < 0) return JNI_FALSE;

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, DDS_SOCKET, sizeof(addr.sun_path) - 1);

    if (connect(sock_fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        close(sock_fd);
        sock_fd = -1;
        return JNI_FALSE;
    }
    return JNI_TRUE;
}

JNIEXPORT void JNICALL Java_framework_DDSClient_sendFrame
  (JNIEnv *env, jobject obj, jint x, jint y, jint zOrder,
   jint width, jint height, jbyteArray pixels) {
    if (sock_fd < 0) return;

    struct DDSFrame header;
    header.version   = DDS_VERSION;
    header.width     = width;
    header.height    = height;
    header.x         = x;
    header.y         = y;
    header.z_order   = zOrder;
    header.format    = 1;
    header.data_size = width * height * 4;

    write(sock_fd, &header, sizeof(header));

    jbyte *data = (*env)->GetByteArrayElements(env, pixels, NULL);
    write(sock_fd, data, header.data_size);
    (*env)->ReleaseByteArrayElements(env, pixels, data, JNI_ABORT);
}

JNIEXPORT void JNICALL Java_framework_DDSClient_disconnect
  (JNIEnv *env, jobject obj) {
    if (sock_fd >= 0) {
        close(sock_fd);
        sock_fd = -1;
    }
}
