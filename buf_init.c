#include <stdlib.h>
#include <string.h>
#include <time.h>

#define PACKET_LENGTH 65
#define HANDSHAKE_PACKET 0x01
#define DATASEND_PACKET 0x02

int get_cpu_temp(void);
int get_gpu_temp(void);

typedef __uint8_t fixed_packet[PACKET_LENGTH];
__uint16_t init_handshake_buf(fixed_packet buf) {
    //initialize handshake buffer
    memset(buf,0,PACKET_LENGTH);
    for (int i = 0; i < PACKET_LENGTH; i++) buf[i] = rand() & 0xFF;

    //fixed parts in the packet
    __uint8_t H=0x27;
    __uint8_t L=0x26;

    buf[0]=0x00; //reportID
    buf[1]=HANDSHAKE_PACKET;
    buf[2]=buf[3]=buf[4]=0;
    buf[5]=H;
    buf[6]=L;

    //handshake checksum part
    __uint16_t V=H*256+L;
    __uint16_t W = V ^ (buf[8]+(buf[7]+buf[9])*256+buf[10]);

    //big-endian
    buf[11]= W >>8;
    buf[12]= W & 0xFF;

    __uint8_t x=0,s=0;
    for (int i = 1; i < PACKET_LENGTH-4;i++) x^=((buf[i]*(i-1))&0xFF);
    buf[63]=x;
    for (int i = 1; i < PACKET_LENGTH-1;i++) s+=((buf[i]*(i-1))&0xFF);
    buf[64]=s;
    //return value for checksum
    __uint16_t K2 = ((buf[10] + 256*buf[9]) ^
           (L + buf[8] + 256*(H + buf[7]))) & 0xFFFF;
    return K2;


}
void init_datasend_buf(fixed_packet buf) {
    time_t raw_time = time(NULL);
    struct tm* t =localtime(&raw_time);

    memset(buf,0,PACKET_LENGTH);

    buf[0]=0x00; //reportID
    buf[1]=DATASEND_PACKET;
    //important info
    buf[2]=get_cpu_temp() / 1000;
    buf[3]=get_gpu_temp() / 1000;
    //time info
    buf[4]=t->tm_hour;
    buf[5]=t->tm_min;
    buf[6]=t->tm_sec;
    buf[7]=0; // millisec
    buf[8]=(t->tm_year+1900)/100;//year big-endian
    buf[9]=(t->tm_year+1900)%100;
    buf[10]=t->tm_mon+1;
    buf[11]=t->tm_mday; //1-31
    buf[12]=t->tm_wday; //0-6

}
