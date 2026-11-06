#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdio.h>
#include <math.h>
#include "max30100_algorithm.h"

static unsigned int make_sample(unsigned char msb, unsigned char mid, unsigned char lsb)
{
    return (((unsigned int)msb & 0x03) << 16) | ((unsigned int)mid << 8) | (unsigned int)lsb;
}

static int read_max30102_sample(int fd, unsigned int *red, unsigned int *ir)
{
    unsigned char temp[6] = {0};
    ssize_t nret;

    nret = read(fd, temp, sizeof(temp));
    if (nret < (ssize_t)sizeof(temp)) {
        perror("read max30102");
        return -1;
    }

    *red = make_sample(temp[0], temp[1], temp[2]);
    *ir = make_sample(temp[3], temp[4], temp[5]);

    return 0;
}

static void update_min_max(unsigned int red)
{
    if (un_min > red)
        un_min = red;

    if (un_max < red)
        un_max = red;
}

int main(void)
{
    int fdmax30102;
    int i;

    fdmax30102 = open("/dev/max30102", O_RDWR);
    if (fdmax30102 < 0) {
        perror("fail to open /dev/max30102");
        return -1;
    }

    printf("open max30102 success!\n");

    un_min = 0x3FFFF;
    un_max = 0;
    n_ir_buffer_length = 500;

    for (i = 0; i < n_ir_buffer_length; i++) {
        if (read_max30102_sample(fdmax30102, &aun_red_buffer[i], &aun_ir_buffer[i]) < 0) {
            close(fdmax30102);
            return -1;
        }

        update_min_max(aun_red_buffer[i]);
    }

    maxim_heart_rate_and_oxygen_saturation(aun_ir_buffer, n_ir_buffer_length,
                                           aun_red_buffer, &n_sp02,
                                           &ch_spo2_valid, &n_heart_rate,
                                           &ch_hr_valid);

    printf("500 samples calculate heart and spO2 success! heart=%d spo2=%d hr_valid=%d spo2_valid=%d\n",
           n_heart_rate, n_sp02, ch_hr_valid, ch_spo2_valid);

    while (1) {
        un_min = 0x3FFFF;
        un_max = 0;

        for (i = 100; i < 500; i++) {
            aun_red_buffer[i - 100] = aun_red_buffer[i];
            aun_ir_buffer[i - 100] = aun_ir_buffer[i];
            update_min_max(aun_red_buffer[i - 100]);
        }

        for (i = 400; i < 500; i++) {
            un_prev_data = aun_red_buffer[i - 1];

            if (read_max30102_sample(fdmax30102, &aun_red_buffer[i], &aun_ir_buffer[i]) < 0) {
                close(fdmax30102);
                return -1;
            }

            update_min_max(aun_red_buffer[i]);

            if (un_max > un_min) {
                if (aun_red_buffer[i] > un_prev_data) {
                    f_temp = aun_red_buffer[i] - un_prev_data;
                    f_temp /= (un_max - un_min);
                    f_temp *= MAX_BRIGHTNESS;
                    n_brightness -= (int)f_temp;
                    if (n_brightness < 0)
                        n_brightness = 0;
                } else {
                    f_temp = un_prev_data - aun_red_buffer[i];
                    f_temp /= (un_max - un_min);
                    f_temp *= MAX_BRIGHTNESS;
                    n_brightness += (int)f_temp;
                    if (n_brightness > MAX_BRIGHTNESS)
                        n_brightness = MAX_BRIGHTNESS;
                }
            }

            if (ch_hr_valid == 1 && n_heart_rate < 120) {
                dis_hr = n_heart_rate;
                dis_spo2 = n_sp02;
            } else {
                dis_hr = 0;
                dis_spo2 = 0;
            }
        }

        maxim_heart_rate_and_oxygen_saturation(aun_ir_buffer, n_ir_buffer_length,
                                               aun_red_buffer, &n_sp02,
                                               &ch_spo2_valid, &n_heart_rate,
                                               &ch_hr_valid);

        printf("n_brightness=%d, heart=%d BPM, spO2=%d\r\n",
               n_brightness, dis_hr, dis_spo2);
    }

    close(fdmax30102);
    return 0;
}
