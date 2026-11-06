#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdio.h>
#include <math.h>

int GetAngle(double ax, double ay, double az, double *px, double *py, double *pz)
{   
    *px = (atan(ax/sqrt(az*az + ay*ay)) * 180 / 3.14);
    *py = (atan(ay/sqrt(ax*ax + az*az)) * 180 / 3.14);
    *pz = (atan(sqrt(ax*ax + ay*ay))/az * 180 / 3.14);
    
    return 0;
}

int GetRollPitch(double ax, double ay, double az, double *proll, double *ppitch)
{   
    *proll = (atan(ay/sqrt(az*az + ax*ax)) * 180 / 3.1415926);
    *ppitch = (atan(-ax/sqrt(ay*ay + az*az)) * 180 / 3.1415926);
    
    return 0;
}

int GetGrivatyData(int fdadxl345, double *pdx, double *pdy, double *pdz)
{   
    int i = 0;
    ssize_t nret = 0;
    unsigned char data[6] = {0};

    nret = read(fdadxl345, data, 6);
    if (nret != 6)
        return -1;

    *pdx = ((short)(data[1] << 8 | data[0]) / 256.0);
    *pdy = ((short)(data[3] << 8 | data[2]) / 256.0);
    *pdz = ((short)(data[5] << 8 | data[4]) / 256.0);

    return 0;
}

//低通滤波器
int LowPassFilter(double *proll, double *ppitch)
{
    static double rollF = 0;
    static double pitchF = 0;

    rollF = 0.94 * rollF + 0.06 * *proll;
    pitchF = 0.94 * pitchF + 0.06 * *ppitch;

    *proll = rollF;
    *ppitch = pitchF;

    return 0;
}

int main(void)
{
    int fdadxl345 = 0;
    unsigned char data[6] = {0};
    ssize_t nret = 0;
    int i = 0;
    double dx = 0;
    double dy = 0;
    double dz = 0;
    double roll = 0;
    double pitch = 0;

    fdadxl345 = open("/dev/adxl345", O_RDWR);
    if (-1 == fdadxl345)
    {
        perror("fail to open");
        return -1;
    }

    while (1)
    {
        GetGrivatyData(fdadxl345, &dx, &dy, &dz);
        GetRollPitch(dx, dy, dz, &roll, &pitch);        

//        LowPassFilter(&roll, &pitch);

        printf("roll: %10.2lf  pitch: %10.2lf\r", roll, pitch);
        fflush(stdout);
        usleep(100000);
    }
    


    return 0;
}