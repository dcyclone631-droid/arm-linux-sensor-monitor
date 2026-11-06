#ifndef __MAX30100_ALGORITHM_H__
#define __MAX30100_ALGORITHM_H__

#define FS 100
#define BUFFER_SIZE  (FS* 5) 
#define HR_FIFO_SIZE 7
#define MA4_SIZE  4                                 // DO NOT CHANGE
#define HAMMING_SIZE  5                             // DO NOT CHANGE
#define MAX_BRIGHTNESS 255
#define min(x,y) ((x) < (y) ? (x) : (y))

extern unsigned int aun_ir_buffer[500]; 	        //IR LED   红外光数据，用于计算血氧
extern int n_ir_buffer_length;                      //数据长度
extern unsigned int aun_red_buffer[500];            //Red LED	红光数据，用于计算心率曲线以及计算心率
extern unsigned int un_min, un_max, un_prev_data; 
extern int n_sp02;                                  //SPO2值
extern char ch_spo2_valid;                          //用于显示SP02计算是否有效的指示符
extern int n_heart_rate;                            //心率值
extern char  ch_hr_valid;                           //用于显示心率计算是否有效的指示符
extern const unsigned short auw_hamm[31];           //Hamm=  long16(512* hamming(5)');
//uch_spo2_table is computed as  -45.060*ratioAverage* ratioAverage + 30.354 *ratioAverage + 94.845 ;
extern const unsigned char uch_spo2_table[184];
extern int an_dx[BUFFER_SIZE-MA4_SIZE]; // delta
extern int an_x[BUFFER_SIZE]; //ir
extern int an_y[BUFFER_SIZE]; //red
extern int n_brightness;
extern float f_temp;
extern char dis_hr, dis_spo2;

extern void maxim_heart_rate_and_oxygen_saturation(unsigned int *pun_ir_buffer,  unsigned int n_ir_buffer_length, unsigned int *pun_red_buffer, int *pn_spo2, char *pch_spo2_valid, int *pn_heart_rate, char *pch_hr_valid);


#endif