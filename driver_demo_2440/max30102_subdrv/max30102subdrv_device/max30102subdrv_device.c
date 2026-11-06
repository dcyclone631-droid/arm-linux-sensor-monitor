#include <linux/init.h>
#include <linux/module.h>
#include <linux/i2c.h>
#include <linux/errno.h>

static int bus_num = 0;
module_param(bus_num, int, 0444);
MODULE_PARM_DESC(bus_num, "I2C adapter number used by MAX30102, default 0");

static struct i2c_board_info max30102_info = {
    I2C_BOARD_INFO("max30102", 0x57),
};

static struct i2c_client *i2c_max30102_client;

static int __init max30102subdrv_device_init(void)
{
    struct i2c_adapter *i2c_myadapter;

    printk(KERN_INFO "max30102 device: try i2c adapter %d\n", bus_num);

    i2c_myadapter = i2c_get_adapter(bus_num);
    if (i2c_myadapter == NULL) {
        printk(KERN_ERR "max30102 device: i2c adapter %d not found\n", bus_num);
        return -ENODEV;
    }

    i2c_max30102_client = i2c_new_device(i2c_myadapter, &max30102_info);
    i2c_put_adapter(i2c_myadapter);

    if (i2c_max30102_client == NULL) {
        printk(KERN_ERR "max30102 device: failed to create i2c client on adapter %d\n", bus_num);
        return -ENODEV;
    }

    printk(KERN_INFO "max30102 device: init ok on i2c adapter %d addr 0x57\n", bus_num);
    return 0;
}

static void __exit max30102subdrv_device_exit(void)
{
    if (i2c_max30102_client)
        i2c_unregister_device(i2c_max30102_client);

    printk(KERN_INFO "max30102 device: exit ok\n");
}

module_init(max30102subdrv_device_init);
module_exit(max30102subdrv_device_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("pute, modified for MAX30102");
MODULE_VERSION("V1.0-max30102");
