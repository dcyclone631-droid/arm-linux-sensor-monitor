/**
 * mini_sim_server.c — 多模态传感器 TCP 服务器
 *
 * 支持双模式自动切换:
 *   REAL模式 — 有 MAX30102 + ADXL345 硬件时，读取真实传感器数据
 *   SIM 模式 — 无硬件时，使用数学模拟数据
 *
 * 协议: $TYPE,field1,field2,...#
 * 监听端口: 9000
 *
 * 编译: gcc mini_sim_server.c -o mini_sim_server -lm
 * 运行: ./mini_sim_server
 */

/* ================================================================
 *  1. 头文件 & 宏定义
 * ================================================================ */
#if defined(_WIN32) && !defined(_WIN32_WINNT)
#define _WIN32_WINNT 0x0600          /* Condition Variable: Windows Vista+ */
#endif

#include <stdio.h>

#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <math.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdatomic.h>          /* 采集线程运行标志用原子量，避免 volatile 数据竞争 */
#include <sys/types.h>          /* ssize_t, 兼容老 Linux */

#ifdef _WIN32
    #include <winsock2.h>
    #include <windows.h>
    #include <mmsystem.h>
    #include <process.h>
    #pragma comment(lib, "ws2_32.lib")
    #pragma comment(lib, "winmm.lib")
    #define close closesocket
    /* Windows 无 select/poll 用于普通 fd，强制 SIM 模式 */
    #define FORCE_SIM_MODE 1
#else
    #include <sys/socket.h>
    #include <sys/select.h>
    #include <netinet/in.h>
    #include <arpa/inet.h>
    #include <pthread.h>
#endif

#define PORT                    9000
#define DEFAULT_RATE_MS         200             /* 默认 5 帧/秒 */
#define MIN_RATE_MS             10
#define MAX_RATE_MS             5000
#define ACQ_INTERVAL_US         20000LL         /* 采集线程 50 Hz */
#define HBT_INTERVAL_US         2000000LL       /* 心跳周期 2 秒 */
#define FRAGMENT_DELAY_US       100000LL        /* 拆包片段间隔 100 ms */
#define FRAME_BUF_SIZE          512
#define CMD_BUF_SIZE            1024
#define RING_CAPACITY           256
#define RING_WAIT_MS            100             /* 条件变量最长睡眠, 保证停止请求 100 ms 内可见 */

typedef enum {
    SOURCE_AUTO = 0,
    SOURCE_SIM,
    SOURCE_HW
} source_mode_t;

typedef struct {
    int fragment;           /* --fragment: 每帧拆成两次 send */
    int drop_every;         /* --drop N: 每 N 帧丢 1 帧, 0=不丢 */
    int rate_ms;            /* --rate R: 下发周期, 毫秒 */
    source_mode_t source;   /* --source auto|sim|hw */
} sim_options_t;

static sim_options_t g_opts = { 0, 0, DEFAULT_RATE_MS, SOURCE_AUTO };
static long long     g_start_us = 0;
static volatile sig_atomic_t g_stop_requested = 0;

/* MAX30102 算法参数 */
#define FS                      100
#define BUFFER_SIZE             (FS * 5)        /* 500 */
#define HR_FIFO_SIZE            7
#define MA4_SIZE                4
#define HAMMING_SIZE            5
#define MAX_BRIGHTNESS          255
#define MIN(x,y)                ((x) < (y) ? (x) : (y))

/* ================================================================
 *  2. 数据结构
 * ================================================================ */
typedef struct {
    double ax, ay, az, acc;
    int    hr, spo2;
    int    red, ir;
    double pitch, roll, yaw;
    const char *motion;
    const char *quality;
    const char *contact;
    const char *alarm;
    char   time_str[16];
} monitor_data_t;

/* ================================================================
 *  3. MAX30102 算法全局变量 & 函数 (嵌入自 max30100_algorithm.c)
 * ================================================================ */
static unsigned int aun_ir_buffer[500];
static int          n_ir_buffer_length = 500;
static unsigned int aun_red_buffer[500];
static unsigned int un_min, un_max, un_prev_data;
static int          n_sp02;
static char         ch_spo2_valid;
static int          n_heart_rate;
static char         ch_hr_valid;
static const unsigned short auw_hamm[31] = { 41, 276, 512, 276, 41 };
static const unsigned char uch_spo2_table[184] = {
    95,95,95,96,96,96,97,97,97,97, 97,98,98,98,98,98,99,99,99,99,
    99,99,99,99,100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,
    100,100,100,100,99,99,99,99,99,99,99,98,98,98,98,98,98,97,97,97,
    97,96,96,96,95,95,95,94,94,94,93,93,93,92,92,92,91,91,90,90,
    89,89,89,88,88,87,87,86,86,85,85,84,84,83,82,82,81,81,80,80,
    79,78,78,77,76,76,75,74,74,73,72,72,71,70,69,69,68,67,66,66,
    65,64,63,62,62,61,60,59,58,57,56,56,55,54,53,52,51,50,49,48,
    47,46,45,44,43,42,41,40,39,38,37,36,35,34,33,31,30,29,28,27,
    26,25,23,22,21,20,19,17,16,15,14,12,11,10,9,7,6,5,3,2,1
};
static int  an_dx[BUFFER_SIZE - MA4_SIZE];
static int  an_x[BUFFER_SIZE];
static int  an_y[BUFFER_SIZE];
static int  n_brightness;
static float f_temp;
static char  dis_hr = 0, dis_spo2 = 0;

/* ---- 排序辅助函数 ---- */
static void maxim_sort_indices_descend(int *pn_x, int *pn_indx, int n_size)
{
    int i, j, n_temp;
    for (i = 1; i < n_size; i++) {
        n_temp = pn_indx[i];
        for (j = i; j > 0 && pn_x[n_temp] > pn_x[pn_indx[j - 1]]; j--)
            pn_indx[j] = pn_indx[j - 1];
        pn_indx[j] = n_temp;
    }
}

static void maxim_sort_ascend(int *pn_x, int n_size)
{
    int i, j, n_temp;
    for (i = 1; i < n_size; i++) {
        n_temp = pn_x[i];
        for (j = i; j > 0 && n_temp < pn_x[j - 1]; j--)
            pn_x[j] = pn_x[j - 1];
        pn_x[j] = n_temp;
    }
}

/* ---- 峰值检测 ---- */
static void maxim_peaks_above_min_height(int *pn_locs, int *pn_npks,
                                          int *pn_x, int n_size,
                                          int n_min_height)
{
    int i = 1, n_width;
    *pn_npks = 0;
    while (i < n_size - 1) {
        if (pn_x[i] > n_min_height && pn_x[i] > pn_x[i - 1]) {
            n_width = 1;
            while (i + n_width < n_size && pn_x[i] == pn_x[i + n_width])
                n_width++;
            if (pn_x[i] > pn_x[i + n_width] && (*pn_npks) < 15) {
                pn_locs[(*pn_npks)++] = i;
                i += n_width + 1;
            } else {
                i += n_width;
            }
        } else {
            i++;
        }
    }
}

static void maxim_remove_close_peaks(int *pn_locs, int *pn_npks,
                                      int *pn_x, int n_min_distance)
{
    int i, j, n_old_npks, n_dist;
    maxim_sort_indices_descend(pn_x, pn_locs, *pn_npks);
    for (i = -1; i < *pn_npks; i++) {
        n_old_npks = *pn_npks;
        *pn_npks = i + 1;
        for (j = i + 1; j < n_old_npks; j++) {
            n_dist = pn_locs[j] - (i == -1 ? -1 : pn_locs[i]);
            if (n_dist > n_min_distance || n_dist < -n_min_distance)
                pn_locs[(*pn_npks)++] = pn_locs[j];
        }
    }
    maxim_sort_ascend(pn_locs, *pn_npks);
}

static void maxim_find_peaks(int *pn_locs, int *pn_npks, int *pn_x,
                              int n_size, int n_min_height,
                              int n_min_distance, int n_max_num)
{
    maxim_peaks_above_min_height(pn_locs, pn_npks, pn_x, n_size, n_min_height);
    maxim_remove_close_peaks(pn_locs, pn_npks, pn_x, n_min_distance);
    *pn_npks = MIN(*pn_npks, n_max_num);
}

/* ---- 心率 & 血氧计算 ---- */
static void maxim_heart_rate_and_oxygen_saturation(
    unsigned int *pun_ir_buffer, unsigned int n_ir_len,
    unsigned int *pun_red_buffer,
    int *pn_spo2, char *pch_spo2_valid,
    int *pn_heart_rate, char *pch_hr_valid)
{
    unsigned int un_ir_mean;
    int k, n_i_ratio_count;
    int i, s, m, n_exact_ir_valley_locs_count, n_middle_idx;
    int n_th1, n_npks, n_c_min;
    int an_ir_valley_locs[15];
    int an_exact_ir_valley_locs[15];
    int an_dx_peak_locs[15];
    int n_peak_interval_sum;
    int n_y_ac, n_x_ac;
    int n_y_dc_max, n_x_dc_max;
    int n_y_dc_max_idx, n_x_dc_max_idx;
    int an_ratio[5], n_ratio_average;
    int n_nume, n_denom;

    /* ---- 去直流 ---- */
    un_ir_mean = 0;
    for (k = 0; k < (int)n_ir_len; k++)
        un_ir_mean += pun_ir_buffer[k];
    un_ir_mean /= n_ir_len;
    for (k = 0; k < (int)n_ir_len; k++)
        an_x[k] = (int)pun_ir_buffer[k] - (int)un_ir_mean;

    /* ---- 4点滑动平均 ---- */
    for (k = 0; k < BUFFER_SIZE - MA4_SIZE; k++) {
        n_denom = an_x[k] + an_x[k + 1] + an_x[k + 2] + an_x[k + 3];
        an_x[k] = n_denom / 4;
    }
    /* ---- 差分 ---- */
    for (k = 0; k < BUFFER_SIZE - MA4_SIZE - 1; k++)
        an_dx[k] = an_x[k + 1] - an_x[k];
    /* ---- 2点滑动平均 ---- */
    for (k = 0; k < BUFFER_SIZE - MA4_SIZE - 2; k++)
        an_dx[k] = (an_dx[k] + an_dx[k + 1]) / 2;
    /* ---- Hamming 窗 ---- */
    for (i = 0; i < BUFFER_SIZE - HAMMING_SIZE - MA4_SIZE - 2; i++) {
        s = 0;
        for (k = i; k < i + HAMMING_SIZE; k++)
            s -= an_dx[k] * auw_hamm[k - i];
        an_dx[i] = s / 1146;
    }

    /* ---- 阈值 & 峰值检测 ---- */
    n_th1 = 0;
    for (k = 0; k < BUFFER_SIZE - HAMMING_SIZE; k++)
        n_th1 += (an_dx[k] > 0) ? an_dx[k] : (0 - an_dx[k]);
    n_th1 /= (BUFFER_SIZE - HAMMING_SIZE);

    maxim_find_peaks(an_dx_peak_locs, &n_npks, an_dx,
                     BUFFER_SIZE - HAMMING_SIZE, n_th1, 8, 5);

    n_peak_interval_sum = 0;
    if (n_npks >= 2) {
        for (k = 1; k < n_npks; k++)
            n_peak_interval_sum +=
                (an_dx_peak_locs[k] - an_dx_peak_locs[k - 1]);
        n_peak_interval_sum /= (n_npks - 1);
        *pn_heart_rate = (int)(6000 / n_peak_interval_sum);
        *pch_hr_valid = 1;
    } else {
        *pn_heart_rate = -999;
        *pch_hr_valid = 0;
    }

    for (k = 0; k < n_npks; k++)
        an_ir_valley_locs[k] = an_dx_peak_locs[k] + HAMMING_SIZE / 2;

    /* ---- 原始值复制 ---- */
    for (k = 0; k < (int)n_ir_len; k++) {
        an_x[k] = (int)pun_ir_buffer[k];
        an_y[k] = (int)pun_red_buffer[k];
    }

    /* ---- 精确定位谷底 ---- */
    n_exact_ir_valley_locs_count = 0;
    for (k = 0; k < n_npks; k++) {
        m = an_ir_valley_locs[k];
        n_c_min = 16777216;
        if (m + 5 < BUFFER_SIZE - HAMMING_SIZE && m - 5 > 0) {
            int found = 0;
            for (i = m - 5; i < m + 5; i++) {
                if (an_x[i] < n_c_min) {
                    n_c_min = an_x[i];
                    an_exact_ir_valley_locs[k] = i;
                    found = 1;
                }
            }
            if (found)
                n_exact_ir_valley_locs_count++;
        }
    }

    if (n_exact_ir_valley_locs_count < 2) {
        *pn_spo2 = -999;
        *pch_spo2_valid = 0;
        return;
    }

    /* ---- 4点滑动平均 ---- */
    for (k = 0; k < BUFFER_SIZE - MA4_SIZE; k++) {
        an_x[k] = (an_x[k] + an_x[k + 1] + an_x[k + 2] + an_x[k + 3]) / 4;
        an_y[k] = (an_y[k] + an_y[k + 1] + an_y[k + 2] + an_y[k + 3]) / 4;
    }

    /* ---- SpO2 比值计算 ---- */
    n_ratio_average = 0;
    n_i_ratio_count = 0;
    for (k = 0; k < 5; k++) an_ratio[k] = 0;

    for (k = 0; k < n_exact_ir_valley_locs_count; k++) {
        if (an_exact_ir_valley_locs[k] > BUFFER_SIZE) {
            *pn_spo2 = -999;
            *pch_spo2_valid = 0;
            return;
        }
    }

    for (k = 0; k < n_exact_ir_valley_locs_count - 1; k++) {
        n_y_dc_max = -16777216;
        n_x_dc_max = -16777216;
        if (an_exact_ir_valley_locs[k + 1] -
            an_exact_ir_valley_locs[k] > 10) {
            for (i = an_exact_ir_valley_locs[k];
                 i < an_exact_ir_valley_locs[k + 1]; i++) {
                if (an_x[i] > n_x_dc_max) {
                    n_x_dc_max = an_x[i];
                    n_x_dc_max_idx = i;
                }
                if (an_y[i] > n_y_dc_max) {
                    n_y_dc_max = an_y[i];
                    n_y_dc_max_idx = i;
                }
            }
            n_y_ac = (an_y[an_exact_ir_valley_locs[k + 1]] -
                      an_y[an_exact_ir_valley_locs[k]]) *
                     (n_y_dc_max_idx - an_exact_ir_valley_locs[k]);
            n_y_ac = an_y[an_exact_ir_valley_locs[k]] +
                     n_y_ac / (an_exact_ir_valley_locs[k + 1] -
                               an_exact_ir_valley_locs[k]);
            n_y_ac = an_y[n_y_dc_max_idx] - n_y_ac;

            n_x_ac = (an_x[an_exact_ir_valley_locs[k + 1]] -
                      an_x[an_exact_ir_valley_locs[k]]) *
                     (n_x_dc_max_idx - an_exact_ir_valley_locs[k]);
            n_x_ac = an_x[an_exact_ir_valley_locs[k]] +
                     n_x_ac / (an_exact_ir_valley_locs[k + 1] -
                               an_exact_ir_valley_locs[k]);
            n_x_ac = an_x[n_y_dc_max_idx] - n_x_ac;

            n_nume = (n_y_ac * n_x_dc_max) >> 7;
            n_denom = (n_x_ac * n_y_dc_max) >> 7;
            if (n_denom > 0 && n_i_ratio_count < 5 && n_nume != 0) {
                an_ratio[n_i_ratio_count] = (n_nume * 20) / n_denom;
                n_i_ratio_count++;
            }
        }
    }

    maxim_sort_ascend(an_ratio, n_i_ratio_count);
    n_middle_idx = n_i_ratio_count / 2;
    if (n_middle_idx > 1)
        n_ratio_average =
            (an_ratio[n_middle_idx - 1] + an_ratio[n_middle_idx]) / 2;
    else
        n_ratio_average = an_ratio[n_middle_idx];

    if (n_ratio_average > 2 && n_ratio_average < 184) {
        *pn_spo2 = uch_spo2_table[n_ratio_average];
        *pch_spo2_valid = 1;
    } else {
        *pn_spo2 = -999;
        *pch_spo2_valid = 0;
    }
}

/* ================================================================
 *  4. 全局状态 — 模式 & 传感器文件描述符
 * ================================================================ */
static int g_mode      = 0;    /* 0 = SIM, 1 = REAL(至少一个传感器在线) */
static int fd_adxl345  = -1;
static int fd_max30102 = -1;

/* 传感器在线/新鲜度: 两个传感器独立判断, 单个故障不影响另一个 */
static int       g_adxl_online     = 0;
static int       g_max_online      = 0;
static int       g_adxl_stale      = 0;
static int       g_max_stale       = 0;
static long long g_adxl_last_ok_us = 0;
static long long g_max_last_ok_us  = 0;

#define ADXL_STALE_US   (1LL * 1000000)     /* 1 s 没有新样本 → ADXL345 判失效 */
#define MAX_STALE_US    (2LL * 1000000)     /* 2 s 没有新样本 → MAX30102 判失效 */

/* PPG 输入速率统计 (每 5 s 打印一次, 用于核对算法采样率) */
static int       g_ppg_fs          = FS;    /* --fs: 实际喂给算法的采样率, 默认按 FS */
static unsigned long g_ppg_samples = 0;
static unsigned long g_ppg_rate_cnt = 0;
static long long g_ppg_rate_start_us = 0;
static double    g_ppg_rate_hz     = 0.0;
static int       g_fs_explicit     = 0;    /* 用户显式给了 --fs 就不再自动对齐 */
static int       g_fs_auto_aligned = 0;

static long long monotonic_us(void);   /* 定义在后面, 这里先声明 */

/* PPG 环形缓冲 (真实模式用) */
static int g_ppg_buf_idx   = 0;    /* 写入位置 */
static int g_ppg_buf_count = 0;    /* 已写入采样数 */
static int g_hr_result     = 0;    /* 最近一次 HR 结果 */
static int g_spo2_result   = 0;    /* 最近一次 SpO2 结果 */
static int g_hr_spo2_valid = 0;    /* 结果是否有效 */

/* 加速度缓存 (真实模式用) */
static double g_real_ax = 0, g_real_ay = 0, g_real_az = 0;
static double g_real_roll = 0, g_real_pitch = 0;

/* ================================================================
 *  5. 传感器接口函数
 * ================================================================ */

/* ---- ADXL345: 读取三轴加速度 (单位 g) & 计算 Roll/Pitch ---- */
static int adxl345_read(double *pdx, double *pdy, double *pdz)
{
    unsigned char data[6] = {0};
    ssize_t n;

    n = read(fd_adxl345, data, 6);
    if (n != 6)
        return -1;

    *pdx = ((short)(data[1] << 8 | data[0])) / 256.0;
    *pdy = ((short)(data[3] << 8 | data[2])) / 256.0;
    *pdz = ((short)(data[5] << 8 | data[4])) / 256.0;

    return 0;
}

static void adxl345_get_roll_pitch(double ax, double ay, double az,
                                   double *proll, double *ppitch)
{
    *proll  = atan(ay / sqrt(az * az + ax * ax)) * 180.0 / 3.1415926;
    *ppitch = atan(-ax / sqrt(ay * ay + az * az)) * 180.0 / 3.1415926;
}

/* ---- MAX30102: 非阻塞读取一个采样 (使用 select 超时) ---- */
static int max30102_read_sample_nb(int fd, unsigned int *red, unsigned int *ir)
{
    fd_set fds;
    struct timeval tv;
    unsigned char buf[6];
    ssize_t n;

    FD_ZERO(&fds);
    FD_SET(fd, &fds);
    tv.tv_sec  = 0;
    tv.tv_usec = 5000;      /* 最多等 5ms: 超过 20ms 采集周期会把节拍拖偏 */

    int ret = select(fd + 1, &fds, NULL, NULL, &tv);
    if (ret <= 0)
        return -1;          /* 超时或无数据 */

    n = read(fd, buf, sizeof(buf));
    if (n < (ssize_t)sizeof(buf))
        return -1;

    /* 3 字节 RED + 3 字节 IR, 高 2 位为 0 */
    *red = ((unsigned int)(buf[0] & 0x03) << 16)
         | ((unsigned int)buf[1] << 8)
         |  (unsigned int)buf[2];
    *ir  = ((unsigned int)(buf[3] & 0x03) << 16)
         | ((unsigned int)buf[4] << 8)
         |  (unsigned int)buf[5];

    return 0;
}

/* ---- 传感器初始化 & 模式检测 ----
 * 两个传感器独立打开: 只坏一个时另一个仍按真实数据工作,
 * 不能因为 MAX30102 打不开就把已经打开的 ADXL345 也关掉退回全模拟。 */
static int sensors_init(void)
{
    fd_adxl345 = open("/dev/adxl345", O_RDWR);
    g_adxl_online = (fd_adxl345 >= 0);
    if (!g_adxl_online)
        printf("[SENSOR] /dev/adxl345 not available (acc will be marked invalid)\n");

    fd_max30102 = open("/dev/max30102", O_RDWR);
    g_max_online = (fd_max30102 >= 0);
    if (!g_max_online)
        printf("[SENSOR] /dev/max30102 not available (ppg will be marked invalid)\n");

    g_mode = (g_adxl_online || g_max_online) ? 1 : 0;
    if (g_mode)
        printf("[SENSOR] REAL mode: adxl345=%s max30102=%s\n",
               g_adxl_online ? "on" : "off", g_max_online ? "on" : "off");
    else
        printf("[SENSOR] no sensor node found → SIM mode\n");
    return g_mode;
}

static void sensors_close(void)
{
    if (fd_adxl345 >= 0)  { close(fd_adxl345);  fd_adxl345  = -1; }
    if (fd_max30102 >= 0) { close(fd_max30102); fd_max30102 = -1; }
}

/* ---- 重置 PPG 缓冲 (每次连接时) ---- */
static void ppg_buffer_reset(void)
{
    g_ppg_buf_idx   = 0;
    g_ppg_buf_count = 0;
    g_hr_result     = 0;
    g_spo2_result   = 0;
    g_hr_spo2_valid = 0;
    memset(aun_red_buffer, 0, sizeof(aun_red_buffer));
    memset(aun_ir_buffer,  0, sizeof(aun_ir_buffer));
}

/* ---- 运行 HR/SpO2 算法 (在缓冲满 500 时) ---- */
static void ppg_run_algorithm(void)
{
    int hr = -999, spo2 = -999;
    char hr_ok = 0, spo2_ok = 0;

    /* 复制到算法使用的全局缓冲 (C89 兼容, 变量声明在 for 外部) */
    int i;
    for (i = 0; i < 500; i++) {
        int src = (g_ppg_buf_idx - 500 + i + 500) % 500;
        aun_ir_buffer[i]  = aun_ir_buffer[src];
        aun_red_buffer[i] = aun_red_buffer[src];
    }

    maxim_heart_rate_and_oxygen_saturation(
        aun_ir_buffer, 500, aun_red_buffer,
        &spo2, &spo2_ok, &hr, &hr_ok);

    if (hr_ok && hr > 0 && hr < 250) {
        /* Maxim 参考算法内部按 FS=100 换算 (6000 / 峰值间隔样本数),
           若实际喂入速率不是 100 Hz, 结果会整倍偏大/偏小, 这里按 --fs 折算。 */
        if (g_ppg_fs != FS) {
            double corrected = (double)hr * (double)g_ppg_fs / (double)FS;
            int adj = (int)(corrected + 0.5);
            if (adj > 0 && adj < 250) hr = adj;
        }
        g_hr_result = hr;
        g_hr_spo2_valid = 1;
    }
    if (spo2_ok && spo2 > 0 && spo2 <= 100) {
        g_spo2_result = spo2;
    }
}

/* ================================================================
 *  6. 数据生成
 * ================================================================ */

/* ---- 模拟数据生成（tick 以 50 Hz 采集节拍推进） ---- */
static void generate_sim_data(monitor_data_t *out, int tick)
{
    double t = tick * 0.02;

    out->ax = 0.02 * sin(t * 1.7) + 0.005 * ((double)rand() / RAND_MAX - 0.5);
    out->ay = 0.03 * cos(t * 2.1) + 0.005 * ((double)rand() / RAND_MAX - 0.5);
    out->az = 0.98 + 0.01 * sin(t * 0.8);

    double ax2 = out->ax * out->ax;
    double ay2 = out->ay * out->ay;
    double az2 = out->az * out->az;
    out->acc = sqrt(ax2 + ay2 + az2);

    out->hr   = 78 + (int)(6.0 * sin(t * 0.5) + 3.0 * sin(t * 1.7));
    out->spo2 = 97 + (int)(1.5 * sin(t * 0.3) + 1.0 * sin(t * 1.9));

    double ppg_phase = t * 2.0 * 3.1415926;
    double ppg_wave  = 0.15 * sin(ppg_phase) + 0.03 * sin(ppg_phase * 2.0);
    int base_red = 20000;
    int base_ir  = 24000;
    out->red = (int)(base_red * (1.0 + ppg_wave)
                     + 500.0 * ((double)rand() / RAND_MAX - 0.5));
    out->ir  = (int)(base_ir * (1.0 + ppg_wave * 0.7)
                     + 500.0 * ((double)rand() / RAND_MAX - 0.5));

    out->pitch = 2.0 * sin(t * 0.3);
    out->roll  = 3.0 * cos(t * 0.25);
    out->yaw   = 45.0 + 5.0 * sin(t * 0.15);

    if (tick % 500 < 450) {
        out->motion  = "STATIC";
        out->quality = "GOOD";
    } else if (tick % 500 < 480) {
        out->motion  = "WALK";
        out->quality = "MID";
    } else {
        out->motion  = "RUN";
        out->quality = "GOOD";
    }

    out->contact = "OK";
    out->alarm   = "NORMAL";

    if (tick % 2000 == 0 && tick > 0)  out->alarm = "LOW_ALARM";
    if (tick % 5000 == 0 && tick > 0)  out->alarm = "FALL_WARNING";

    time_t now = time(NULL);
    struct tm *tm_info = localtime(&now);
    strftime(out->time_str, sizeof(out->time_str), "%H:%M:%S", tm_info);
}

/* ---- 真实传感器数据生成 ---- */
static void generate_real_data(monitor_data_t *out)
{
    long long now_us = monotonic_us();

    /* ===== 读取 ADXL345 ===== */
    double dx, dy, dz;
    if (g_adxl_online && adxl345_read(&dx, &dy, &dz) == 0) {
        g_real_ax = dx;
        g_real_ay = dy;
        g_real_az = dz;
        adxl345_get_roll_pitch(dx, dy, dz, &g_real_roll, &g_real_pitch);
        g_adxl_last_ok_us = now_us;
        if (g_adxl_stale) {
            g_adxl_stale = 0;
            printf("[SENSOR] adxl345 recovered\n");
        }
    } else {
        long long ref = g_adxl_last_ok_us ? g_adxl_last_ok_us : g_start_us;
        if (now_us - ref > ADXL_STALE_US && !g_adxl_stale) {
            g_adxl_stale = 1;
            printf("[SENSOR] adxl345 stale: no sample for %ld ms\n",
                   (long)((now_us - ref) / 1000));
        }
    }

    if (g_adxl_stale) {
        /* 失效时输出 0 而不是上一帧真值: 协议里加速度没有独立的 valid 位,
           归零是唯一能让界面看出"这个传感器没在出数"的表达方式。 */
        out->ax = 0.0;
        out->ay = 0.0;
        out->az = 0.0;
        out->acc = 0.0;
        out->pitch = 0.0;
        out->roll  = 0.0;
    } else {
        out->ax = g_real_ax;
        out->ay = g_real_ay;
        out->az = g_real_az;
        out->acc = sqrt(g_real_ax * g_real_ax
                      + g_real_ay * g_real_ay
                      + g_real_az * g_real_az);
        out->pitch = g_real_pitch;
        out->roll  = g_real_roll;
    }
    out->yaw = 0.0;  /* ADXL345 无磁力计, yaw 不可得 */

    /* ===== 读取 MAX30102 (非阻塞) ===== */
    unsigned int red_raw = 0, ir_raw = 0;
    int got_sample = 0;
    if (g_max_online) {
        got_sample = (max30102_read_sample_nb(
                          fd_max30102, &red_raw, &ir_raw) == 0);
    }

    if (got_sample) {
        g_max_last_ok_us = now_us;
        if (g_max_stale) {
            g_max_stale = 0;
            printf("[SENSOR] max30102 recovered\n");
        }

        /* 输入速率统计: 每 5 s 报一次, 用来核对 --fs 与实际采样率是否一致 */
        g_ppg_samples++;
        g_ppg_rate_cnt++;
        if (g_ppg_rate_start_us == 0)
            g_ppg_rate_start_us = now_us;
        if (now_us - g_ppg_rate_start_us >= 5000000LL) {
            g_ppg_rate_hz = (double)g_ppg_rate_cnt * 1000000.0
                          / (double)(now_us - g_ppg_rate_start_us);
            printf("[PPG] input=%.2f Hz configured=%d Hz samples=%lu\n",
                   g_ppg_rate_hz, g_ppg_fs, g_ppg_samples);
            if (fabs(g_ppg_rate_hz - (double)g_ppg_fs) > 0.1 * (double)g_ppg_fs)
                printf("[PPG] WARN rate mismatch: measured %.2f Hz vs --fs %d Hz\n",
                       g_ppg_rate_hz, g_ppg_fs);

            /* 用户没显式给 --fs 时, 用第一段实测值对齐一次:
               心率算法的 FS 必须与实际输入速率一致, 否则结果会整倍偏大。 */
            if (!g_fs_explicit && !g_fs_auto_aligned && g_ppg_rate_cnt >= 100) {
                int measured = (int)(g_ppg_rate_hz + 0.5);
                if (measured >= 25 && measured <= 500 &&
                    abs(measured - g_ppg_fs) > g_ppg_fs / 10) {
                    printf("[PPG] auto align fs: %d -> %d Hz (measured)\n",
                           g_ppg_fs, measured);
                    g_ppg_fs = measured;
                    g_hr_spo2_valid = 0;    /* 旧结果按旧 FS 算的, 作废 */
                }
                g_fs_auto_aligned = 1;
            }

            g_ppg_rate_start_us = now_us;
            g_ppg_rate_cnt = 0;
        }
        /* 写入环形缓冲 */
        aun_red_buffer[g_ppg_buf_idx] = red_raw;
        aun_ir_buffer[g_ppg_buf_idx]  = ir_raw;
        g_ppg_buf_idx = (g_ppg_buf_idx + 1) % 500;
        g_ppg_buf_count++;

        /* 首次 500 采样运行算法, 之后每 100 采样滑动重算一次 */
        if (g_ppg_buf_count == 500) {
            ppg_run_algorithm();
            g_hr_spo2_valid = 1;
        } else if (g_ppg_buf_count > 500 && (g_ppg_buf_count % 100) == 0) {
            ppg_run_algorithm();
        }

        out->red = (int)red_raw;
        out->ir  = (int)ir_raw;
    } else {
        /* 没有新采样: 先判是否已超时失效, 不能无条件沿用旧值 */
        long long ref = g_max_last_ok_us ? g_max_last_ok_us : g_start_us;
        if (now_us - ref > MAX_STALE_US && !g_max_stale) {
            g_max_stale = 1;
            g_hr_spo2_valid = 0;        /* 旧结果立即作废, 不再参与展示 */
            printf("[SENSOR] max30102 stale: no sample for %ld ms\n",
                   (long)((now_us - ref) / 1000));
        }
    }

    /* 使用算法结果 (含有效性校验) */
    if (g_max_stale) {
        /* 传感器失效: 明确报失效, 而不是把上一帧心率当成当前值 */
        out->hr      = 0;
        out->spo2    = 0;
        out->quality = "STALE";
        out->contact = "LOST";
    } else if (g_hr_spo2_valid && g_hr_result > 0) {
        out->hr   = g_hr_result;
        out->spo2 = (g_spo2_result > 0) ? g_spo2_result : 0;
        out->quality = "GOOD";
    } else {
        /* 尚未收敛: 占位值 */
        out->hr   = 0;
        out->spo2 = 0;
        out->quality = "WAIT";
    }

    /* 运动检测: 基于加速度变化 */
    if (g_adxl_stale) {
        out->motion = "STATIC";         /* 加速度已归零, 不再推断运动 */
    } else {
        double acc_var = fabs(out->acc - 1.0);
        if (acc_var < 0.1) {
            out->motion  = "STATIC";
        } else if (acc_var < 0.3) {
            out->motion  = "WALK";
        } else {
            out->motion  = "RUN";
        }
    }

    /* 接触检测: 失效 → LOST; 有心率 → OK; 还没收敛 → INIT */
    if (g_max_stale)
        out->contact = "LOST";
    else if (g_hr_result > 0 && g_hr_spo2_valid)
        out->contact = "OK";
    else if (g_ppg_buf_count > 500)
        out->contact = "LOST";
    else
        out->contact = "INIT";

    /* 告警: 失效期间不产生基于旧值的告警 */
    out->alarm = "NORMAL";
    if (!g_max_stale && g_hr_result > 0) {
        if (g_hr_result > 120) out->alarm = "HIGH_HR";
        if (g_hr_result < 50)  out->alarm = "LOW_HR";
        if (g_spo2_result > 0 && g_spo2_result < 90) out->alarm = "LOW_SPO2";
    }

    /* 时间戳 */
    time_t now = time(NULL);
    struct tm *tm_info = localtime(&now);
    strftime(out->time_str, sizeof(out->time_str), "%H:%M:%S", tm_info);
}

/* ================================================================
 *  7. 数据源抽象（SIM / HW）
 * ================================================================ */

typedef struct {
    const char *name;
    int  (*open)(void);
    int  (*read)(monitor_data_t *out, int tick);
    void (*close)(void);
} data_source_t;

static int sim_source_open(void)
{
    g_mode = 0;
    printf("[SOURCE] SIM selected\n");
    return 0;
}

static int sim_source_read(monitor_data_t *out, int tick)
{
    generate_sim_data(out, tick);
    return 0;
}

static void sim_source_close(void)
{
}

static int hw_source_open(void)
{
    if (!sensors_init())
        return -1;
    g_mode = 1;
    printf("[SOURCE] HW selected\n");
    return 0;
}

static int hw_source_read(monitor_data_t *out, int tick)
{
    (void)tick;
    generate_real_data(out);
    return 0;
}

static void hw_source_close(void)
{
    sensors_close();
}

static const data_source_t g_sim_source = {
    "sim", sim_source_open, sim_source_read, sim_source_close
};

static const data_source_t g_hw_source = {
    "hw", hw_source_open, hw_source_read, hw_source_close
};

static const data_source_t *g_source = &g_sim_source;

static int open_selected_source(void)
{
    if (g_opts.source == SOURCE_SIM) {
        g_source = &g_sim_source;
        return g_source->open();
    }
    if (g_opts.source == SOURCE_HW) {
        g_source = &g_hw_source;
        if (g_source->open() == 0)
            return 0;
        fprintf(stderr, "hardware source requested but sensors are unavailable\n");
        return -1;
    }

    /* auto: 优先真实硬件，设备节点不存在时回退模拟源 */
    g_source = &g_hw_source;
    if (g_source->open() == 0)
        return 0;
    printf("[SOURCE] hardware unavailable, falling back to SIM\n");
    g_source = &g_sim_source;
    return g_source->open();
}

/* ================================================================
 *  8. 调度、发送与命令行工具
 * ================================================================ */

/* 返回单调时钟微秒数；系统时间跳变不会影响发送节拍。 */
static long long monotonic_us(void)
{
#ifdef _WIN32
    LARGE_INTEGER freq, count;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&count);
    return (long long)((count.QuadPart * 1000000LL) / freq.QuadPart);
#else
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return (long long)time(NULL) * 1000000LL;
    return (long long)ts.tv_sec * 1000000LL + ts.tv_nsec / 1000LL;
#endif
}

/* 睡到某个单调时钟绝对时刻，而不是每次固定睡一段。 */
static void sleep_until_us(long long deadline_us)
{
#ifdef _WIN32
    while (1) {
        long long remain = deadline_us - monotonic_us();
        if (remain <= 0)
            break;
        if (remain > 2000)
            Sleep((DWORD)((remain - 1000) / 1000));
        else
            Sleep(0);
    }
#else
    struct timespec deadline;
    int rc;
    deadline.tv_sec  = (time_t)(deadline_us / 1000000LL);
    deadline.tv_nsec = (long)((deadline_us % 1000000LL) * 1000LL);
    do {
        rc = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &deadline, NULL);
    } while (rc == EINTR);
#endif
}

static void sleep_for_us(long long duration_us)
{
    sleep_until_us(monotonic_us() + duration_us);
}

static int send_all(int fd, const char *data, int len)
{
    int sent = 0;
    while (sent < len) {
        int n = send(fd, data + sent, len - sent, 0);
        if (n <= 0)
            return -1;
        sent += n;
    }
    return sent;
}

/* --fragment: 将一帧拆成两次 send，中间留 100ms，制造半帧到达。 */
static int send_mon_frame(int fd, const char *frame, int len)
{
    int split;
    if (!g_opts.fragment || len < 8)
        return send_all(fd, frame, len);

    split = len / 2;
    if (send_all(fd, frame, split) < 0)
        return -1;
    sleep_for_us(FRAGMENT_DELAY_US);
    if (send_all(fd, frame + split, len - split) < 0)
        return -1;
    return len;
}

static int parse_int_option(const char *text, int min_value, int max_value,
                            int *out)
{
    char *end = NULL;
    long value;
    if (!text || !*text)
        return -1;
    value = strtol(text, &end, 10);
    if (!end || *end != '\0' || value < min_value || value > max_value)
        return -1;
    *out = (int)value;
    return 0;
}

/* ================================================================
 *  9. 采集线程与单样本环形缓冲
 *
 *  采集线程固定 50 Hz 写入，发送侧按 --rate 取走“最新”样本。
 *  缓冲满或发送较慢时丢弃旧样本，保证界面看到的是当前状态，
 *  而不是几秒前的历史数据。
 * ================================================================ */

#ifdef _WIN32
typedef CRITICAL_SECTION  ring_mutex_t;
typedef CONDITION_VARIABLE ring_cond_t;
typedef HANDLE            acq_thread_t;
#else
typedef pthread_mutex_t   ring_mutex_t;
typedef pthread_cond_t    ring_cond_t;
typedef pthread_t         acq_thread_t;
#endif

static ring_mutex_t g_ring_mutex;
static ring_cond_t  g_ring_cond;
static monitor_data_t g_ring[RING_CAPACITY];
static int g_ring_head = 0;
static int g_ring_tail = 0;
static int g_ring_count = 0;
static atomic_int g_acq_running = 0;   /* 采集线程标志: 单写多读, 必须原子, volatile 不构成同步 */
static acq_thread_t g_acq_thread;
static int g_acq_thread_valid = 0;

static void ring_sync_init(void)
{
#ifdef _WIN32
    InitializeCriticalSection(&g_ring_mutex);
    InitializeConditionVariable(&g_ring_cond);
#else
    pthread_mutex_init(&g_ring_mutex, NULL);
    pthread_cond_init(&g_ring_cond, NULL);
#endif
}

static void ring_sync_destroy(void)
{
#ifdef _WIN32
    DeleteCriticalSection(&g_ring_mutex);
#else
    pthread_cond_destroy(&g_ring_cond);
    pthread_mutex_destroy(&g_ring_mutex);
#endif
}

static void ring_lock(void)
{
#ifdef _WIN32
    EnterCriticalSection(&g_ring_mutex);
#else
    pthread_mutex_lock(&g_ring_mutex);
#endif
}

static void ring_unlock(void)
{
#ifdef _WIN32
    LeaveCriticalSection(&g_ring_mutex);
#else
    pthread_mutex_unlock(&g_ring_mutex);
#endif
}

static void ring_notify_all(void)
{
#ifdef _WIN32
    WakeAllConditionVariable(&g_ring_cond);
#else
    pthread_cond_broadcast(&g_ring_cond);
#endif
}

static void ring_wait(void)
{
    /* 带超时等待: 信号只置标志、不会唤醒条件变量, 若这里无限等,
       一旦采集线程先退出 (硬件读取失败 / 已收到停止标志), 主线程会永久阻塞。
       100 ms 醒来一次重查条件, 退出延迟上界 100 ms。 */
#ifdef _WIN32
    SleepConditionVariableCS(&g_ring_cond, &g_ring_mutex, RING_WAIT_MS);
#else
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_nsec += (long)RING_WAIT_MS * 1000000L;
    if (ts.tv_nsec >= 1000000000L) {
        ts.tv_sec  += 1;
        ts.tv_nsec -= 1000000000L;
    }
    pthread_cond_timedwait(&g_ring_cond, &g_ring_mutex, &ts);
#endif
}

static void ring_clear(void)
{
    ring_lock();
    g_ring_head = 0;
    g_ring_tail = 0;
    g_ring_count = 0;
    ring_unlock();
}

/* 新样本入队；满时覆盖最旧样本。 */
static void ring_push(const monitor_data_t *data)
{
    ring_lock();
    if (g_ring_count == RING_CAPACITY) {
        g_ring_tail = (g_ring_tail + 1) % RING_CAPACITY;
        g_ring_count--;
    }
    g_ring[g_ring_head] = *data;
    g_ring_head = (g_ring_head + 1) % RING_CAPACITY;
    g_ring_count++;
#ifdef _WIN32
    WakeConditionVariable(&g_ring_cond);
#else
    pthread_cond_signal(&g_ring_cond);
#endif
    ring_unlock();
}

/* 只返回最新样本，并丢弃更旧的积压样本。
 * 返回: 1 = 取到样本; 0 = 采集线程已停但缓冲区空; -1 = 收到停止请求。
 * 区分 0 和 -1 是为了不让"采集线程停摆"在日志里被写成"客户端断开"。 */
static int ring_pop_latest(monitor_data_t *out, int *discarded)
{
    int latest;
    ring_lock();
    while (g_ring_count == 0 && atomic_load(&g_acq_running) && !g_stop_requested)
        ring_wait();

    if (g_ring_count == 0) {
        int stopped = (g_stop_requested != 0);
        ring_unlock();
        return stopped ? -1 : 0;
    }

    latest = (g_ring_head - 1 + RING_CAPACITY) % RING_CAPACITY;
    *out = g_ring[latest];
    if (discarded)
        *discarded = g_ring_count - 1;
    g_ring_count = 0;
    g_ring_tail = g_ring_head;
    ring_unlock();
    return 1;
}

static void acquisition_loop(void)
{
    int tick = 0;
    long long next_acq_us = monotonic_us();

    while (atomic_load(&g_acq_running) && !g_stop_requested) {
        monitor_data_t data;
        memset(&data, 0, sizeof(data));

        if (g_source->read(&data, tick) == 0) {
            ring_push(&data);
        } else {
            printf("[ACQ] source read failed at tick=%d\n", tick);
        }

        tick++;
        next_acq_us += ACQ_INTERVAL_US;
        if (next_acq_us < monotonic_us())
            next_acq_us = monotonic_us();
        sleep_until_us(next_acq_us);
    }
}

#ifdef _WIN32
static unsigned __stdcall acquisition_entry(void *arg)
{
    (void)arg;
    acquisition_loop();
    return 0;
}
#else
static void *acquisition_entry(void *arg)
{
    (void)arg;
    acquisition_loop();
    return NULL;
}
#endif

static int acquisition_start(void)
{
    if (g_acq_thread_valid)
        return 0;

    ring_clear();
    atomic_store(&g_acq_running, 1);
#ifdef _WIN32
    {
        uintptr_t handle = _beginthreadex(NULL, 0, acquisition_entry, NULL, 0, NULL);
        if (handle == 0) {
            atomic_store(&g_acq_running, 0);
            return -1;
        }
        g_acq_thread = (HANDLE)handle;
    }
#else
    if (pthread_create(&g_acq_thread, NULL, acquisition_entry, NULL) != 0) {
        atomic_store(&g_acq_running, 0);
        return -1;
    }
#endif
    g_acq_thread_valid = 1;
    return 0;
}

static void acquisition_stop(void)
{
    if (!g_acq_thread_valid)
        return;

    ring_lock();
    atomic_store(&g_acq_running, 0);
    ring_notify_all();
    ring_unlock();

#ifdef _WIN32
    WaitForSingleObject(g_acq_thread, INFINITE);
    CloseHandle(g_acq_thread);
#else
    pthread_join(g_acq_thread, NULL);
#endif
    g_acq_thread_valid = 0;
}

/* ================================================================
 *  10. 帧构建函数
 * ================================================================ */

static int build_dev_frame(char *out, int outlen, int uptime_sec)
{
    int h = uptime_sec / 3600;
    int m = (uptime_sec % 3600) / 60;
    int s = uptime_sec % 60;
    const char *mode_name = g_mode ? "Mini2440-REAL" : "Mini2440-SIM";
    const char *fw_ver    = g_mode ? "v1.2.4-real" : "v1.2.4-sim";
    return snprintf(out, outlen,
        "$DEV,%s,v1.0.0,%s,50,%02d:%02d:%02d#",
        mode_name, fw_ver, h, m, s);
}

static int build_mon_frame(char *out, int outlen, unsigned long seq,
                           const monitor_data_t *d)
{
    return snprintf(out, outlen,
        "$MON,%lu,%.2f,%.2f,%.2f,%.2f,%d,%d,%d,%d,"
        "%.1f,%.1f,%.1f,%s,%s,%s,%s,%s#",
        seq,
        d->ax, d->ay, d->az, d->acc,
        d->hr, d->spo2, d->red, d->ir,
        d->pitch, d->roll, d->yaw,
        d->motion, d->quality, d->contact, d->alarm, d->time_str);
}

static int build_ack_frame(char *out, int outlen, const char *cmd,
                           const char *result, const char *message)
{
    return snprintf(out, outlen,
        "$ACK,%s,%s,%s#", cmd, result, message);
}

static int build_hbt_frame(char *out, int outlen, long uptime_sec)
{
    return snprintf(out, outlen, "$HBT,%ld#", uptime_sec);
}

/* ================================================================
 *  11. 工具函数
 * ================================================================ */

static void print_usage(const char *program)
{
    printf("Multi-Sensor Server (SIM + REAL dual-mode)\n");
    printf("Usage: %s [options]\n", program);
    printf("  --rate R       send period in ms (default %d, range %d-%d)\n",
           DEFAULT_RATE_MS, MIN_RATE_MS, MAX_RATE_MS);
    printf("  --source S     data source: auto|sim|hw (default auto)\n");
    printf("  --fs HZ        real sampling rate fed to the PPG algorithm (default %d)\n", FS);
    printf("  --drop N       drop every N-th $MON frame\n");
    printf("  --fragment     split each $MON frame into two TCP writes\n");
    printf("  --help         show this help\n");
    printf("Listen on 0.0.0.0:%d\n", PORT);
    printf("Protocol: $TYPE,field1,field2,...#\n");
    printf("Ctrl+C to stop.\n");
    if (g_mode)
        printf("[MODE] REAL  — using hardware sensors\n");
    else
        printf("[MODE] SIM   — using simulated data\n");
    printf("\n");
}

/* 返回 0 表示继续运行，1 表示已打印帮助，-1 表示参数错误。 */
static int parse_args(int argc, char **argv)
{
    int i;
    for (i = 1; i < argc; i++) {
        const char *arg = argv[i];

        if (strcmp(arg, "--help") == 0 || strcmp(arg, "-h") == 0) {
            print_usage(argv[0]);
            return 1;
        }
        if (strcmp(arg, "--fragment") == 0) {
            g_opts.fragment = 1;
            continue;
        }
        if (strncmp(arg, "--source", 8) == 0) {
            const char *value = NULL;
            if (arg[8] == '=')
                value = arg + 9;
            else if (arg[8] == '\0' && i + 1 < argc)
                value = argv[++i];
            if (value && strcmp(value, "auto") == 0) {
                g_opts.source = SOURCE_AUTO;
            } else if (value && strcmp(value, "sim") == 0) {
                g_opts.source = SOURCE_SIM;
            } else if (value && strcmp(value, "hw") == 0) {
                g_opts.source = SOURCE_HW;
            } else {
                fprintf(stderr, "invalid --source value (auto|sim|hw)\n");
                return -1;
            }
            continue;
        }
        if (strncmp(arg, "--drop", 6) == 0) {
            const char *value = NULL;
            if (arg[6] == '=')
                value = arg + 7;
            else if (arg[6] == '\0' && i + 1 < argc)
                value = argv[++i];
            if (parse_int_option(value, 2, 1000000, &g_opts.drop_every) != 0) {
                fprintf(stderr, "invalid --drop value\n");
                return -1;
            }
            continue;
        }
        if (strncmp(arg, "--rate", 6) == 0) {
            const char *value = NULL;
            if (arg[6] == '=')
                value = arg + 7;
            else if (arg[6] == '\0' && i + 1 < argc)
                value = argv[++i];
            if (parse_int_option(value, MIN_RATE_MS, MAX_RATE_MS,
                                 &g_opts.rate_ms) != 0) {
                fprintf(stderr, "invalid --rate value\n");
                return -1;
            }
            continue;
        }
        if (strncmp(arg, "--fs", 4) == 0) {
            const char *value = NULL;
            if (arg[4] == '=')
                value = arg + 5;
            else if (arg[4] == '\0' && i + 1 < argc)
                value = argv[++i];
            if (parse_int_option(value, 25, 500, &g_ppg_fs) != 0) {
                fprintf(stderr, "invalid --fs value (25-500)\n");
                return -1;
            }
            g_fs_explicit = 1;
            continue;
        }

        fprintf(stderr, "unknown option: %s\n", arg);
        return -1;
    }
    return 0;
}

/* 跨平台检查 socket 是否可读。timeout_us=0 表示只轮询、不阻塞。 */
static int socket_readable(int fd, long timeout_us)
{
    fd_set readfds;
    struct timeval tv;

    FD_ZERO(&readfds);
    FD_SET(fd, &readfds);
    tv.tv_sec  = timeout_us / 1000000L;
    tv.tv_usec = timeout_us % 1000000L;

#ifdef _WIN32
    return select(0, &readfds, NULL, NULL, &tv);
#else
    return select(fd + 1, &readfds, NULL, NULL, &tv);
#endif
}

/* 返回 0 表示收到 STOP，1 表示继续。 */
/* 从 $CMD,<name>[,args]# 里取出命令字, 供整词比较。
 * 返回 0 成功; -1 不是 $CMD 帧。 */
static int parse_command_name(const char *cmd, char *name, size_t name_size)
{
    const char *p = cmd;
    size_t i = 0;

    if (!cmd || !name || name_size == 0)
        return -1;
    if (*p == '$')
        p++;
    if (strncmp(p, "CMD,", 4) != 0)
        return -1;
    p += 4;

    while (*p && *p != ',' && *p != '#' && *p != '\r' && *p != '\n') {
        if (i + 1 >= name_size)
            return -1;                  /* 命令字超长, 直接判非法 */
        name[i++] = *p++;
    }
    name[i] = '\0';
    return (i > 0) ? 0 : -1;
}

static int handle_command_frame(const char *cmd, int client_fd,
                                time_t start_time, int *uptime_sec)
{
    char frame[FRAME_BUF_SIZE];
    char ack[FRAME_BUF_SIZE];
    char name[32];
    int len;

    printf("[RECV] %s\n", cmd);

    /* 整词匹配: 原来用 strstr 子串匹配, $CMD,NOT_STOP# 也会命中 STOP 并断链 */
    if (parse_command_name(cmd, name, sizeof(name)) != 0) {
        len = build_ack_frame(ack, FRAME_BUF_SIZE, "?", "ERR", "MALFORMED FRAME");
        send_all(client_fd, ack, len);
        printf("[SEND] %s\n", ack);
        return 1;
    }

    if (strcmp(name, "GET_DEV") == 0) {
        *uptime_sec = (int)(time(NULL) - start_time) + 1;
        len = build_dev_frame(frame, FRAME_BUF_SIZE, *uptime_sec);
        send_all(client_fd, frame, len);
        printf("[SEND] %s\n", frame);

        len = build_ack_frame(ack, FRAME_BUF_SIZE, "GET_DEV", "OK", "");
        send_all(client_fd, ack, len);
        printf("[SEND] %s\n", ack);
        return 1;
    }
    if (strcmp(name, "START") == 0) {
        len = build_ack_frame(ack, FRAME_BUF_SIZE,
                              "START", "OK", "STREAM ALWAYS ON");
        send_all(client_fd, ack, len);
        printf("[SEND] %s\n", ack);
        return 1;
    }
    if (strcmp(name, "STOP") == 0) {
        len = build_ack_frame(ack, FRAME_BUF_SIZE,
                              "STOP", "OK", "stream stopped");
        send_all(client_fd, ack, len);
        printf("[SEND] %s\n", ack);
        printf("[SERVER] client requested STOP, closing.\n");
        return 0;
    }
    if (strcmp(name, "MODE") == 0) {
        const char *mode_str = g_mode ? "REAL" : "SIM";
        len = build_ack_frame(ack, FRAME_BUF_SIZE, "MODE", mode_str,
                              g_mode ? "hardware sensors" : "simulation");
        send_all(client_fd, ack, len);
        printf("[SEND] %s\n", ack);
        return 1;
    }

    /* 未知命令: 明确回 ERR, 不执行任何控制动作 */
    len = build_ack_frame(ack, FRAME_BUF_SIZE, name, "ERR", "UNKNOWN CMD");
    send_all(client_fd, ack, len);
    printf("[SEND] %s\n", ack);
    return 1;
}

/* 从累积缓冲区中消费所有完整命令帧，支持粘包与半包。 */
static int consume_command_buffer(char *buffer, int *length, int client_fd,
                                  time_t start_time, int *uptime_sec)
{
    while (1) {
        int start = -1;
        int end = -1;
        int i;
        int frame_len;
        int remaining;
        char cmd[CMD_BUF_SIZE];

        for (i = 0; i < *length; i++) {
            if (buffer[i] == '$') {
                start = i;
                break;
            }
        }
        if (start < 0) {
            *length = 0;
            buffer[0] = '\0';
            return 1;
        }

        for (i = start + 1; i < *length; i++) {
            if (buffer[i] == '#') {
                end = i;
                break;
            }
        }
        if (end < 0) {
            if (start > 0) {
                memmove(buffer, buffer + start, (size_t)(*length - start));
                *length -= start;
                buffer[*length] = '\0';
            }
            return 1;
        }

        frame_len = end - start + 1;
        if (frame_len >= (int)sizeof(cmd))
            frame_len = (int)sizeof(cmd) - 1;
        memcpy(cmd, buffer + start, (size_t)frame_len);
        cmd[frame_len] = '\0';

        remaining = *length - (end + 1);
        memmove(buffer, buffer + end + 1, (size_t)remaining);
        *length = remaining;
        buffer[*length] = '\0';

        if (!handle_command_frame(cmd, client_fd, start_time, uptime_sec))
            return 0;
    }
}

static void request_stop(int sig)
{
    (void)sig;
    g_stop_requested = 1;
}

/* ================================================================
 *  12. 主函数
 * ================================================================ */

int main(int argc, char **argv)
{
    int arg_result;
#ifdef _WIN32
    WSADATA wsaData;
    WSAStartup(MAKEWORD(2, 2), &wsaData);
    timeBeginPeriod(1);
#endif

    arg_result = parse_args(argc, argv);
    if (arg_result != 0) {
#ifdef _WIN32
        timeEndPeriod(1);
        WSACleanup();
#endif
        return arg_result > 0 ? 0 : 1;
    }

    srand((unsigned int)time(NULL));
    g_start_us = monotonic_us();

#ifdef _WIN32
    signal(SIGINT, request_stop);
    signal(SIGTERM, request_stop);
#ifdef SIGBREAK
    signal(SIGBREAK, request_stop);
#endif
#else
    {
        /* sigaction 语义比 signal 明确: 显式要求 SA_RESTART,
           避免慢系统调用被信号打断后返回 EINTR 又要单独处理。 */
        struct sigaction sa;
        memset(&sa, 0, sizeof(sa));
        sa.sa_handler = request_stop;
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = SA_RESTART;
        sigaction(SIGINT,  &sa, NULL);
        sigaction(SIGTERM, &sa, NULL);
        signal(SIGPIPE, SIG_IGN);
    }
#endif

    ring_sync_init();
    if (open_selected_source() != 0) {
        ring_sync_destroy();
#ifdef _WIN32
        timeEndPeriod(1);
        WSACleanup();
#endif
        return 1;
    }

    int server_fd, client_fd;
    struct sockaddr_in addr;
    int opt = 1;

    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) {
        perror("socket");
        g_source->close();
        ring_sync_destroy();
        return 1;
    }

    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR,
                   (const char *)&opt, sizeof(opt)) < 0) {
        perror("setsockopt");
    }

    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port        = htons(PORT);

    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(server_fd);
        g_source->close();
        ring_sync_destroy();
        return 1;
    }

    if (listen(server_fd, 1) < 0) {
        perror("listen");
        close(server_fd);
        g_source->close();
        ring_sync_destroy();
        return 1;
    }

    print_usage(argv[0]);
    printf("[CFG] source=%s interval=%dms fragment=%s dropEvery=%d ppg_fs=%d\n",
           g_source->name, g_opts.rate_ms,
           g_opts.fragment ? "on" : "off", g_opts.drop_every, g_ppg_fs);
    printf("[SERVER] listening on 0.0.0.0:%d ...\n", PORT);

    /* ---- 主循环: 一次接受一个客户端 ---- */
    while (!g_stop_requested) {
        printf("[SERVER] waiting for client...\n");
        if (socket_readable(server_fd, 200000) <= 0) {
            if (g_stop_requested)
                break;
            continue;
        }
        client_fd = accept(server_fd, NULL, NULL);
        if (client_fd < 0) {
            if (g_stop_requested)
                break;
            perror("accept");
            continue;
        }
        printf("[SERVER] client connected. (mode=%s)\n",
               g_mode ? "REAL" : "SIM");

        /* 每次连接重置生理算法状态，并启动独立的 50 Hz 采集线程。 */
        ppg_buffer_reset();
        if (acquisition_start() != 0) {
            fprintf(stderr, "[ACQ] failed to start acquisition thread\n");
            close(client_fd);
            continue;
        }

        time_t start_time = time(NULL);
        char frame[FRAME_BUF_SIZE];
        int  uptime_sec = 1;
        int  len = build_dev_frame(frame, FRAME_BUF_SIZE, uptime_sec);
        send_all(client_fd, frame, len);
        printf("[SEND] %s\n", frame);

        unsigned long seq = 0;
        int running = 1;
        char cmd_buf[CMD_BUF_SIZE];
        int  cmd_len = 0;
        long long next_send_us = monotonic_us();
        long long last_hbt_us  = monotonic_us();
        cmd_buf[0] = '\0';

        while (running && !g_stop_requested) {
            /* ---- 非阻塞接收命令，先累积再按 '#' 分帧 ---- */
            int readable = socket_readable(client_fd, 0);
            if (readable > 0) {
                char recv_buf[256];
                int n = recv(client_fd, recv_buf, sizeof(recv_buf), 0);
                if (n > 0) {
                    if (cmd_len + n >= CMD_BUF_SIZE) {
                        printf("[CMD] buffer overflow, discarding partial data\n");
                        cmd_len = 0;
                    }
                    memcpy(cmd_buf + cmd_len, recv_buf, (size_t)n);
                    cmd_len += n;
                    cmd_buf[cmd_len] = '\0';
                    if (!consume_command_buffer(cmd_buf, &cmd_len, client_fd,
                                                start_time, &uptime_sec)) {
                        running = 0;
                        break;
                    }
                } else if (n == 0) {
                    printf("[SERVER] client disconnected.\n");
                    running = 0;
                    break;
                }
            } else if (readable < 0) {
                printf("[SERVER] client disconnected.\n");
                running = 0;
                break;
            }

            /* ---- 从环形缓冲取当前最新样本并发送 $MON ---- */
            monitor_data_t data;
            int discarded = 0;
            int pop = ring_pop_latest(&data, &discarded);
            if (pop <= 0) {
                if (pop == 0)
                    printf("[SERVER] acquisition stopped without data, closing client.\n");
                break;
            }

            len = build_mon_frame(frame, FRAME_BUF_SIZE, seq, &data);
            {
                int should_drop = (g_opts.drop_every > 0 &&
                                   seq > 0 &&
                                   (seq % (unsigned long)g_opts.drop_every) == 0);
                if (!should_drop) {
                    int sent = send_mon_frame(client_fd, frame, len);
                    if (sent < 0) {
                        printf("[SERVER] send failed, client gone.\n");
                        running = 0;
                        break;
                    }
                } else {
                    printf("[FAULT] dropped $MON seq=%lu\n", seq);
                }
            }

            if (seq % 25 == 0) {  /* 每 25 帧打印一次 */
                printf("[SEND] seq=%lu mode=%s HR=%d SpO2=%d Contact=%s discarded=%d\n",
                       seq, g_mode ? "REAL" : "SIM",
                       data.hr, data.spo2, data.contact, discarded);
            }

            seq++;

            /* ---- 心跳帧独立发送，不参与丢帧/拆包注入 ---- */
            {
                long long now_us = monotonic_us();
                if (now_us - last_hbt_us >= HBT_INTERVAL_US) {
                    char hbt[64];
                    long uptime = (long)((now_us - g_start_us) / 1000000LL);
                    len = build_hbt_frame(hbt, sizeof(hbt), uptime);
                    send_all(client_fd, hbt, len);
                    printf("[SEND] %s\n", hbt);
                    last_hbt_us = now_us;
                }
            }

            /* 固定截止时间，不使用“发完再睡 200ms”的相对等待。 */
            next_send_us += (long long)g_opts.rate_ms * 1000LL;
            sleep_until_us(next_send_us);
        }

        acquisition_stop();
        close(client_fd);
        printf("[SERVER] connection closed.\n\n");
    }

    acquisition_stop();
    close(server_fd);
    g_source->close();
    ring_sync_destroy();
    printf("[SERVER] stopped cleanly.\n");

#ifdef _WIN32
    timeEndPeriod(1);
    WSACleanup();
#endif

    return 0;
}
