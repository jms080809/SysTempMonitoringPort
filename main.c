#include <stdio.h>
#include <hidapi/hidapi.h>
#include <stdlib.h>
#include <time.h>
#include <dirent.h>


#define VENDOR_ID 0x0145
#define PRODUCT_ID 0x1001
#define PACKET_LENGTH 65
#define HANDSHAKE_PACKET 0x01
#define DATASEND_PACKET 0x02

typedef __uint8_t fixed_packet[PACKET_LENGTH];

__uint16_t init_handshake_buf();
void init_datasend_buf();

int main(void) {
    srand((unsigned int) time(NULL));

    int res;
    hid_device *handle;
    handle = hid_open(VENDOR_ID,PRODUCT_ID,NULL);

    if (!handle) {
        printf("%ls",hid_error(handle));
        hid_exit();
        return -1;
    }

    //--------------------------------------
    fixed_packet handshake_buf;
    fixed_packet send_packet_buf;
    fixed_packet output_buf;

    __uint16_t checksum_val = init_handshake_buf(handshake_buf);

    //hid connection
    res = hid_write(handle, handshake_buf, sizeof(handshake_buf));
    printf("write: %d\n", res);                  // 성공이면 65
    if (res < 0) printf("err: %ls\n", hid_error(handle));

    //checksum verification
    res = hid_read_timeout(handle, output_buf, sizeof(output_buf), 5000);
    printf("read: %d\n", res);

    int checksum_verified = checksum_val == (__uint16_t)(output_buf[4]<<8)+output_buf[5];
    printf("expect %04x, got %04x\n", checksum_val, (__uint16_t)(output_buf[4]<<8)+output_buf[5]);

    if (!checksum_verified) {
        printf("checksum verification failed\n");
        return 1;
    }
    printf("checksum verification success\n");

    //send packets continuously
    struct timespec delayreq = {0, 500000000L};
    printf("sending temperature packets...\n");
    while (1) {
        init_datasend_buf(send_packet_buf);
        hid_write(handle,send_packet_buf,sizeof(send_packet_buf));
        printf("cpu:%hhu,gpu:%hhu\n",send_packet_buf[2],send_packet_buf[3]);
        nanosleep(&delayreq,NULL);
    }


    hid_exit();
    return 0;
}
