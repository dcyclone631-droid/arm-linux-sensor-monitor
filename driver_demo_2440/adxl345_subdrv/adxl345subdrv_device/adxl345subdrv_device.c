#include <linux/init.h>
#include <linux/module.h>
#include <linux/fs.h>
#include <linux/i2c.h>

static struct i2c_board_info adxl345_info = {
    I2C_BOARD_INFO("adxl345", 0x53),
};

static struct i2c_client *i2c_adxl345_client;

static int __init adxl345subdrv_device_init(void)
{
    struct i2c_adapter *i2c_myadapter;

    i2c_myadapter = i2c_get_adapter(0);
    if (NULL == i2c_myadapter)
        return -1;

    i2c_adxl345_client = i2c_new_device(i2c_myadapter, &adxl345_info);
    if (NULL == i2c_adxl345_client)
        return -2;

    printk("adxl345 subdrv init ok\n");

    return 0;
}

static void __exit adxl345subdrv_driver_exit(void)
{
    i2c_unregister_device(i2c_adxl345_client);

    printk("adxl345 subdrv exit ok\n");

    return;
}

module_init(adxl345subdrv_device_init);
module_exit(adxl345subdrv_driver_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("pute");
MODULE_VERSION("V1.0");